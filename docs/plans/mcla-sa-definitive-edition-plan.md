# Definitive San Andreas Edition — SA remaster + Midnight Club LA racing expansion plan

Status: docs-only plan. Lane: `doc-writer` (this lane). Write scope: this file only; no source, INI, build or resource edits.
Snapshot: 2026-12-25 UTC. Tree: `C:\Dev\shaisse_hub\skygfx_plus` (`master`). Deployed ASI baseline: 3,076,608 B (dispatch-verified, build green).
Companion (**landed** 2026-12-25): `docs/reports/larecomp-scaffold-analysis.md` — read its §0 (corrections to this plan's first §4 snapshot), §2 (licence boundary), §3 (MCLA race anatomy), §8 (asset pipeline feasibility + ladder), §9 (priority-adjusted next steps). Per the precedence rule, the companion wins on LARecomp facts, this plan wins on skygfx_plus integration/compat constraints. §4 below is reconciled against the companion; its corrections are folded in and marked.
Evidence labels: **[V]** read in the live tree; **[D]** prior report/plan cited by path; **[R]** companion report §; **[O]** external fact from the dispatch brief (superseded where the companion corrects it); **[INF]** judgment, not source-proven; **[OPEN]** decision or runtime verification pending.

## 0. User request (verbatim, outranks caller interpretation)

> based on all we done before, https://github.com/mzzvxm/LARecomp use that as scaffold to finish remaster, port the races etc basicaly we ficningh whoel fo the game with reasoeuces from tehre an epxlandign reaces we can chagne m,ape and markeesr and crap essnetiallyh merge gta with mindhgamclb la into one gaem with amaps adn wherever it amkes sesne siwth missiosn and create for us dfefenitve sane andr3eas expereince, logic being m,indihg club la was a dlc for san adnreas a nd we fincished it.

Addendum 1 (binding, folded into §6, §9, §10 and §12):

> goal is after you fninsih los santos sterech of game midnigh club la part unlocks as side to the other advenreus of the gaem aned the reacing story os a side til teh end thank you

Addendum 2 (binding, folded into §7.4–§7.5, §9, §10, §12–§14):

> port assets from teh newre games wher eit gifts and ammend existin gones so we can best combine data from la and creatye much better impresison sfan andreas one that was cut from beta and from data from mcla and san adnreas we dcan pathc toegether a blendeerd togehter map that hosets both dodes that malke sense

Addendum 3 (binding, **reorders the roadmap** — folded into §1, §2, §9, §10, §12):

> all of the games muist 0playu next to eachtoehr but the main goal rn is world espandison and remater

## 1. Vision

**North star (architecture horizon):** all of the games play next to each other — San Andreas, Midnight Club LA and beyond interoperating through the shared DX9.0c / connector-scaffold vision (`docs/plans/community-scaffold-2026-12-25.md` §Pillars 1; `docs/reports/dx9-connector-scaffold.md`; the cross-title compatibility matrix in `docs/reports/rockstar-parity-gap-scorecard.md:104-120`). That is where the project is headed; it is not this quarter's deliverable.

**Current main goal (addendum 3): world expansion + remaster.** The Definitive San Andreas Edition is, right now, two things done first and done well:
1. **Remaster tier** — the visual/asset remaster already in flight in skygfx_plus (PBR pipes, PostFX, native menu, V-wave/U-wave UI), extended with **SA asset amendments** (original overrides and user-owned conversions layered over SA's own DFF/TXD/IPL/IDE entries: roads, signs, race props, markings) and **San Andreas beta-cut content restoration** (cut vehicles, textures, icons, map pieces — research-led, §7.4).
2. **Blended world expansion** — extend and rebuild San Andreas districts, roads and freeway loops, graft MCLA-inspired Los Angeles districts where they make sense (down-town, freeway, underground, airport) onto/alongside SA's Los Santos, and restore beta-cut map areas, so one world hosts SA's missions and the racing districts (§7.5).

**The racing side story is bolted onto that expanded world.** Midnight Club LA's race structure — modes, classes, routes, markers, HUD, opponents, rubberband, club ladder — lands as the side storyline that unlocks after the Los Santos stretch of the main story and runs in parallel to the end (addendum 1, §6). Race core follows the world work, or runs in parallel once a district is ready; it does not lead the phases.

The organising fiction is the user's own framing: *Midnight Club LA was DLC for San Andreas and we finished it.* MCLA's complete edition shipped as a standalone game (Xbox 360, RAGE); LARecomp recompiled it. Here the **rules, event structure, class system, route grammar, HUD ideas, opponent/rubberband model and marker/checkpoint language** are re-authored onto San Andreas roads, San Andreas cars and San Andreas physics — not moved in as a second engine. A user's own MCLA Complete Edition copy may optionally supply event/route/class data through an importer they run themselves (§7); no Rockstar asset is redistributed and no GPL LARecomp code is copied unless the licence decision in §14 D1 says so.

### 1.1 Existing skygfx_plus workstreams that feed this priority

| Workstream | What it already delivers | How it feeds world expansion + remaster |
|---|---|---|
| **V-wave** (`docs/plans/gta6-look-menu-rearrangement-plan.md`; Style Spec v1, agents V1–V12) | `menu_native.cpp` restyle: tokens, wide bar + 3 px rail, eyebrow/bundle text, crumb strip, motion clocks, backdrop | Defines the remastered UI look the race HUD/menu work matches; keeps `menu_native.cpp` serial time (R23–R25 slot after it) |
| **U-wave** (`docs/plans/ui-look-preset-plan.md`; `ui_preset`/`customSkinning`, agents U0–U10) | SA/V look preset, `ui_preset` row in Main/Effects (`menu_settings.cpp:160-163`), radar-square hook byte-verify | Proves the config-key + row + hook-verify patterns this plan reuses; the `ui_preset` row is why the live baseline is 362 rows / 317 keys |
| **Remaster rendering** (`docs/reports/rockstar-parity-gap-scorecard.md` R01–R20; `docs/reports/master-findings-map.md`) | PBR building/vehicle pipes, PostFX chain, water, sky, reflection/IBL, shadow contract — parity backlog and probes | The "remaster" half of the goal; asset overrides (markings, signs, props) must respect its state/parity contracts and `legacyFaithful` gates |
| **DX9.0c connector scaffold** (`docs/reports/dx9-connector-scaffold.md`) | Shared state profiles/transactions, register/sampler map, quality tiers, SM3.0 limits | The architecture horizon ("games next to each other" = separate-process launcher shell per [R §8(4)], DX9 connector as the shared-architecture thread); constrains every new draw path (no SM4+, bounded slots) |
| **legacyFaithful / parity** (`main_config.cpp:967-1035`; scorecard R10/R25) | `legacyFaithful=1` single gate to the vanilla SA path; parity docs/INI debt | Every new config key, asset override and world zone must be forced off under `legacyFaithful` and must not disturb the parity ledger |

## 2. Design pillars

1. **World first, races follow.** The current deliverable is world expansion + remaster (§1): remaster tier (asset amendments, beta restoration, UI/HUD polish) and blended world expansion (SA district extensions, MCLA-inspired LA districts, restored beta areas). Race content lands on that world; race core may run parallel once a district is ready (§9 P0–P3).
2. **All games next to each other is the horizon.** Cross-title interoperability through the shared DX9/scaffold is the architecture north star; every module keeps that boundary honest (no RAGE engine embed, no GPL code, data-driven extension points).
3. **SA first, racing second.** Every race starts from SA's world, SA's vehicles, SA's roads, SA's radar and SA's HUD grammar. Nothing in the racing layer may destabilise the render stack (my AGENTS rule: save/restore every render state; no writes in draw).
4. **Zero mod branding in UI.** Drawn copy never says SkyGFX, SkyGFX+, MCLA, Midnight Club or LARecomp. Race UI reads as first-party: "Street Racing", "Street Race Series", "Club", "Championship", "Time Trial", class letters `D C B A S`. Internal identifiers use the neutral `race`/`world` prefixes only.
5. **Unlock after Los Santos; never a wall.** The racing storyline is a side activity: it appears after the Los Santos chapter of the main game (§6), then chains in parallel to the end; it never blocks a main mission, never replaces the plot, never forces an order with main missions.
6. **User-friendliness #1.** Drive into a marker to race; the menu holds only toggles (on/off, units, difficulty, unlock mode in dev). No setup wizard, no command line, no manual file editing for the normal player. Missing data files fail soft (racing hidden, world pack absent → base SA, game normal).
7. **Bring your own copy; never redistribute.** The repo ships only original data (authored routes, original overrides) and code. Any data or asset derived from a user's own legally owned copy of a newer title (LARecomp's BYO pattern, §4) or from beta-SA material is produced **locally by the user's own tool run**, lives only in the user's game folder, and is never bundled, committed or packaged. Amending SA's own existing assets (roads, signs, props, markings) and restoring beta-cut SA content are first-class parts of the edition (§7.4–§7.5).
8. **Truthful receipts and fail-closed hooks.** Every hook site is byte-verified on the local `gta_sa.exe` before install, fails closed on mismatch, and the same 6-byte-minimum detour discipline the UI-look radar hook locked (`docs/plans/ui-look-preset-plan.md:397-405`).
9. **Small static footprint.** Win32 32-bit / 2 GB VA, no per-frame heap, bounded static tables (max races/checkpoints/opponents/zones), no new render targets, no SM4+ features (§8.6).

## 3. Framing and naming

- **Product framing:** "Definitive San Andreas Edition" — the remaster plus its racing expansion. In-game copy names only activities (`Street Racing`, `Club Series`), never the expansion's engine of origin.
- **DLC logic:** MCLA's structure (four clubs/classes, ranked event ladders, pink-slip ownership bets, checkpoint sprints and circuits, freeway runs, time trials) is ported as an expansion pack on SA territory, gated behind LS story completion and interleaved with the main game as a side story.
- **What "port the races" means:** race *rules and structure* (sprint/circuit/time trial/point-to-point/tournament/pink-slip/club), *routes* as SA-coordinate splines, *classes* D/C/B/A/S mapped to SA handling, *markers* (world pickups + in-race checkpoint volumes), *HUD* (timer, position, lap, speed, route line), *opponents and rubberband*. Not SA script missions, not RAGE physics/streaming, not an Xbox 360 binary port.
- **Non-goals:** rewriting the main story; changing SA vehicle physics globally; replacing the radar/HUD stack; redistributing Rockstar logo/art/audio in the repo or release; running LARecomp or its ReXGlue runtime inside SA; any code reuse from LARecomp under its current licence (§4, §14 D1). User-owned asset conversion and map blending are in scope only at the ladder rungs in §7.3–§7.5.

## 4. LARecomp as scaffold — what we take and what we must not take (reconciled with companion §0/§2/§3)

Verified facts about `https://github.com/mzzvxm/LARecomp` [R] (`docs/reports/larecomp-scaffold-analysis.md`; dispatch brief [O] was superseded on three rows):

| Fact (corrected) | Consequence for this plan |
|---|---|
| Static recompilation of Midnight Club: Los Angeles (Complete Edition, Xbox 360) on the ReXGlue SDK (pinned fork; Clang only; own renderer Plume: D3D12/Vulkan/Metal; `generated/` not in repo) [R §1.1] | Different binary, different engine (RAGE vs RW 3.6), different renderer API (D3D12/Vulkan vs D3D9 SM3.0), different platform. It cannot run inside `gta_sa.exe`; it is a *reference architecture and a dictionary of MCLA runtime facts*, not a drop-in, not a format converter [R §1.1, §1.5]. |
| Ships **no game assets**; user supplies own `default.xex` + `xarchive_*.rpf`; saves are `mc4.sav` (254,032 B) [R §1.1, §3.7] | Confirms the asset policy: same BYO-copy pattern for any MCLA data import (§7). |
| **Licence:** GPL-3.0-only + `LICENSE-ADDITIONAL-TERMS.md` under GPLv3 §7 — attribution/credit in game About, modified versions must rebrand, combining with user-generated recompiled code / vendor SDKs permitted, **whole-project GPL-3.0 consequence** if any code is used [R §2]. skygfx_plus has no licence header on its sources. **CodeX (`Foxxyyy/CodeX.Games.MCLA`) has no `LICENSE` file — treat its code as all-rights-reserved: read for format facts only, never copy code into our tools either** [R §2]. | Copying any LARecomp source, header, generated table, tool script or hook table (even "just the struct" or the rubberband field table) forces the whole project GPL-3.0-only + terms and a rebrand — a one-way operator decision (§14 D1, open). Default: **clean-room** — read public docs/prose, write original code. CodeX is a format-facts reference, not a code source. |
| **Race hooks are runtime plumbing, not a race implementation:** `race_line.cpp` is the **AI drivers' driving-line optimiser** (per-AI planner with a 64-control-point ring, ~66 samples, up to 100 trial moves, curvature/speed/braking-pass time chain; not a visual HUD racing line) [R §1.5, §3.2]; `checkpoint_sweep.cpp` stretches the swept-segment test for script polling above 30 FPS; `checkpoint_effect_fade.cpp` fixes particle fade (25/30 per update, dt bug); `rubberband.cpp` is the two-sided rubberband manager (11×140 B tuning entries from `$/tune/career/RubberBandTune00..10`, catch-up + hold-back, career level); `owned_cars.cpp` raises the 30-owned-car cap; `discord_hooks.cpp` reads the live race object (`*0x8286EBF8`; +8 index, +3088 racer count, +3100 type, +3104 subtype 3=series / 4=tournament; name key `game/Race/<District>/<Type>/<id>`) [R §1.5, §3.1–§3.8]. | The scaffold is the **system decomposition and the rules**, not code: checkpoint shapes/state, two-sided rubberband, AI spline speed profile, series/tournament scoring, minimal HUD set, owned-car concept. Our `src/race/` TUs mirror these responsibilities (§8.1) with clean-room implementations. **There are no race definitions, routes or event tables in the LARecomp repo** — they are game data in the user's `xarchive` + compiled script [R §1.5, §4]. |
| `src/game_marker.cpp/.h` is **the launcher's "a game is running" marker** (named mutex `Local\LARecomp.Game.<key>` / `flock`, FNV-1a of program path) — **not** world markers or beacons [R §0]. | **Correction folded:** do not mirror this module name; `race_markers.*` is our own concept (world entry markers on SA's map), not a port of it. |
| `src/mc_engine/gameplay/hud_units.cpp/.h` (not `hooks/`) is **only the speedometer mph→km/h guest-memory patch** (patches ActionScript constant 2.237→3.6 and `mph` glyphs in `hud.xsf`) [R §0, §3.6]. | **Correction folded:** MCLA's race HUD is Scaleform movies owned by the game; our `race_hud.cpp` is still needed and cites only the *units* idea (unit toggle + label), not a HUD framework. |
| `src/mcla_rage_types.h` holds big-endian helpers + **ambient-density, DoF, city-sector, city, texture, texture-dictionary structs only** — no race/checkpoint/racer/vehicle structs; several offsets are documentation-only UNVERIFIED [R §0, §3.9]. | **Correction folded:** race offsets live in prose comments of individual hook files (MCLA-Xbox360-specific; for understanding, not for use in SA); the header is relevant only as a format hint for map-sector/texture extraction (§7). Never treat a static assert as semantic proof [R §3.9]. |
| `map_warp.cpp/.h` is in `src/mc_engine/gameplay/`, a **debug/mod warp** (F9 / console / `warps.txt`) with a `Racer_Teleport` chain and city-sector AABB table — not a race restart/respawn path [R §0, §3.5]. | **Correction folded:** no port; `warps.txt` (`name x y z [heading]`) is a useful precedent for plain-text data files in a mod folder, and city sectors (304 B record, AABB + name) are the natural unit for world-expansion inventory [R §3.5, §8]. |
| Mod loader: scans `modloader/<mod>/`, converts `.obj/.glb/.gltf` to RAGE drawables by **rewriting a shipped resource as template**, packs into synthetic `xarchive_mods.rpf` appended to archive list; 520 `[[midasm_hook]]` entries in `larecomp_config.toml`; LZX/AES/RPF3/RSC5 code exists [R §1.4, §4]. | Proves user-supplied content is loadable in the recomp; for us it is a measure of how much work a clean-room archive reader is (§7.2) and a warning that MCLA map *geometry* is the top, high-risk ladder rung (§7.3, [R §8]). |

**What we take as scaffold (no licence exposure):** the system decomposition and observed rules (checkpoint gate-line/circle+height-band + 4-state slot + swept-segment test, two-sided rubberband with difficulty level, AI control-point spline + curvature/braking speed profile, series = first-to-N wins / tournament = points over N races, minimal HUD set, owned-car concept, the `city/Race/District/Type/id` naming grammar for race ids), the "rules ported, assets user-owned" data policy, and the BYO-copy importer pattern.
**What we must not take (without D1):** any LARecomp `.cpp/.h/.inc/.toml/.py` content (including "just the struct", hook tables, rubberband field table, addresses+names as a block), `larecomp_config.toml` hook blocks, ReXGlue/LAR-RXSDK code, CodeX C# code, `LICENSE-ADDITIONAL-TERMS.md`-covered files, and any MCLA game asset/save/UI movie. The companion report §3 is the prose bridge: derive behaviour into prose first, then write code from the prose with the LARecomp tree closed [R §2].

## 5. Feature set

### 5.1 Race modes

| Mode | Rule (SA-native) | Notes |
|---|---|---|
| Checkpoint sprint | Ordered checkpoint volumes from start to finish, no laps | Base mode; simplest to land (P0–P1). |
| Circuit (laps) | Closed loop route, N laps (1–5), lap times, fastest lap | Needs loop route validation + lap counter. |
| Time trial | Solo, target time or medal tiers (bronze/silver/gold) | No opponents; good for P1. |
| Freeway / point-to-point | Long cross-map route, no laps; finish gate at destination | Uses SA freeway and countryside roads; cross-city runs. |
| Tournament | Bracket/series of 3–5 events, points per finish, overall winner | Emcee/club series shell (P3). |
| Pink-slip / ownership race | Winner takes the loser's car; player stakes a car from their owned list | Maps to "owned cars" concept; reward path in P3, SA-facing cash/car hook [OPEN]. |
| Club / crew series | Per-club ladder (LS → SF → LV → countryside → desert → airport → off-road → stadium), unlock by beating the club boss race | The side-story spine (§6). |

### 5.2 Class system (D / C / B / A / S)

MCLA-style letter classes re-authored on SA handling. Each class is a **filter over SA vehicle handling data** (not new physics): a class table lists eligible SA model names or handling stats (top speed, acceleration, drive type), race data declares allowed classes, opponents and player vehicles are drawn from the class roster. Mapping is authored in data (`race/classes.ini`), with recommended cut lines in the P1 report: D = street/compact, C = sports coupes, B = muscle/tuner, A = supercars, S = top-tier. Exact model lists are **[OPEN]** (tuning data in P4/R07 report). No change to SA handling files; class eligibility is read-only over existing stats.

### 5.3 Routes, race line, arrows, markers and checkpoints

- **Route file:** ordered float points `(x, y, z, radius, kind)` in SA world coordinates; `kind` = ring | arrow | gate | finish; per-checkpoint optional heading and speed hint. Static arrays, fixed cap (e.g. 64 checkpoints/route, 64 control points) to bound memory. Race ids follow the MCLA name-key grammar `city/Race/District/Type/id` as `ls/downtown/sprint/ls_downtown_01` [R §3.1].
- **Start/route entry markers (world pickups):** at each event's map entrance — a visible world marker with an on-radar icon, triggered by entering the radius (on foot or in vehicle). Preferred path: reuse SA's own pickup/marker/`CRadar` blip so map, radar and pause map behave natively; addresses are **[OPEN]** and byte-verified before install (same method as `docs/plans/ui-look-preset-plan.md:376-412`). Fallback: own draw like `src/render/corona_draw.cpp` (state save/restore, SEH) plus own radar blip list. (Companion §0: LARecomp's `game_marker` is a launcher mutex, not a marker subsystem — nothing to mirror; our concept is SA-native.)
- **In-race checkpoint volumes (rules adopted from MCLA anatomy, clean-room [R §3.3]):** two shapes — **gate line** (width + height, crossed by the swept segment) and **circle with a height band** (radius 22–49 m observed range; gates 46–161 m wide in one trace, not a spec); explicit **4-state slot** (closed / opening 0.5 s / open / closing 0.25 s); **swept-segment test** from the racer's previous-update position to current position (+2 m along velocity) each tick over all open checkpoints × all racers, so high frame rates or teleports cannot skip gates; the per-racer previous position is stored on our racer struct. Primary render path: SA `CCheckpoint` if byte-verify passes (native ring + radar blip + sound); fallback own ring draw (`race_render.cpp`), with the two-effect look (indicator + light column) and ~0.5 s close fade as visual targets.
- **Race line / arrows:** MCLA-style next-checkpoint guidance — world-space chevrons or a radar route line toward the next checkpoint. Preferred cheap path: SA radar route line (`CRadar` route) [OPEN]; fallback: periodic world arrows along the route spline drawn by our own TU. Changing route line/markers/map placement is explicitly in scope per the user ("we can change map and markers and crap") — meaning we author markers/routes on SA's map, not replace the map.

### 5.4 HUD

Own lightweight HUD layer (`race_hud.cpp`), CFont text + rects only, drawn inside the SA HUD pass or after it with full state save/restore. Content mirrors MCLA's minimal set [R §3.6]:
- Timer (whole ms carried across frames, not truncated per frame — the MCLA `dt*1000` truncation bug is not repeated), position (`3/8`), lap (`2/3`), speed (unit toggle `raceUnits`: km/h default, mph option), checkpoint counter, race countdown, wrong-way/next-checkpoint hint.
- Units follow the MCLA `hud_units.cpp` *idea* only (unit conversion + label) — no code copied; LARecomp's `hud_units` is only the mph→km/h guest-memory patch, not a HUD framework [R §0, §3.6].
- Minimap/radar route: native SA radar blip/route if verified, otherwise event marker blips only.
- Never draws in menu/pause map; no per-frame heap; no mod branding.

### 5.5 Opponents, AI and rubberband

- **Opponents:** real SA vehicles spawned from the class roster, coloured/liveried where possible. Spawn, ownership, cleanup on finish/abort/death/save-load is the hard part (SA `CVehicle` lifecycle, world remove, refcounts) — spike first, then rail-follow.
- **AI model (recommended, concept from MCLA's AI planner [R §3.2]):** a route spline with a **control-point ring** (≤64 control points, ~66 samples); per-sample speed profile derived from curvature, grip and braking limits with a **backward braking pass** then a **forward speed pass**; bounded steering/throttle controller following the profile. Compute the profile on route load or at a fixed cadence (MCLA capped its planner at 30 Hz because it cost ~20 % race CPU at high FPS) — never per frame per opponent. No reliance on SA mission-driving tasks (fragile, undocumented). Ladder: P2a rail-follow ghost/deterrent racers (collisions with player optional/off) → P2b real-traffic interaction if proven stable.
- **Rubberband (two-sided, concept from MCLA [R §3.4]):** a small tune table per difficulty level with **catch-up** (AI behind: throttle/speed ceiling rising with gap) and **hold-back** (AI ahead: throttle floor/leash shrinking as it gets further ahead), distance bands ahead/behind, a home-stretch behaviour (final segment) and a "player close" anti-bump throttle; difficulty level stored in the progress file and advanced by wins/losses. Simplified to a bounded speed multiplier (e.g. 0.85–1.15) in the first landing but **never catch-up only**; `raceRubberbandStrength` scales the whole table; optionally affects the player only via a bounded vehicle-speed hook — default OFF, never touches handling files. Receipts on change only. (MCLA's "disable rubberband" also removes the hold-back leash and makes races harder, not fairer [R §3.4] — our off switch says so in its row note.)

### 5.6 Rewards and ownership

- Cash reward on win/place; car unlock/pink slip; garage/story unlock where it makes sense.
- Reward application through SA-native calls is **[OPEN]** (cash/stat hooks, vehicle handover). Safe fallback for P3: rewards are recorded in the race progress file (`race_progress.dat`) and surfaced in-race (owned-car list for pink-slip races, garage unlock flag); SA cash/garage hook is added only after byte-verify. Never fake a reward in the UI that has no effect.

### 5.7 Progression map (SA cities; expanded world districts are additive, §7.5)

| Tier | Territory | Unlock | Notes |
|---|---|---|---|
| 0 | Los Santos | after LS story stretch (§6) | Starter club ladder; entrance marker in LS. |
| 1 | Los Santos (stadium / airport) | finish LS club series | Stadium circuit, airport time trial. |
| 2 | Countryside + desert | finish tier 1 | Point-to-point + off-road. |
| 3 | San Fierro | finish tier 2 or main-story SF progress | Street series + freeway run. |
| 4 | Las Venturas | finish tier 3 | Casino-strip circuit, freeway championship leg. |
| 5 | Four-cities championship | near endgame (§6) | Final series; available once tier 4 done and endgame reached, never forced. |

Tiers are data-driven (`race/series.ini`); the unlock conditions are authored, not hardcoded, so re-ordering is a data edit. With the blended world (addendum 2/3) the tier table gains a **districts layer**: authored race zones (SA district extensions + grafted MCLA-LA districts + restored beta areas, §7.5) register in the same `series.ini` as extra territories; a district only appears once its asset pack is installed and `worldZoneEnable=1`, otherwise the tier falls back to the base-SA route list.

### 5.8 Data format sketches (P0 spec; exact grammar frozen by R01)

Text, INI-like `key=value` plus one row per checkpoint; no JSON dependency (the tree carries only `external/ini_parser.hpp`). All caps are compile-time constants in `race_internal.h` so the loader can reject oversize files before reading them.

```
# race_packs/base/races/ls_stadium_sprint.race
version=1
id=ls_stadium_sprint
title=Stadium Sprint
mode=sprint                 ; sprint|circuit|timetrial|pointtopoint|tournament|pinkslip|club
territory=los_santos        ; los_santos|stadium|airport|countryside|desert|san_fierro|las_venturas|championship
class_mask=D|C              ; allowed classes (letters)
laps=0                      ; >0 only for circuit
route=routes/ls_stadium_sprint.route
entry=2450.0,-1680.0,13.5,3.0   ; world pickup x,y,z,trigger radius
reward_cash=5000
reward_car=                       ; optional SA model name (owned car unlock)
series=ls_club                    ; optional series id
unlock=ls_done                    ; ls_done|tier:<n>|always (authored gate condition)
```

```
# race_packs/base/routes/ls_stadium_sprint.route
version=1
n=6
# x, y, z, radius, kind(0=ring,1=arrow,2=gate,3=finish), heading(deg, optional)
0  2320.0 -1690.0   13.0  6.0  0
1  2100.0 -1720.0   12.0  6.0  1
2  1900.0 -1780.0   11.5  6.0  1
3  1760.0 -1900.0   10.5  7.0  2
4  1830.0 -2050.0   10.0  7.0  2
5  2010.0 -2040.0    9.5  8.0  3
```

`classes.ini` maps each class to SA models or a handling-stat filter; `series.ini` lists tier order, point values, boss races and the endgame condition. Example:

```
# race_packs/base/series.ini
[series.ls_club]
title=Los Santos Club Series
requires=ls_done
events=ls_stadium_sprint,ls_docks_circuit,ls_freeway_tt
boss=ls_boss_pinkslip
points=10,6,4,2
[next]
tier=countryside_desert
```

Coordinates in the examples are illustrative placeholders — R01/R28 author and drive-test real SA road coordinates; no coordinate is claimed road-accurate until the pack is reviewed in-game.

## 6. Unlock gate and side storyline (addendum — binding)

**Rule.** Racing content is invisible until the player finishes the **Los Santos stretch** of the main story. Then, and only then, it appears as a side activity with its own thread that runs in parallel to the rest of the game's adventures **until the end**, and never replaces or blocks the main plot.

**Gate design (P3, `race_story_gate.cpp` + `race_progress.cpp`):**

| Layer | Design | State |
|---|---|---|
| Config override | `raceUnlockMode`: `0` = story gate (default), `1` = always unlocked (dev/test), `2` = never. `raceUnlockForce` is not a separate key; mode 1 is the test key. | spec locked here |
| Persistent state | `raceProgress` (bitflags: ls_unlocked, tiers done, cars owned, club completion) stored in `race/progress.dat` beside the config; written atomically (tmp + rename), versioned, checksummed. Per-save-slot binding is **[OPEN]** (§14 D7). | P3 |
| Detection candidate A (primary) | **SA mission-flag / script-global read** — the Los Santos chapter completion is a mission-progress flag inside SA's script space; one guarded hook/read on the local `gta_sa.exe`, byte-verified, fail-closed. Exact global/hook address is **[OPEN]** — R20 spike documents it; not invented here. | P0 spike item, P3 install |
| Detection candidate B (fallback) | **Mission-pass hook** — hook the game's mission-complete path and latch "LS chapter done" when the LS story block's final mission passes (by script name/ID, authored in data as a list). Address/script-name list **[OPEN]**. | P3 if A fails |
| Detection candidate C (fallback) | **Save/stat heuristic** — read the city-unlocked / LS-progress stat if one is verified; otherwise not used. | rejected unless verified |
| Enable trigger | On gate satisfied, the race subsystem arms: a one-shot receipt `[Race] unlock gate=ls_done`; LS starter marker becomes visible on map/radar; optional contact call/marker in LS (SA phone-call UX **[OPEN]**). | P3 |
| Fail-closed | If the detection hook fails byte-verify or the module is disabled, the gate stays locked, `raceEnable` path stays inert, one-shot `[Race] gate skipped reason=prologue_mismatch` (or `absent`), base game unaffected. | P3 |

**Side-storyline shape (no forced order):**
- After unlock, the racing story runs as an independent ladder of club/crew series across SA territories (§5.7), interleaved in the world as markers. Main story missions ignore it; the player can do zero, some, or all races between any main missions.
- The final race/championship is **available near the endgame** (configurable data condition: tier 4 complete + endgame flag/hook **[OPEN]**); it stays available until played, at any point before the end.
- Finishing the championship closes the racing storyline (credits/receipt `[Race] series complete final=1`) without touching the main story's ending.
- Narrative in-world framing (club bosses as SA mission-style contacts) uses only neutral SA-native copy; no Rockstar character/asset reuse.

## 7. Content sources — MCLA data import, asset strategy and blended map (user-owned copies only)

### 7.1 What a user's own copy could supply vs what we build natively

| Data | Source in user's copy | We use it? | Native alternative |
|---|---|---|---|
| Event definitions (names, modes, classes, rewards, ordering) | Likely: compiled RAGE script + per-city race tables, `$/tune/...` career files, localisation strings `game/Race/<District>/<Type>/<id>` — **location [UNVERIFIED]** without an MCLA copy [R §4] | Optional pack; remapped to our `.race` format; names/district inventory first (string tables), not promised as events until inspected | Authored `race/*.race` events |
| Route splines / checkpoints | Likely script/sector resources — **not verified**; MCLA checkpoint objects are runtime (`mcCheckpoint`, 368 B: gate line or circle + height band) [R §3.3, §4] | **Coordinate remap** onto SA territory (§7.3b) only | Authored SA-coordinate routes |
| Car class members / names | `$/tune/career` tune text + vehicle `.lst`/`.xcc` configs [R §4] | Class *names/structure* only; SA models substituted | `race/classes.ini` over SA handling |
| Map districts / LA geometry | City sector resources (`.xct`/`.xcs`; `grmCitySector` 304 B AABB + name; road material/road network resources) + city LODs [R §3.5, §8] | **Ladder rung 2–3 / §7.5 M3–M4 only** — inventory/anchors now; converted geometry user-run, never bundled, report-only for full districts | SA's own map |
| Textures/models/audio | Texture dictionaries (`.xtd`/`.xtl`; BC1/BC3 mostly convertible, CTX1/swizzle hard), drawables (RAGE type 6/63), audio not exposed [R §8] | **User-run conversion only** (textures first; cherry-picked props at rung 2); never bundled in repo or release; audio out of scope | SA's own assets, amended by original overrides |

### 7.2 Importer tool design (`tools/race/` and `tools/asset/`, never shipped in ASI)

- Runs on the user's machine, Python 3 stdlib only (optional Pillow for textures), pointed at the user's own MCLA Complete Edition folder (`default.xex` + `xarchive_*.rpf` + `xarchive_cache.rpf`) [R §8]. **Clean-room only:** no LARecomp code, no GPL code, no CodeX C# code (CodeX has no licence file — format facts only) [R §2].
- Clean-room reader work needed, per the companion's difficulty table [R §4, §8]: **RPF3** TOC (AES-256 ECB, hash-keyed names, entry walk) + LZX inflate; **RSC5** segment decompress + pointer relocation; then type parsers only for what is needed first — **text tune files (`RubberBandTune00..10`, `Parts.gtun`, `exterior.gtun`, `*.lst`, `*.xml`) = Low difficulty, best first target; localisation strings = race/district inventory; city sector headers/AABBs = district map; texture dictionaries = Medium; geometry = High/XL** [R §4, §8(1)].
- **Phase 1 of the tool = read-only archive lister spike** (`tools/asset/list_xarchive.py`, replacing the earlier `rpf_probe.py` idea): prints directory paths/hashes/sizes; first outputs wanted are (a) `tune/career` + `tune/...` file list, (b) localisation strings with `game/Race/...` keys → race/event/district inventory, (c) city sector resource names + sector count/AABB extents, (d) road material/road network resource names [R §9.3 step 2]. It never saves extracted game bytes to the repo.
- **Phase 2 (P5)** = race importer: validated `race/*.race` + `race/routes/*.route` + `race/classes.ini` in our text format into the game's `race/imported/` folder, from whatever the lister proved exists; nothing copied back into the repo; manifest with hashes; refuses to write outside its output dir; no network.
- **Hard guardrails:** output only under a user-local output dir (default next to the tool, never the repo); synthetic fixtures only in tests (never a real MCLA-derived fixture committed); clear log of what was skipped; never touches the game's files [R §8(1)].
- If no copy is present, the tools exit cleanly and the game ships with authored data only. Both are optional for every player; event extraction is **not promised** until a real copy is inspected [R §9.1].
- **Licence/legal:** the tools read user-owned data on the user's machine and emit derived race definitions / neutral intermediates; they ship no game data. This position is stated in the P5 report and was **not** legally reviewed — keep tools in `tools/`, out of the release ASI, and documented as user-run only [R §2, §8].

### 7.3 Realistic assessment and safe ladder

Direct MCLA map import into the SA world (RAGE `.rpf` districts → RW DFF/TXD streaming, collisions, 2 GB VA, D3D9, SA's 1.0-US engine) is **high-risk**: different coordinate/scale conventions, geometry containers (RAGE drawable vs RW DFF), collision systems (RAGE bounds/fragments vs SA COL — no converter known), texture formats (CTX1/swizzle), streaming and memory; the companion's judgement is that **a full district is likely infeasible in-process on current evidence; a handful of static landmarks is plausible** [R §8(3)]. The plan commits only to the safe ladder (aligned with the companion's rung list [R §8(3)]):

- **(a) P1–P4 (committed):** port MCLA *rules/events/classes* re-authored on SA roads with authored SA-coordinate routes. No MCLA data needed; fully native. (Companion rung 0.)
- **(e) P1 (committed, tooling + original overrides):** *amend SA's existing assets* — texture-level overrides first (own original overrides shippable; user-converted MCLA textures like asphalt/road decals/signage applied locally through our texture-by-name override or the user's standard SA texture tools = companion rung 1), plus IDE/IPL data for authored road/prop additions (§7.4).
- **(b) P5 (committed, tool-assisted):** *coordinate remap* of MCLA routes onto SA territory — a mapping table maps MCLA district/route control points to an anchor + scale + rotation over an SA city area so an imported route becomes driveable on SA roads; validate every checkpoint lands on/near a road (snap to nearest road node if a road graph is available [OPEN], else manual review list).
- **(c)/(d) P5+ stretch (report + one-asset spike only):** MCLA-LA *districts* grafted onto/alongside SA's Los Santos (down-town / freeway / underground / airport) and **beta-SA cut map pieces restored** — the blended map of §7.5; one cherry-picked prop/landmark converted to DFF+TXD+simple COL and placed via custom IPL/IMG is the **rung-2 gate** (XL effort; quality [UNVERIFIED] [R §8(3)]); full district import stays report-only; anything "all games side by side" is a separate-process launcher horizon, not an in-process merge [R §8(4)].

### 7.4 Asset strategy — port where the user owns a copy, amend what SA already has, restore beta cuts

The user's second addendum asks to port assets from newer titles **where it fits**, amend existing ones, and combine LA + SA + beta data into a better San Andreas. Policy first, mechanics second.

**Asset policy (binding, extends pillar 5):**
1. **Bring-your-own (BYO), local only.** Any asset converted from a newer title (MCLA LA, or any other title the user legally owns) is produced on the user's machine by a tool they run, from their own copy, into their own game folder. Nothing converted is committed to the repo, shipped in the release archive, or distributed by the project — the same policy LARecomp states for its own BYO `default.xex`/`xarchive` requirement (§4).
2. **Original overrides are shippable.** Improvements authored by the project itself (higher-res road markings, road signs, race props, checker/arrow billboards, gate arch models, start-line decals) are original work and may ship in `asset_packs/base/` as a local override pack.
3. **Amend, don't replace the world.** Overrides layer on SA's own DFF/TXD/IPL/IDE entries by name (e.g. replacing a road TXD or adding an IDE object for a race gate) so SA's world, collisions and streaming remain the source of truth. Every override is removable; the game must still run with the pack absent.
4. **No asset bytes in the ASI.** The ASI reads an asset override manifest only; content lives as loose files in the game dir, loaded through SA's own RW streaming (or a small local pack loader); nothing is embedded in `resources/*.cso` / `Resource.rc` unless it is original and small.
5. **Beta restoration is research-led.** Only content that is publicly documented/fan-archived from beta builds (cut vehicles/models, textures, map pieces, HUD icons, mission data) is considered; where only *data definitions* exist (missions, race events, vehicle stats) they are re-authored as original data; where binary assets come from a beta disc the user owns, they follow rule 1 (BYO, local). No beta binaries are sourced, mirrored or linked by the project.
6. **Legal position is documented, not assumed.** P5 closes with an asset-policy report listing what ships, what the user must own, what the tools emit, and what was excluded. Not a legal opinion (§14 D12).

**Asset categories and what "amend" means:**

| Category | Example | Source | Ships in repo? | Format / pipeline |
|---|---|---|---|---|
| Road surface + markings | Lane lines, arrows, crosswalks, race start grid | Project original or user-owned newer-title textures | Original only | TXD override by name; DFF/IPL unchanged where possible |
| Road signs / props | Highway signs, direction boards, race gates, cones, barricades, floodlights | Project original models + user-owned conversions | Original only | New DFF + IDE/IPL entries via a `race` IDE section; collisions from SA's own simple collision rules or COL library if original |
| Race props | Checkpoint ring mesh, arrow billboard, start/finish arch | Project original | Yes (small, original) | DFF + TXD in `asset_packs/base/raceprops/`; or drawn (ring/arrow) by `race_render.cpp` with no asset at all |
| Vehicles (amend) | Paint/livery variants, wheel swaps of existing SA models | SA models amended by original textures | Original only | TXD override by model name; no new handling |
| Vehicles (port) | MCLA car meshes/textures | User's own MCLA copy | **Never** | DFF/TXD conversion needed (RAGE mesh → RW DFF, textures → TXD); user-run tool; SA wheel/​damage conventions must be met [OPEN] |
| Beta-cut SA content | Cut vehicles, HUD icons, textures, map pieces | Public beta documentation / user-owned beta disc | Never as binary; original re-authoring only | Same DFF/TXD/IPL/IDE path; keep a provenance sheet per item [INF] |
| MCLA map districts | LA downtown, freeway, underground, airport zones | User's own MCLA copy | **Never** | RAGE map → RW DFF/TXD/IPL/IDE conversion + collisions + streaming; high risk (§7.5) |

**Format notes (what we deal with on SA's side) [R §8(2)]:** SA v1.0 US reads RenderWare 3.6 assets through its baked RW layer (`AGENTS.md` Gotchas: WRAPPER/EAXJMP over baked addresses, no RW 3.7 replacement): models are **DFF**, textures **TXD**, archives **IMG** (`models/gta3.img` and friends), world objects placed by **IPL** + defined by **IDE**, collisions via **COL** files, missions/scripts in `main.scm`, audio in `AUDIO\`. Replacing one means matching geometry, material, collision and streaming, not just the mesh. **What skygfx_plus already has in-tree:** texture lookups via `models/texdb.txt` material table (parsers `src/extras/texdb*.cpp`) for PBR material assignment, wheel naming/atlas (`src/extras/wheels.cpp`), custom shaders; there is **no general DFF/TXD/IMG modloader in the ASI** and `tools/` has no IMG/TXD builder. So local amends today are (i) textures through our material/shader path where supported, (ii) files the user replaces with standard community tools (SA ModLoader, IMG editors), (iii) a future own override layer. MCLA ships RAGE formats inside `xarchive_*.rpf` (RPF3: AES-256 TOC, hash-keyed names, LZX; RSC5 resource wrapper; drawables type 6/63; texture dictionaries `.xtd/.xtl`; city sectors `.xct/.xcs`) — every imported asset needs a **format bridge** (RAGE mesh/texture → DFF/TXD, plus placement/IDE/IPL entries and collision data). Proposed own override layer (companion §8(2)): a `skygfx_assets/<pak>/` folder read by the ASI at init (never repo data), starting with **texture-by-name** (`textures/<name>.dds` applied at bind by name) and wheel/prop model replacement only if the D3D9/RW 3.6 path allows; never include third-party modloader code — document the user-side standard route and keep our layer small and reversible by config off. [OPEN] own ASI override folder vs documenting the standard user-run modloader workflow (§14 D13; decide in P1 W04 spike).

### 7.5 Blended map concept — one San Andreas hosting SA missions and MCLA race districts

The addendum-2 goal: a **blended map** — San Andreas as the base, with (1) **beta-SA cut map areas restored** where publicly documented (e.g. cut map zones/interiors/roads — exact list is research-led [INF]), and (2) **MCLA-style LA districts grafted onto or alongside SA's Los Santos** so SA missions and MCLA races share one world. "Where it makes sense": districts are added as new zones (down-town core, freeway network, underground, airport/port) connected to SA's existing LS road grid at a few authored connection points; race-only routes may run through both SA roads and new zones. Main SA missions keep their original paths; no SA mission is relocated.

**Ladder (staged, each rung gated by the previous proof):**

| Rung | What | Phase | Risk | Proof required to advance |
|---|---|---|---|---|
| M0 | Data-only on SA's map — authored routes + markers, no asset changes | P1 (data) → P2–P3 (races) | Low | Races run (§12.6–12.7) |
| M1 | Original asset overrides (markings, signs, race props) via `asset_packs/base/` — **remaster tier, P1 lead** | P1 | Low–Medium | Override pack loads, game runs with pack absent, no collision/stream regression |
| M2 | Beta-SA restoration research + first restored pieces (textures/icons/cut props; then cut map pieces) — **remaster tier, P1+** | P1 (research/v1), P5 (v2) | Medium | Provenance sheet per item; no binary redistribution; boot with restored pieces absent/present |
| M3 | MCLA-LA district conversion spike: **inventory first** (archive lister → districts/sectors/road materials), then **one cherry-picked prop/landmark** converted to RW DFF+TXD+simple COL and placed via custom IPL/IMG (companion rung 2 gate); a whole district converted to a world zone is report-only on current evidence [R §8(3)] — **world-expansion lead** | P0–P1 spike (W03/W08), P2 prototype (W10) only if go and only for cherry-picked pieces | High–Very high | VA budget measured (32-bit, 2 GB), streaming/collision proof, no crash across load/unload, fails closed when data absent; whole-district = go/no-go report |
| M4 | Blended world: several MCLA districts connected to SA LS + beta map pieces + SA missions coexisting — inside the ASI: report-only; **"all games next to each other" = separate-process horizon** (a thin launcher/host shell starting each game's own executable as its own side-by-side mode, sharing only own-authored save/progress/race data; no engine merge) [R §8(4)] | P6+ stretch report (W14) | Very high | M3 proof × districts, save compatibility, traffic/ped density check, full soak; horizon: launcher design, separate process, no code sharing |

**What stays true at every rung:** SA's map is never replaced; every added zone is optional data with a clean off switch (config `worldZoneEnable=0`; `worldAssetPackEnable=0`; `betaRestoreEnable=0`); main story missions are never relocated or blocked; the blend must be removable by deleting the user's local pack folder; asset additions follow §7.4 policy. Rungs M3/M4 are **not committed code** — M3's in-process prototype is gated by an explicit go/no-go decision (§14 D11) and M4 is a report (§10 W14 / §14 D15).

**Tooling sketch (`tools/asset/`, P5, report-first; user-run only) [R §8(1), §9.3]:**

- `tools/asset/list_xarchive.py` — **read-only archive lister spike** (first tool): RPF3 TOC walk + LZX inflate from public format facts, prints directory paths/hashes/sizes; first outputs: `tune/career` + `tune/...` file list, localisation strings with `game/Race/...` keys (race/district inventory), city sector names + sector count/AABB extents, road material/road network resource names. No asset extraction to the repo.
- `tools/asset/convert_texture.py` — texture dictionary → DDS (BC1/BC3 first; CTX1/swizzle later) for the assets the user selects; output only under the user's game-dir pack folder.
- `tools/asset/convert_mesh.py` / `ipl_ide_gen.py` — RAGE mesh → RW DFF conversion (**not implemented in P5** unless the one-prop spike (W08/W13) proves feasibility) and IDE/IPL placement rows for converted objects at authored anchors (SA world coordinates) + collision stub list for manual authoring.
- `tools/asset/beta_provenance.md` — provenance sheet template listing each restored beta item, public source/documentation, licence status (BYO vs original), and where it sits in the pack.
- **Never:** bundled converted assets, automatic download of game data, saving extracted game bytes into the repo, committing MCLA-derived fixtures (synthetic only), or tools shipped inside `skygfx.asi`.

Platform constraint that governs the whole ladder: SA v1.0 US is Win32 32-bit with a 2 GB VA budget; a 3 MB ASI plus SA's own textures already use a large share. New zones are therefore **loaded on demand** (race-only zones stream in at race start and unload at finish) [OPEN], and a VA measurement is a gate for M3 rather than an afterthought.

## 8. Architecture — `src/race/` + `src/world/` modules in skygfx_plus

### 8.1 Translation units (proposed; new directory `src/race/`)

| TU | Responsibility | Phase |
|---|---|---|
| `race_data.cpp/.h` | Text-format parser for `race/*.race`, `routes/*.route`, `classes.ini`, `series.ini`; fixed arrays; validation; one-shot `[Race] data load` receipt; bounds 64 checkpoints / 64 control points / 16 grid slots, bounded strings, invalid file → `[Race] data skip id=... reason=...` [R §7] | P0 |
| `race_state.cpp/.h` | Race session state machine (idle → armed → countdown → running → finished/aborted), current event, timers | P2 |
| `race_core.cpp/.h` | Loop entry: per-frame tick (called from one hook or game loop), mode dispatch, finish detection | P2 |
| `race_checkpoints.cpp/.h` | Checkpoint volumes (gate line or circle+height band), 4-state slots, swept-segment tests, ordering, laps, split/lap times [R §3.3] | P2 |
| `race_markers.cpp/.h` | World entry markers + radar blips; arm/trigger by proximity (our own concept — not LARecomp `game_marker`, which is a launcher mutex [R §0]) | P2 |
| `race_render.cpp/.h` | Own-draw fallback for markers/checkpoints/arrows (state save/restore, SEH, no heap) | P2 |
| `race_route.cpp/.h` | Route spline sampling, control-point ring, next-checkpoint race line, arrows | P2 |
| `race_hud.cpp/.h` | Timer (ms carried), position/lap/speed/checkpoint/countdown text + rects via CFont, units [R §3.6] | P2 |
| `race_modes.cpp/.h` | Sprint, circuit, time trial, point-to-point rules | P2 |
| `race_opponents.cpp/.h` | Spawn/own/cleanup opponent vehicles from class roster | P3 |
| `race_ai.cpp/.h` | Spline path-follow control-point ring + curvature/braking speed profile + steering [R §3.2] | P3 |
| `race_rubberband.cpp/.h` | Two-sided tune table (catch-up + hold-back, distance bands, home stretch, player-close) per difficulty level, clamped [R §3.4] | P3 |
| `race_series.cpp/.h` | Series (first-to-N wins) / tournament (points table) / club ladder, championship [R §3.8] | P3 |
| `race_rewards.cpp/.h` | Cash/car/pink-slip/garage rewards (progress file + verified SA hooks) | P3 |
| `race_progress.cpp/.h` | `progress.dat` load/save/atomic write/version/checksum | P3 |
| `race_gate.cpp/.h` | Los Santos unlock gate: story detection hook (byte-verified, fail-closed) + config overrides | P3 |
| `race_hooks.cpp/.h` | Hook install/guard table for the module (single install entry called from `main_hooks.cpp`) | P2 |
| `race_internal.h` | Shared internal types, bounds, receipt macros | P0 |

Each TU's report states its bounds (max races, max checkpoints, max opponents), its receipts, and its hardening pass.

**World expansion module — `src/world/` (proposed; addendum 2/3, world-expansion-first):**

| TU | Responsibility | Phase |
|---|---|---|
| `world_assets.cpp/.h` | Asset-override pack manifest reader (`skygfx_assets/<pak>/pack.ini` per [R §8(2)], or `asset_packs/base/`), texture-by-name first, override list (TXD/DDS/DFF/IDE/IPL entries, zone objects), presence/absence checks; never embeds assets | P1 |
| `world_zones.cpp/.h` | Zone registry authored from data (`race_zones/<district>/zone.ini` + generated IDE/IPL + collision list); enable/disable, anchor transforms | P2 |
| `world_stream.cpp/.h` | On-demand load/unload of a race-only zone at race start/finish; VA guard, fail-closed when data absent; no per-frame heap | P2 |
| `world_hooks.cpp/.h` | Hook install/guard entry for zone streaming (called from `main_hooks.cpp`), byte-verified, SEH-fenced | P2 |
| `world_render.cpp/.h` | Optional: own-draw race props/markers when no DFF asset is present (shares `race_render.cpp` primitives, not a second path) | P2 |

World tables are static/fixed like race tables (e.g. 8 zones, 512 zone objects, bounded DFF/TXD name lengths). Asset content itself is loose files in the user's game folder (`asset_packs\`, `race_zones\`), never compiled into the ASI or `Resource.rc`.

### 8.2 Integration points

- **Install:** `src/core/main_hooks.cpp:156` `installDeferredHooks()` gains one call `Race_InstallHooks();` (after the existing scene/env/mirror/shadow installs, `:171-186` idiom). **Single-writer lock on `main_hooks.cpp`.**
- **Config:** append race keys at the END of `struct Config` (`src/skygfx.h:1054-1055` shows the append-only pattern after `uiPreset`), parse/clamp in `src/core/main_config.cpp` (same pattern as `legacyFaithful` `:2404-2406` and `customSkinning` `:2411-2413`), fresh-INI block near `:2759-2762`, `ADD_IF_MISSING` near `:2836-2837`, `saveConfigTo` near `:3548-3552`, and `applyLegacyFaithfulOverrides` (`:967-1035`) forces race off (`raceEnable = 0`) beside the UI-skin lines `:1033-1035`. **Single-writer lock on `skygfx.h` + `main_config.cpp`.**
- **Config keys** (`[SkyGfx]` section): **race (12)** — `raceEnable` (0/1), `raceUnlockMode` (0 story / 1 always / 2 never), `raceHudEnable`, `raceRouteLineEnable` (0/1), `raceUnits` (0 km/h, 1 mph), `raceDifficulty` (0 easy / 1 normal / 2 hard), `raceOpponentsEnable`, `raceRubberbandEnable`, `raceRubberbandStrength` (float clamp 0..1), `raceDataDir` (bounded string, default `race`), `raceProgress` (version int), `raceGateDebug`; **world/asset (4)** — `worldAssetPackEnable` (0/1), `worldZoneEnable` (0/1), `betaRestoreEnable` (0/1), `worldDataDir` (bounded string, default `asset_packs`). That is **16 new keys** (12 race + 4 world); rows follow in P4 (§8.3).
- **Data / save location (game dir `E:\games\gtasa_skygfx_plus\`):** `race\` with `races\*.race`, `routes\*.route`, `classes.ini`, `series.ini`, `imported\` (importer output), `progress.dat`; `asset_packs\` with `base\` (original overrides: markings/signs/race props), `beta\` (user-restored beta content, local), `pack.ini` manifest; `race_zones\` with per-district folders (`zone.ini`, `objects.ide`/`.ipl`, DFF/TXD/COL — local, user-built). Repo ships `race_packs\base\` and `asset_packs\base\` (original authored data/packs, copied to game dir by the deploy step or on first run [OPEN]); no Rockstar/MCLA/beta binary data in repo.
- **Receipts:** `[Race]` tag family — `[Race] data load races=%d routes=%d ok=%d`, `[Race] hooks installed ok=%d skipped=%d`, `[Race] unlock gate=%s ls_done=%d`, `[Race] start id=%s mode=%s cls=%d`, `[Race] checkpoint i=%d/%d split=%.2f`, `[Race] finish place=%d time=%.2f`, `[Race] fault where=%s` (failure-only), `[Race] gate skipped reason=...` (one-shot). One-shot/change-only/throttled only; never per-frame.

### 8.3 Menu placement, registry counts and native page map

Current numbers (live tree): 29 sections (`src/core/menu_sections.cpp:79-184`), 8 native categories (`src/core/menu_native.cpp:1445-1456`), 7 ImGui tabs (`menu_sections.cpp:220-232`), 7 ImGui tools (`menu_sections.cpp:238-261`), settings row macros `G(...)`/`rW/rE/rEo/...` (`src/core/menu_settings.cpp:87-117`), and the `ui_preset` row is already in Main/Effects (`menu_settings.cpp:160-163`). Baseline counts: 361 rows / 316 keys (`docs/reports/rockstar-parity-gap-scorecard.md:135`); with `ui_preset` landed → **362 rows / 317 keys** (dispatch-verified).

**Recommendation (P4):** append one new section `{ "Race & World", ... }` as index 29 in `s_menuSections[]` (`kSectionCount` 29 → 30) and hang it under the existing **General** category (`kCat_General` `{ 1, 29 }`); ImGui: append `"Race & World"` to `kTabMembersSystem[]` (SYSTEM tab; `kImGuiTabMaxMembers = 16` has room). Native root stays 8 categories + Back; 12-slot budget unaffected (new section's own pages obey 10/11 content slots; 12 rows fit one page with desc + header + Back = 15 slots > 12, so the section paginates: group headers consume slots as in the current builder, `docs/plans/gta6-look-menu-rearrangement-plan.md:189-199`). Do **not** add a 9th category or an 8th ImGui tab in v1; do **not** build a new native page kind — race entry is **marker-driven in the world**, and the section holds settings rows only.

Rows (12 rows proposed) and count impact: race rows `raceEnable`, `raceUnlockMode`, `raceHudEnable`, `raceRouteLineEnable`, `raceUnits`, `raceDifficulty`, `raceOpponentsEnable`, `raceRubberbandEnable`; world rows `worldAssetPackEnable`, `worldZoneEnable`, `betaRestoreEnable`, `worldDataDir` → **362 → 374 rows, 317 → 333 keys** (12 rows, 16 new keys; 4 race dev keys `raceRubberbandStrength`/`raceDataDir`/`raceProgress`/`raceGateDebug` stay INI-only unless post-review approves rows). Counts are reconciled in the P4/P6 reports: `native-menu-execution-report.md`, `native-menu-page-map.md`, `settings-qol-parity-gaps.md`, `ini-key-audit.md`, and the `[NativeMenu]` `sections=` / row-count receipts become 30 sections. `menu_native.cpp` (serial), `menu_native_bridge.cpp`, `menu_internal.h`, `menu_core.*` are single-writer and touched only by the P4 menu agents listed in §11.

### 8.4 Other integration constraints

- **Win32 2 GB VA:** all race tables static/fixed (e.g. 64 races, 64 checkpoints/route, 16 opponents, 128 owned-car slots); strings bounded `snprintf`; no per-frame heap; no large textures.
- **D3D9 SM3.0:** arrows/rings via existing immediate-mode/Im2D or SA checkpoint rendering; if a new shader were ever needed it would be ps_3_0/vs_3_0 only via FXC → CSO → `Resource.rc` — not planned; no SM4+.
- **Hook discipline:** byte-verify prologue at runtime (`VerifySiteBytes` pattern, ui-look plan `:399-405`); minimum safe detour measured from instruction boundaries; fail closed; SEH-fenced hook bodies; one-shot install receipt.
- **No GPL code:** `src/race/` is original; LARecomp is design reference only unless §14 D1 changes.
- **Hardening (every race lane):** null guards on every engine pointer (`RwFrame`, `RwCamera`, `CVehicle`, `CPlayerPed`), bounded buffers, no writes in draw, render-state save/restore around any own draw, cleanup of spawned vehicles on abort/death/save-load/quit, matching release/refcount, `__finally`/SEH ownership, idempotent install, receipts no-flood, rollback config `raceEnable=0`.

## 9. Phased roadmap P0–P6 (world-expansion + remaster first — addendum 3)

Priority order re-locked by addendum 3: **P0–P3 lead with the remaster tier and the blended world expansion; the race/MCLA side story is bolted onto that expanded world.** Race core follows the world work, or runs in parallel from P2 once a district is ready. Every phase keeps the `legacyFaithful`/parity gates intact (new keys and packs forced off) and the "+not bundled" asset policy (§7.4).

### P0 — Foundations: asset policy, beta research, world-expansion spike, race data spec
- **Remaster/world lead:** asset policy + override-pack format spec (`asset_packs/base/pack.ini`, override-by-name rules for TXD/DFF/IDE/IPL) and repo layout (W01); beta-SA cut-content research report + provenance sheet template (W02); world-expansion feasibility spike — anchors for MCLA-LA districts vs SA Los Santos, VA/streaming/collision/format go/no-go for rung M3 (W03); asset-policy legal note (part of W01).
- **Support lanes (parallel, small):** race text-format spec + parser + validator (`race_data`) (R01); single build-integration lane adding `..\src\race` + `..\src\world` include dirs and P0–P2 TUs to `build/skygfx.vcxproj` (+filters) (R02); config keys 12 race + 4 world, parse/clamp/fresh/ADD_IF_MISSING/save/legacyFaithful-off (R03); wave check of P0 (R05/R09-style audit folded into one P0 check).
- **Acceptance:** specs + reports merged with `file:line`/source evidence; `--fastest` green; fresh boot with `worldAssetPackEnable=0`/`raceEnable=0` behaves byte-identically to today; new keys round-trip and `legacyFaithful=1` forces them 0; no binary assets added to repo; ASI bytes/mtime recorded.

### P1 — Remaster tier: asset amendments, beta restoration v1, SA world expansion A
- **World/asset lanes:** asset-override pack loader in the ASI (`src/world/world_assets.cpp`, `skygfx_assets/<pak>/` texture-by-name first, manifest only, no embedded assets) (W04); original override pack v1 — road markings, road signs, race props, start-grid decal (W05); beta restoration v1 — research-backed cut textures/icons/props re-authored as original or user-local, plus local presence audit against the user's retail archives (W06); SA district extensions / roads / freeway loops authored as IDE/IPL data + route anchors (W07); **clean-room read-only archive lister spike** (`tools/asset/list_xarchive.py`) → MCLA district/sector/road/tune inventory, then one-prop/landmark conversion feasibility (rung-2 gate), user-run only (W08); P1 wave check with provenance/no-redistribution/absent-pack boot audit (W09).
- **Parallel race data-only lane (M0, on SA's map):** authored route packs + class roster can be authored now (R28 moved earlier) so races are ready when the world is.
- **Acceptance:** override pack loads by name over SA assets and is fully removable (game runs with pack folder deleted); no collision/streaming/save regression with pack on/off; beta items each carry a provenance row (public source, BYO vs original, licence status) and a feasibility row (restorable-as-is / needs-conversion / not-present); lister spike delivers the four first outputs (tune list, `game/Race/...` localisation inventory, sector names/AABBs, road material names) with no extracted game bytes in the repo; M3 go/no-go recorded; zero binary Rockstar/MCLA/beta data committed; `--fastest` green; ASI stat recorded.

### P2 — World expansion B (blended districts) + race core on the expanded world
- **World lanes:** blended zone loading prototype (`src/world/world_zones.cpp`, `world_stream.cpp` + build lock hand-off) only if W08 said go — one converted district loaded on demand as race-only zone, unloaded at finish; VA measurement (W10); world/race integration wave check (W11).
- **Race lanes (parallel, M0/M3 data):** race state machine + core loop + hook install entry (R04); checkpoint volumes/laps/splits (R06); entry markers + radar blips with own-draw fallback (R07); route spline + arrows/race line (R08); HUD layer timer/position/lap/speed/units (R09); circuit/time-trial/point-to-point dispatch (R10); P2 wave check (R11, folded with W11).
- **Acceptance:** race core runs first sprint/circuit/time-trial/point-to-point on base-SA authored routes with `raceUnlockMode=1` (dev) and `[Race] start`/`[Race] finish` receipts; if zone prototype lands: zone loads/unloads with zero crash and VA delta logged; HUD legible at 640×448 and 1920×1080; state-restore audit clean; `section check` unchanged (menu is P4).

### P3 — Race competition + the side story on the expanded world (unlock after Los Santos, side story to endgame)
- **Lanes:** opponent spawn/cleanup spike + ownership (R12); spline path-follow AI (R13); rubberband (R14); ranking/results/cleanup (R15); P3a wave check (R16); progress file (R17); series/club ladder + championship near-endgame condition (R18); rewards/owned cars/pink slip/garage (R19); **Los Santos unlock gate** (`race_gate`: candidate A mission-flag/script-global read → B mission-pass hook, byte-verified, fail-closed, `raceUnlockMode` 0/1/2) (R20); side-storyline wiring across tiers + main-story non-interference (R21); P3b wave check incl. gate fail-closed + progress-corruption + story non-interference audit (R22).
- **Acceptance:** with `raceUnlockMode=0` a fresh save shows no racing until the LS stretch is complete; then the LS starter marker appears, the side storyline chains across tiers (base-SA and, if installed, expanded districts) to the final championship available near endgame; `raceUnlockMode=1` arms everything for dev; 7 opponents race without orphan vehicles; progress survives restart; main story mission order unaffected; zero `[Race] fault` in the phase soak.

### P4 — Menu, UI, settings + remaster UI/HUD polish
- **Lanes:** `Race & World` section (index 29, General category) + 12 rows + defaults/onEdit + fresh/ADD_IF_MISSING/save via R03 keys (R23); native render/menu glue + page map + receipts + ImGui SYSTEM tab member (R24); P4 wave check: counts reconciliation (374 rows / 333 keys, 30 sections), 12-slot budget, no-branding audit, settings docs (R25); HUD/UI polish tracker folding in-flight V-wave/U-wave + remaster rendering state and aligning race HUD/World settings visuals to the remaster look (W12, docs + review; any code goes through existing file owners).
- **Acceptance:** native + ImGui show the section; toggles change behaviour live; `section check` receipts show 30 sections; zero mod/third-party branding in drawn strings; 12-slot budget intact; counts in docs match; V-wave/U-wave frozen contracts untouched.

### P5 — Tooling and content expansion: MCLA data import, asset converters, route/zone packs
- **Lanes:** race importer `tools/race/import_xarchive.py` (clean-room, stdlib, user's own copy → our format, output only under `race/imported/`) (R26); coordinate remap tool (R27); expanded original route packs (airport, off-road, stadium, freeway, championship) (R28); asset tooling `tools/asset/convert_mesh.py`/`convert_texture.py`/`ipl_ide_gen.py` + asset-policy/legal audit report (W13, report-first, user-run only); beta/expansion pack v2 + provenance update (W07/W06 continuation; data only).
- **Acceptance:** tools run on synthetic fixtures and (user-side) on a real owned copy; outputs validate through `race_data`/`world_assets`; no asset bytes emitted into the repo; legal/asset-policy report lists what ships vs what the user must own; remapped routes driveable; zone packs load/unload with VA guard.

### P6 — QA, docs, polish, stretch reports
- **Lanes:** QA soak matrix — long race, abort, death, save/load, alt-tab, 3 restart loops, pack on/off, zone load/unload, unified build green (R29); docs closeout — count reconciliation, MASTER-TODO/next-lanes fold, open-decision ledger, addenda record (R30); stretch report — rung M4 blended world + "all games next to each other" interoperability horizon via the DX9 connector scaffold (W14, report only, no code).
- **Acceptance:** zero new crash dumps, zero `[Race] fault` lines in soak, ASI stat recorded, all counts/receipts docs updated, open decisions closed or carried with owners, stretch report delivered.

## 10. Agent wave manifest (world/remaster W01–W14 + race R01–R30; ordered world-first)

Validation for **every** code lane: `python tools/fast_build.py --fastest` (retry transient locks, never delete ASI/INI), `tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` before/after deploy, `[World*]` / `[Race*]` receipt grep in `skygfx_dbg.log` where a run is asked, `git diff --stat` + file list + ASI bytes/mtime in the report. Every agent writes its report to `docs/reports/world-<Id>-<slug>.md` or `docs/reports/race-<Id>-<slug>.md`. Write locks are exclusive (§11). Dispatch order follows the Phase column (P0 first), batches of ~6–8 lanes per wave.

**World expansion + remaster lanes (lead)**

| ID | Phase | Scope | Files (write-lock) | Deps | Validation / receipts |
|---|---|---|---|---|---|
| W01 | P0 | Asset policy + override-pack format spec (`pack.ini`, override-by-name TXD/DFF/IDE/IPL rules, what ships vs BYO), repo layout; legal-note section | `docs/reports/world-W01-asset-spec.md`, `asset_packs/base/README.md` | — | doc + policy checklist; zero binary assets |
| W02 | P0 | Beta-SA cut-content research report (publicly documented cut vehicles/textures/icons/map areas via TCRF/GTA Wiki/Grand Theft Wiki; provenance sheet template; original-vs-BYO classification; local audit plan against the user's 1.0 US copy) [R §8(2), §9.3] | `docs/reports/world-W02-beta-research.md`, `tools/asset/beta_provenance.md` | — | per-item source + [INF]/[OPEN] labels; no item claimed verified before audit |
| W03 | P0 | World-expansion feasibility spike: district anchors vs SA LS, VA/streaming/collision/format go-no-go for rung M3; anchor table; one-prop/landmark spike plan [R §8(3)] | `docs/reports/world-W03-world-spike.md` | — | spike report with measurements plan; no code |
| R01 | P0 | Race text-format spec + parser + validator (`race_data`), sample authored pack; data schema informed by [R §7] candidate format | `src/race/race_data.cpp`, `race_data.h`, `race_internal.h`, `race_packs/base/*` | — | `--fastest`; `[Race] data load` |
| R02 | P0 | Build integration (single vcxproj lane): include dirs `..\src\race`, `..\src\world`; ClCompile/ClInclude for P0–P2 TUs + filters | `build/skygfx.vcxproj`, `build/skygfx.vcxproj.filters` (lock) | W01, R01 (skeleton files may be stubs) | `--fastest`; ASI stat |
| R03 | P0 | Config keys: 12 race + 4 world appended to `Config`; parse/clamp/fresh/ADD_IF_MISSING/save; `legacyFaithful` forces all off | `src/skygfx.h`, `src/core/main_config.cpp` (lock) | — | `--fastest`; boot log keys present |
| R05 | P0 | P0 wave check: format round-trip, bounds, config key round-trip/clamp, load-failure soft-skip, legal/non-redistribution checklist | report only | R01–R03, W01–W03 | static audit + boot log; no code edits |
| W04 | P1 | Asset override pack loader (`src/world/world_assets.*`): manifest reader for `skygfx_assets/<pak>/` (texture-by-name first), presence/absence checks, override list; spike note own-folder vs documented modloader workflow [R §8(2)]; no embedded assets | `src/world/world_assets.cpp`, `world_assets.h` | W01, R02, R03 | `--fastest`; `[World] pack load` receipt; absent-pack boot |
| W05 | P1 | Original override pack v1: road markings, road signs, race props, start-grid decal (original or generated-from-original only; texture-level first, companion rung 1) | `asset_packs/base/*` (data/TXD as policy allows) | W01, W04 | pack loads; driveable review; provenance rows |
| W06 | P1 | Beta restoration v1: cut textures/icons/props re-authored original or user-local BYO; local presence audit against the user's retail archives; provenance sheet filled | `asset_packs/beta/*` (original/local), `tools/asset/beta_provenance.md` | W02, W04 | provenance complete; absent-pack boot; no binary redistribution; feasibility table restorable-as-is/needs-conversion/not-present [R §9.3] |
| W07 | P1 | SA district extensions / roads / freeway loops authored as IDE/IPL data rows + route anchors | `asset_packs/base/world/*` | W03, W05 | data loads; collision/stream regression check |
| W08 | P1 | **Clean-room read-only archive lister spike** (`tools/asset/list_xarchive.py`, user's own copy, local only): RPF3 TOC walk + LZX inflate from public format facts; outputs tune list, `game/Race/...` localisation inventory, city sector names/AABBs, road material names; then one-prop/landmark conversion feasibility (rung-2 gate) [R §9.3] | `tools/asset/list_xarchive.py`, `docs/reports/world-W08-archive-lister.md` | W03 | `py_compile`; synthetic fixture; go/no-go recorded; no extracted game bytes in repo; no LARecomp/CodeX code copied |
| W09 | P1 | P1 wave check: override-pack provenance, no-redistribution, absent-pack boot, collision/stream/save regression audit | report only | W04–W08 | static + boot log; no code edits |
| R28 | P1 | Original authored route packs (airport, off-road, stadium, freeway, 4-city championship) — data-only lane (M0, on SA's map) | `race_packs/base/*` (data only) | R01 | loads through `race_data`; driveable review |
| W10 | P2 | Blended zone loading prototype (only if W08 = go; cherry-picked pieces only per [R §8(3)]): `world_zones`/`world_stream`/`world_hooks`; converted prop/landmark (or district if proven) loaded as race-only zone, unloaded at finish; VA measurement | `src/world/world_zones.*`, `world_stream.*`, `world_hooks.*`, `src/core/main_hooks.cpp` (lock) | W08, R02, R03 | `--fastest`; `[World] zone load/unload`; VA delta logged |
| W11 | P2 | World/race integration wave check: zone fail-closed when data absent, VA guard, no-heap, state restore | report only | W10, R10 | static + manual |
| R04 | P2 | Race state machine + core loop + hook install entry; first race runnable (dev) | `src/race/race_state.*`, `race_core.*`, `race_hooks.*`, `src/core/main_hooks.cpp` (lock, serial after W10) | R01–R03 | `--fastest`; `[Race] start`/`[Race] finish` |
| R06 | P2 | Checkpoint volumes, ordering, laps, splits | `src/race/race_checkpoints.*` | R04 | `--fastest`; `[Race] checkpoint` |
| R07 | P2 | Entry markers + radar blips (SA pickup/`CRadar` byte-verify; own-draw fallback) | `src/race/race_markers.*`, `race_render.*` | R04 | `--fastest`; manual radar/marker |
| R08 | P2 | Route spline + arrows/race line | `src/race/race_route.*` | R07 | `--fastest`; visual + no-flood |
| R09 | P2 | HUD layer (timer/position/lap/speed/units) | `src/race/race_hud.*` | R06 | `--fastest`; 640×448 + 1080p check |
| R10 | P2 | Modes: circuit laps, time trial, point-to-point dispatch | `src/race/race_modes.*` | R06, R07 | `--fastest`; 4 modes run |
| R11 | P2 | Wave check: state restore, no-heap, receipt volume, hardening audit; class roster report | report only | R08–R10 | static + boot log |
| R12 | P3 | Vehicle spawn/cleanup spike + opponent ownership | `src/race/race_opponents.*` | R11 | `--fastest`; orphan check; `[Race] opponent spawn` |
| R13 | P3 | Spline path-follow AI + target speeds | `src/race/race_ai.*` | R12 | `--fastest`; 7-car race runs |
| R14 | P3 | Rubberband (AI target speed only, clamped) | `src/race/race_rubberband.*` | R13 | `--fastest`; change-only receipt |
| R15 | P3 | Race ranking/positions/results; abort/death/save-load cleanup | `src/race/race_core.cpp` (serial with R04) | R13 | `--fastest`; `[Race] finish place=` |
| R16 | P3 | Wave check: leak/refcount/orphan vehicle + crash-surface audit | report only | R15 | static audit + manual soak |
| R17 | P3 | Progress file (atomic, versioned, checksummed) + ownership state | `src/race/race_progress.*` | R15 | `--fastest`; restart persistence |
| R18 | P3 | Series/tournament/club ladder, points, championship near-endgame condition (data-driven; expanded districts as extra territories) | `src/race/race_series.*`, `race_packs/base/series.ini` | R17 | `--fastest`; ladder run |
| R19 | P3 | Rewards: cash/car/pink-slip/garage (progress-first, verified SA hooks optional) | `src/race/race_rewards.*` | R17 | `--fastest`; reward receipt |
| R20 | P3 | **Los Santos unlock gate**: detection spike A (mission-flag/script-global read) → B (mission-pass hook); byte-verify, fail-closed; `raceUnlockMode` | `src/race/race_gate.*`, `src/core/main_hooks.cpp` (lock) | R17 | `--fastest`; `[Race] unlock gate=` / `[Race] gate skipped` |
| R21 | P3 | Side-storyline wiring: LS starter entry, tier chaining, final championship availability; main-story non-interference check | `src/race/race_gate.cpp`/`race_series.cpp` (serial with R18/R20) | R18, R20 | `--fastest`; manual side-story walk |
| R22 | P3 | Wave check: gate fail-closed audit, progress corruption test, story non-interference audit | report only | R21 | static + manual |
| R23 | P4 | Menu: `Race & World` section (index 29) + 12 rows + policies + onEdit + defaults (keys already in R03) | `src/core/menu_settings.cpp`, `src/core/menu_sections.cpp`, `src/core/menu_core.*` (lock, serial) | R03, R22 | `--fastest`; `[NativeMenu]` section check 30 |
| R24 | P4 | Native render/menu glue: section reachable, page map, receipts; ImGui SYSTEM tab member | `src/core/menu_native.cpp` (lock), `src/core/menu_sections.cpp` (serial after R23) | R23 | `--fastest`; native + ImGui walk |
| R25 | P4 | Wave check: counts reconciliation (374 rows/333 keys), 12-slot budget, no-branding audit, settings docs | report + `docs/reports/native-menu-*.md` count updates | R24 | doc/static audit |
| W12 | P4 | HUD/UI polish tracker: fold in-flight V-wave/U-wave + remaster rendering state; align race HUD/World settings visuals to remaster look (review; code only via file owners) | `docs/reports/world-W12-ui-polish.md` | R24, V-wave/U-wave state | doc review; no direct code |
| R26 | P5 | Race import tool: `tools/race/import_xarchive.py` (clean-room, stdlib, user-owned RPF → our format from what the lister proved exists; synthetic fixture tests; tune text + localisation first, event extraction not promised) | `tools/race/*` (new) | R01, W08 | `py_compile`; fixture test; no data in repo |
| R27 | P5 | Coordinate remap tool (MCLA route → SA anchor/scale/rotation) + validation report | `tools/race/remap_routes.py`, `race_packs/base/remap_table.ini` | R26 | fixture + review list |
| W13 | P5 | Asset tooling: `convert_texture.py` first, `convert_mesh.py`/`ipl_ide_gen.py` only if the one-prop spike (W08) proves feasible (report-first, user-run only) + asset-policy/legal audit report | `tools/asset/*`, `docs/reports/world-W13-asset-legal.md` | W08, W09 | fixture; policy report; no asset bytes in repo |
| R29 | P6 | QA soak matrix, acceptance checklist run, receipt grep, rollback verification | report only | R25, R27, R28, W11, W13 | soak checklist; zero `[Race]`/`[World]` fault |
| R30 | P6 | Docs closeout: count reconciliation, MASTER-TODO/next-lanes fold, open-decision ledger, addenda record | `docs/MASTER-TODO.md`, `docs/plans/next-lanes.md`, this plan, reports | R29 | doc cross-ref |
| W14 | P6 | Stretch report: rung M4 blended world (report-only in-process) + "all games next to each other" as a **separate-process launcher/host-shell horizon** sharing only own-authored progress/race data; DX9 connector scaffold as the shared-architecture thread; no code [R §8(4), §9.3] | `docs/reports/world-W14-horizon.md` | R29 | report only |

Parallelism: P0 lanes W01/W02/W03/R01/R03 run in parallel (docs/TUs disjoint; R02 after W01+R01); P1 W04 first (loader), then W05/W06/W07/W08 in parallel (disjoint folders/tools) + R28 data lane; P2 W10→R04→R06–R09 parallel (disjoint TUs; `main_hooks.cpp` serial W10 then R04), R10 after R06/R07; P3 R12–R14 serial, R17–R19 parallel after R15, R20 needs `main_hooks.cpp` lock, R23→R24→R25 strictly serial (menu locks; W12 after R24); P5 R26→R27 serial, W13 parallel; R29–R30 last, W14 after R29.

## 11. Single-writer locks (serial across the wave and across other waves)

| File(s) | Lock holder(s) |
|---|---|
| `src/core/menu_native.cpp` | R24 only (serial; none of R01–R23 touches it) |
| `src/core/menu_native_bridge.cpp`, `src/core/menu_internal.h` | frozen; no race agent writes them unless a P4 change is approved |
| `src/core/menu_core.*`, `src/core/menu_settings.cpp`, `src/core/menu_sections.cpp` | R23 then R24 (menu_sections.cpp serial); R25 report only |
| `src/core/main_config.cpp`, `src/skygfx.h` | R03 only (all 12 race + 4 world keys in one lane) |
| `build/skygfx.vcxproj` (+ `.filters`) | R02 only; later TU additions (`src/world/*`, `src/race/*`) go through the same lock holder by hand-off |
| `src/core/main_hooks.cpp` | W10 then R04 then R20 (serial; one install call each) |
| `src/race/race_core.cpp` | R04 then R15 (serial) |
| `src/race/race_series.cpp`, `race_gate.cpp` | R18/R20 then R21 (serial) |
| `src/race/race_data.h` / `race_internal.h` | R01 only; changes after freeze require a reported hand-off |
| `race_packs/base/series.ini` | R18 only |
| `src/world/world_assets.*`, `world_zones.*`, `world_stream.*`, `world_hooks.*` | W04 / W10 (one owner each; no race agent edits them) |
| `asset_packs/base/*` | W05 (W07 data under `asset_packs/base/world/` is W07-only) |
| `asset_packs/beta/*`, `tools/asset/beta_provenance.md` | W06 only (provenance file also read-only for W02/W13) |
| `tools/asset/list_xarchive.py`, `convert_*.py`, `ipl_ide_gen.py` | W08 (lister) / W13 (converters) — report-first, user-run only; no LARecomp or CodeX code copied |
| `skygfx_assets/<pak>/` (user-local override folder), `asset_packs/` repo originals | W04/W05 owner; user-local folders never committed |
| `race_packs/base/*` (authored data) | R01 (format sample), R28 (route packs), R18 (`series.ini`), R27 (`remap_table.ini`) — disjoint files; no two writers on one file |

Cross-wave note: the UI-look / V-wave lanes already own `menu_native.cpp` serial time; R23–R25 slot in as one block after their wave, and the existing frozen contracts (`docs/plans/gta6-look-menu-rearrangement-plan.md:313-321`) remain in force. `Race & World` rows are appended, never inserted between existing rows of an existing section. World/asset lanes never edit `menu_*`, `main_config.cpp` or `skygfx.h` (R03 owns keys; R23/R24 own rows).

## 12. Acceptance criteria (program level — world-expansion + remaster first)

1. **Remaster tier / asset amendments (P1):** original override pack (markings, signs, race props, start grid) loads by name over SA's own assets; game runs identically with the pack absent; no collision/streaming/save regression with pack present; provenance sheet lists every override; zero Rockstar/MCLA/beta binary assets committed.
2. **Beta restoration (P1+):** every restored beta-cut item has a provenance row (public source/documentation, original re-author vs BYO-local, licence status); restored content is removable and fails soft when absent.
3. **World expansion (P1–P2):** SA district extensions / roads / freeway loops authored as IDE/IPL data load and drive cleanly; MCLA-LA district conversion spike yields a recorded go/no-go with VA/streaming/collision measurements; if go, one district loads/unloads on demand as a race-only zone with zero crash and logged VA delta; base SA map and main missions unchanged.
4. **Unlock:** on a save where the Los Santos stretch is complete, racing markers appear; before completion, none do (`raceUnlockMode=0`); dev override `raceUnlockMode=1` shows everything; hook mismatch → gate stays locked, one-shot `[Race] gate skipped reason=prologue_mismatch`, base game unaffected.
5. **Side storyline:** the racing story chains across tiers (base-SA and, if installed, expanded districts) to the final championship available near endgame; no forced order with main missions; finishing it never alters the main ending.
6. **Modes:** checkpoint sprint, circuit (laps), time trial, freeway/point-to-point, tournament, pink-slip/ownership, club series all run from authored routes on SA's map (and expanded districts when present).
7. **Classes:** D/C/B/A/S filter SA vehicles via `classes.ini`; no handling file is modified.
8. **Markers/checkpoints/race line/HUD:** all visible, legible, no render-state leak; HUD restores CFont and D3D state; radar/menu map untouched when a race is not active.
9. **Opponents/rubberband:** opponents spawn/cleanup cleanly; rubberband bounded; no orphan vehicles or refcount leaks after abort/death/save-load/quit.
10. **Rewards:** every reward shown has an effect (progress file or verified SA hook); no fake rewards.
11. **Menu:** `Race & World` section reachable in native General and ImGui SYSTEM; 12 rows; 30 sections / 374 rows / 333 keys documented; 12-slot budget intact; zero mod or third-party branding in drawn strings.
12. **Import/tooling (optional):** race import and asset tools run only on user-owned data, outputs only under `race/imported/` / `race_zones/` / game-dir packs, emit no asset bytes into the repo, never bundled in ASI; repo carries zero Rockstar/MCLA/beta binary data.
13. **Safety:** `--fastest` green; `tasklist` shows no stray `gta_sa.exe`; zero new crash dumps, zero `[Race]`/`[World]` fault lines in soak; ASI stat recorded each phase exit; rollback via `raceEnable=0` / `worldAssetPackEnable=0` / `worldZoneEnable=0` + config-only; `legacyFaithful=1` forces all new keys 0.
14. **Docs:** counts, receipts and open decisions reconciled in P6; every lane report has `file:line` evidence and an explicit UNVERIFIED/VERIFIED-runtime status; addenda 1–3 tracked in §15.

## 13. Risk register

| Risk | Likelihood | Mitigation |
|---|---|---|
| Asset-pipeline scope: binary DFF/TXD authoring is hard and tool-heavy (no RW SDK source; baked RW 3.6) | High | P0 policy + format spike (W01/W03) before any authoring; original overrides restricted to formats the tooling can actually produce (TXD overrides + IDE/IPL text + own-draw props first); DFF authoring only if W13 proves it; report-first |
| MCLA-LA district graft (rung M3/M4): RAGE → RW conversion, collisions, streaming, VA | Very high | W03 spike go/no-go; one district only in P2 (W10); on-demand load/unload + VA guard; fails closed when data absent; M4 report-only (W14) |
| Beta restoration provenance/legal (beta discs, fan archives) | Medium–High | W02 research + provenance sheet per item; original re-author vs user-local BYO only; no binary redistribution; no sourcing/mirroring/linking by the project |
| Asset override breaks world, collisions or streaming | Medium–High | Override-by-name, removable pack, absent-pack boot test; W09 audit; `worldAssetPackEnable=0` rollback; `legacyFaithful` forces 0 |
| Legal/asset redistribution boundary (BYO vs shipped) | Medium | Pillar 7 + §7.4 policy; W01 spec + W13 legal/asset-policy report; asset bytes grep in CI/report; user-run tools only |
| Remaster lane contention (V-wave/U-wave own menu_native.cpp; remaster rendering owns subsystems) | Medium | World/remaster lanes never write menu files; R23–R25 serial after V/U wave; W12 tracker reads only; vcxproj/config locks in one lane each |
| SA vehicle spawn/despawn lifecycle (orphans, refcounts, CTD on save/load) | High | P3 spike first (R12); own ownership table; cleanup on abort/death/save-load/quit; cap 7–15 opponents; soak in R16/R29 |
| Unlock detection (LS completion) hook address unverifiable / Hoodlum-repacked exe (ui-look plan `:381-405`) | High | Runtime `VerifySiteBytes` gate, fail-closed; two candidates A/B; `raceUnlockMode` test override; ship gate only after verification; fallback = mode 1 manual until verified |
| SA race/checkpoint/pickup/radar hook addresses unverified | Medium–High | P2 spike byte-verify (R07); own-draw fallback for markers/checkpoints/arrows/HUD; HUD-only guard so menu map/pause map unaffected |
| Menu count/registry drift (362/317 → 374/333, sections 29 → 30) | Medium | Single-writer R23–R25; explicit count reconciliation; receipts updated; no new category/tab |
| Hook/script conflict with SilentPatch/Renewed/modloader | Medium | Hook-chain comments and install order like existing (`main_hooks.cpp:156-186`); fail-closed; no raw `memcpy` patch without verify |
| GPL contamination from LARecomp | Medium | Clean-room rule: no code/data copied; importer written from public format docs only; D1 open, logged |
| 2 GB VA / memory growth from race data, zones or spawned vehicles | High (with zones) | Fixed static tables; parse-once; no per-frame heap; vehicle cap; zones load on demand and unload at finish; VA measured at W10/W11; leak audit per lane |
| Map/marker changes destabilise SA map/radar | Medium | Markers/routes/zones additive only; base SA map never replaced; radar hooks isolated and guarded; every addition has an off switch |
| Importer/converter reads/emits copyrighted assets or breaks on RPF variants | Medium | Race importer emits race definition text only; asset converters are report-first/user-run, output only under the user's game dir; manifest with hashes; fixture tests; no asset bytes in repo |
| "Definitive edition" scope creep into full engine/asset port | High | §7.3/§7.5 ladder with explicit rungs and go/no-go; `legacyFaithful` + config off switches; dispatch order world-first but report-gated |
| Story-gate semantics wrong (player finishes LS early/late, cheats, modded saves) | Medium | Data-driven condition; mode 0/1/2 override; never lock main content; receipts show gate state; [OPEN] behaviour review in R22 |
| HUD/UI clutter or mod-smell in copy | Low–Medium | Neutral copy list (§2 pillar 4); no-branding audit R25; CFont/state restore check; W12 polish tracker |

## 14. Open decisions (recommendations)

| # | Decision | Recommendation | Status |
|---:|---|---|---|
| D1 | Reuse LARecomp code (forces whole project GPL-3.0 + additional terms) vs clean-room | **Clean-room, no code copied.** Design-only reference; importer from public format docs. Only revisit if the operator explicitly accepts GPL-3.0 for the whole project. | OPEN (operator) |
| D2 | `raceEnable` default on vs off at first ship | **Off (0) until P6 soak passes, then ON (1) for fresh INIs** with the story gate controlling visibility; `legacyFaithful` always forces 0. | OPEN (revisit at P6) |
| D3 | SA script missions (`main.scm`) vs standalone `src/race/` module | **Standalone module** (no `main.scm` edits, no CLEO/Sanny dependency); data-driven events; SA script only read (mission flag) for the gate. | recommend lock |
| D4 | HUD render path | **CFont + rects in own `race_hud.cpp`** inside the HUD pass, state save/restore; native SA `CCheckpoint`/radar only if byte-verify passes, own-draw fallback. | recommend lock (byte-verify P1) |
| D5 | MCLA map import ambition (ladder rungs a–d) | **World-expansion-first order: (a)+(b) race data/routes, (e) asset amendments, (d) MCLA-LA districts + beta restoration as the committed stretch ladder; full blend (M4) report-only.** | recommend lock (revisit after W08) |
| D6 | Asset/branding policy | **No Rockstar assets redistributed; imported user-owned/newer-title/beta data stays local (BYO); original overrides/shipped packs only; drawn UI never names a mod or another product** ("Street Racing", "Club", "Championship"). | recommend lock |
| D7 | Progress storage location/binding | **`race/progress.dat` beside config, per-config-slot keying TBD**; global progress initially. Per-save-slot binding needs `IniPathForSlot`-style slot context — [OPEN]. | P3 |
| D8 | LS-gate detection hook choice | **Candidate A (mission-flag/script-global read) primary, B (mission-pass hook) fallback; exact address [OPEN]** — byte-verified in R20; fail-closed. | OPEN (R20) |
| D9 | Opponent collision model | **Rail-follow deterrence first (no hard collisions), real-traffic interaction only if P2b proves stable**; rubberband on AI speed only. | OPEN (P2) |
| D10 | Final championship availability condition ("near endgame") | **Data condition: tier 4 complete AND endgame flag** (exact flag/hook [OPEN]); never required to finish the racing story before the main ending. | OPEN (R18/R21) |
| D11 | MCLA-LA district grafting go/no-go (rung M3) | **Go only if W03/W08 spike proves VA, streaming, collision and format conversion for one district**; otherwise stay at rungs (a)+(b)+(e) (data + asset overrides) and keep districts report-only. | OPEN (W08 gate) |
| D12 | Beta-SA restoration scope and sourcing | **Publicly documented cut items only (TCRF/GTA Wiki/Grand Theft Wiki catalogs [R §8(2)]); original re-author where data-only; user-local BYO for binary beta assets; provenance sheet per item + local presence audit against the user's 1.0 US copy; no beta binaries sourced/mirrored/redistributed; mission restoration is a separate modding project, not promised.** | OPEN (W02) |
| D13 | Asset override loading mechanism on SA v1.0 US | **Start with texture-by-name via an own `skygfx_assets/<pak>/` folder read at init (no third-party modloader code), or document the user-side standard modloader workflow; no generic DFF/TXD/IMG loader exists in-tree today [R §8(2)]; test both in P1 spike (W04).** | OPEN (P1) |
| D14 | Asset conversion tooling feasibility (RAGE mesh/texture → RW DFF/TXD) | **Report-first in P5 (W13); ship no converter code without a proven one-district conversion; texture-only (TXD) + IDE/IPL path is the fallback.** | OPEN (W13) |
| D15 | "All games play next to each other" horizon implementation | **Separate-process horizon only (companion §8(4)): a thin launcher/host shell runs each game's own executable as its own side-by-side mode (SA with skygfx_plus; MCLA via the user's own install or LARecomp only if its GPL terms are accepted for that separate component), sharing only own-authored save/progress/race data; no engine merge inside the ASI. Keep as architecture horizon; W14 report maps the path.** | recommend lock (horizon) |

## 15. P0 lock addendum

- 2026-12-25: Plan created. Folded addendum 1: MCLA racing expands San Andreas as a **side storyline that unlocks after the Los Santos stretch of the main story** and runs in parallel to the end (final championship near endgame, no forced order with main missions).
- 2026-12-25: Folded addendum 2: **asset strategy** (BYO user-owned newer-title copies; amend SA's own DFF/TXD/IPL/IDE assets with original or user-local overrides; restore documented beta-cut SA content) and **blended map concept** (§7.5 ladder M0–M4: data-only on SA map → original asset overrides → beta restoration → MCLA-LA district conversion spike → blended world).
- 2026-12-25: Folded addendum 3 — **roadmap reordered world-expansion + remaster first**: north star = all games play next to each other (horizon); current main goal = remaster tier + blended world expansion (P0–P3 lead); race/MCLA side story bolted onto the expanded world (race core from P2 once a district is ready; story gate P3). Existing workstreams feeding it recorded in §1.1 (V-wave, U-wave, remaster rendering, DX9 connector scaffold, legacyFaithful/parity). Locked: §2 pillars, §6 gate design (candidates A/B, `raceUnlockMode` 0/1/2), §7.3–§7.5 ladder (world-first; M4 report-only), §8.1 race + world TU lists, §8.3 menu placement (`Race & World` section index 29, General category, 12 rows → **374 rows / 333 keys**, sections 29 → 30, 16 new keys), §9 phases P0–P6, §10 manifest W01–W14 + R01–R30, §11 locks. Open: D1–D15 (D3–D6, D15 recommended).
- 2026-12-25: **Companion landed** — `docs/reports/larecomp-scaffold-analysis.md` reconciled into §4 (corrections: `game_marker` = launcher mutex, `hud_units` = speedometer unit patch in `gameplay/`, `mcla_rage_types.h` = ambient/DoF/city/texture structs only, `map_warp` = debug warp, `race_line` = AI driving-line optimiser, no race definitions in repo, CodeX has no licence → format facts only, GPL §7 terms spelled out), §5.3–§5.5 (gate-line/circle+height-band checkpoints with 4-state slots + swept-segment tests; two-sided catch-up + hold-back rubberband with career level; AI control-point ring + curvature/braking speed profile; minimal HUD timer/position/lap/speed/countdown), §7.1–§7.3/§7.5 (RPF3/RSC5 facts, archive paths, UNVERIFIED race-data location, clean-room lister spike first → tune/localisation/sector/road inventory → texture overrides → one-prop landmark spike; full district import report-only; all-games-side-by-side = separate-process launcher horizon), §10 (W08 lister spike replaces `rpf_probe`; W13 tooling text-first; W13/W14 wording; R05 restored), §11/§14 (D12/D13/D15 updated). Addenda 1–3 all present: unlock-after-Los-Santos side story to endgame (§6), asset strategy + blended map (§7.4–§7.5), world-expansion-first ordering (§9–§10, §12).

---

*Lane: doc-writer. Deliverable: `docs/plans/mcla-sa-definitive-edition-plan.md` only. No source, INI, build or runtime edit; all registry counts except the dispatch-verified 362/317 are baseline citations; runtime acceptance remains UNVERIFIED until the P0/P1 runs.*

Fix type: docs | Duration: 2026-12-25T18:36:41Z-2026-12-25T18:40:52Z | Files: docs/plans/mcla-sa-definitive-edition-plan.md
