# rusty-mcla scaffold analysis (read-only, clean-room)

Lane: **RUSTY-MCLA** (doc-writer). Objective: analyze `holdmysocks/rusty-mcla` as a scaffold/reference for the MCLA-SA definitive-edition plan, with evidence-backed mapping to our W/R lanes. Budget: read-only inspection (shallow clone + targeted file reads), single new report file, no repo code edits.
Snapshot: 2026-12-25 UTC. Reference inspected from read-only clone `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\rusty-mcla` @ `0ae6a71` (2026-12-25), never copied into this repo. No MCLA disc/archive data inspected.

## 0. Scope / boundary (binding)

- Source repo: `https://github.com/holdmysocks/rusty-mcla` (Rust PC port of Midnight Club: Los Angeles Complete Edition, wgpu). Evidence base: `README.md:1-73`, `LICENSE:1-5` (GPL-3.0-only), `mcla-rs/Cargo.toml:1-10` (`license = "GPL-3.0-only"`), `launcher/Cargo.toml:7-9`.
- **GPL-3.0-only.** Clean-room rule for skygfx_plus: this report cites file paths/behavior; **no code, no tables, no assets, no tool scripts copied** from rusty-mcla into skygfx_plus. Any future code reuse would force whole-project GPL-3.0-only licensing/rebrand consequences (same class of decision as LARecomp D1; see plan `docs/plans/mcla-sa-definitive-edition-plan.md:516-517`, D1).
- BYO disc/data: project states "reads the original game's own data from **your copy of the disc**... Nothing of the original game is included" (`README.md:9-18`, `BUILDING.md:65-77`, `LICENSE` notice in `README.md:66-73`). No game keys/assets distributed except noted public console constants in README (`README.md:71`).
- Not inspected: real MCLA ISO/RPF/XEX/save data, runtime behavior, generated shader outputs. Claims below are source/doc-structure observations [V-repo] unless marked [INF].

## 1. Repo layout + crate responsibilities + data flow

### 1.1 Top-level layout (evidence)

| Path | Role (from source) | Evidence |
|---|---|---|
| `README.md`, `BUILDING.md`, `LICENSE`, `THIRD-PARTY-NOTICES.md` | Public status, build/run, GPL-3.0-only, third-party notices | `README.md:1-73`, `BUILDING.md:1-114` |
| `launcher/` | Tauri 2 portable launcher (own Cargo workspace, MSVC static CRT, single exe) | `launcher/Cargo.toml:1-55`, `launcher/README.md:1-40` |
| `mcla-rs/` | Main Rust workspace (game + tools + format/install/config crates; GNU target on Windows) | `mcla-rs/Cargo.toml:1-43`, `mcla-rs/README.md:1-37` |
| `mcla-rs/crates/*` | Core libraries/binaries (see 1.2) | `mcla-rs/Cargo.toml:3-4` |
| `mcla-rs/data/` | `tune_schema.txt`, `native_names.tsv`, `shader_param_names.json` | `mcla-rs/README.md:22-24` |
| `mcla-rs/tools/` | Python reference/comparer tools (`xsh.py`, `xs2wgsl.py`, `*_reference.py`, save tools, converters) | `mcla-rs/README.md:21` |
| `assets/` | Launcher UI image asset (`assets/launcher-home.png`) | tree listing |
| `.github/workflows/ci.yml`, `release.yml` | CI/release automation | tree listing |

Key doc/status note: the prompt's named `docs/PROJECT.md`, `docs/README.md`, `FORMATS_TOOLS.md`, `LAUNCHER.md`, `CONTROLS_OPTIONS.md` were **not present** at those paths in this clone (`find` result: only `README.md`, `launcher/README.md`, `mcla-rs/README.md`, `mcla-rs/tools/career_reference/README.md`, vendor README present). The actual doc anchors are `README.md`, `BUILDING.md`, `mcla-rs/README.md`, `launcher/README.md`, `mcla-rs/VEHICLE_TUNING.md` (`mcla-rs/README.md:2` references `../docs/*` but those files are absent in this snapshot).

### 1.2 Workspace crates (responsibilities)

`mcla-rs` workspace members: `formats, flash, tool, game, config, install, savedecode, shaders, mods` (`mcla-rs/Cargo.toml:3-4`).

| Crate | Package/bin | Responsibility | Evidence |
|---|---|---|---|
| `formats` (`mcla-formats`) | lib | Disc/archive/resource formats: XGD2 ISO, RPF3, RSC5/LZX, DDS/JPEG, scripts (`sco`), string tables, AVM1, RAGE resource parsers under `rage/` | `mcla-rs/README.md:10`, `crates/formats/src/lib.rs:1-35`, `src/rpf3.rs:1-67`, `src/sco.rs:1-47`, `src/rage/` listing |
| `flash` (`mcla-flash`) | lib | Flash movie player (display list, timeline, triangle batches, software rasterizer for headless checks) | `mcla-rs/README.md:11` |
| `tool` (`mcla-tool`) | CLI | Inspection/extraction CLI (`ls/rpf/extract/install/ffmpeg/shaders-wgsl/registry/...`, many format inspectors) | `mcla-rs/README.md:12-13`, `crates/tool/src/main.rs:1-95` |
| `install` (`mcla-install`) | lib | Install pipeline (no UI): ISO validation/hash, extract, ffmpeg lookup/download, audio/video convert, shader translation, manifest, verify/repair; progress/cancel events | `mcla-rs/README.md:13`, `crates/install/src/lib.rs:1-39`, `install.rs:1-117`, `manifest.rs:1-135` |
| `savedecode` (`mcla-savedecode`) | lib | Decode original saves (Xbox 360/Xenia `mc4.sav`, PS3 `RAGE.SAV` / decrypted container) into port save; container validation; Rust port of Python reference tools | `mcla-rs/README.md:14`, `crates/savedecode/src/lib.rs:1-76` |
| `shaders` (`mcla-shaders`) | lib | Xbox 360 shader microcode -> WGSL translator (sky/road/night road/ocean/cloud noise); pure std+regex; outputs generated on user machine | `mcla-rs/README.md:15` |
| `game` (`mcla`, `mcla.exe`) | bin | wgpu game runtime: renderer, physics, gameplay modules, hooks/settings/log/crash/screenshot | `mcla-rs/README.md:16`, `crates/game/Cargo.toml:1-33`, `crates/game/src/main.rs:1-120`, `hooks.rs:1-45` |
| `config` (`mcla-config`) | lib | `settings.toml` model, schema, data-folder resolution, atomic `set_key`, keybind model (32 actions, defaults/reserved/conflicts/save member) | `mcla-rs/README.md:17`, `crates/config/src/lib.rs:1-58`, `keybinds.rs:1-80` |
| `mods` (`mcla-mods`) | lib (workspace member) | Mod support crate (workspace member; also used by launcher) | `mcla-rs/Cargo.toml:4`, `launcher/Cargo.toml:31` |

Launcher-side crates/structure: `launcher/src/main.rs` + `controls.rs/display.rs/install.rs/logging.rs/mods.rs/platform.rs/settings.rs/support.rs/update.rs`; `launcher/support/` and `launcher/updater/` are separate workspace members (`launcher/Cargo.toml:11-12`, `launcher/README.md:141-160`).

### 1.3 Data flow (user disc -> install -> extracted cache -> game)

Observed pipeline (docs + install code):

1. **User supplies own disc image** (`.iso`, Xbox 360 MCLA Complete Edition USA/Europe). (`README.md:18-24`, `BUILDING.md:67-77`).
2. **Launcher/tool validates ISO** (fast checks + SHA-256, manifest identity/required files/title/archive count) via `mcla-install::validate`/manifest (`crates/install/src/lib.rs:24-39`, `manifest.rs:24-62`, `install.rs:126-138`).
3. **Extraction/build**: extracts `xarchive_cache.rpf` (RPF3), converts audio/video with ffmpeg (pinned/downloaded, SHA-256 checked), translates sky/road/sea shaders from disc to WGSL (`mcla-shaders`) into `<data>/cache/shaders_wgsl/` (generated on user's machine, not repo content), writes manifest, verifies. Stages are resumable/cancellable with progress events (`install.rs:1-11,82-117,140-171`, `lib.rs:9-18`, `README.md:52-59`, `BUILDING.md:69-76`).
4. **Local install layout / manifests**: portable folder has `data/`, `tools/`, `manifest.local.json`; installer also tracks build state (`layout.rs` referenced by `install.rs:6-7`, `launcher/README.md:18-27`). Data version migration selectively reruns changed stages (`install.rs:24-34,148-166`).
5. **Game runtime reads local data**: `--data <dir>` / `MCLA_DATA` / settings `paths.data_dir` / `<exe>/../data/cache` etc.; looks up `audio_pc`, `video_pc`, photo album beside data; loads translated WGSL from data cache at startup (`mcla-rs/README.md:71-99`, `hooks.rs:62-118`).
6. **Launcher runs game**: launcher is portable and starts `game\mcla.exe` with `--data` in install root; update system uses signed manifest/packages (`launcher/README.md:101-107`, `updater/` references in `launcher/README.md:86-96`).

## 2. Gameplay/system module inventory (`mcla-rs/crates/game`)

`crates/game/src` contains **209 files** total (including subdirs/tests/data cases) (`ls` count). Major areas below; file paths are repo-relative.

| Area | Modules (evidence) | Notes (port vs reimpl/original-tracking) |
|---|---|---|
| Entry/hooks/bootstrap | `main.rs`, `game.rs`, `hooks.rs`, `boot.rs`, `bootload.rs`, `cpuset.rs`, `heapcensus.rs`, `fixed_step.rs`, `flags.rs`, `log`/crash/screenshot behavior in hooks | Runtime wiring + launcher hooks; headless `--screenshot` mode and many env test hooks in `main.rs` (`hooks.rs:1-45`, `main.rs:294-5863` grep evidence). |
| Render/draw | `render/` (dir), `camera.rs`, `garagecam.rs`, `titlecam.rs`, `boomcam.rs`, `sky.rs`, `sunglow.rs`, `halo.rs`, `rain.rs`, `trail.rs`, `skidmarks.rs`, `sst_trail.rs`, `particles.rs`, `floormirror.rs`, `rearview.rs`, `carshadow.rs`, `mapmesh.rs`, `minimap_gpu.rs`, `toparrow_gpu.rs`, `hudmap_gpu.rs`, `uipass.rs`, `aamode.rs`, `gpuprof.rs`, `passprof.rs`, `uiprof.rs` | wgpu renderer path implied by deps (`game/Cargo.toml:25-31`) and module names. |
| Physics/vehicle sim | `physics/` (dir), `vehicles.rs`, `vehicle_model.rs`, `vehicle_pose.rs`, `wheel_pose.rs`, `steer_parts.rs`, `susp_parts.rs`, `damageparts*.rs`, `damagemap.rs`, `tyrefx*.rs`, `carfx.rs`, `rim*` | `main.rs` declares `mod physics;` (`main.rs:20`) and many vehicle subsystems. |
| Gameplay/race/career | `races.rs`, `racescript.rs`, `raceleave.rs`, `racemark.rs`, `checkpoints.rs`, `ghostroute.rs`, `startwarp.rs`, `career.rs`, `rewards.rs`, `saveflow.rs`, `save_gaps.rs`, `mc4.rs`, `mc4b.rs`, `prerace.rs`, `oppick.rs`, `oppmgr.rs`, `rubber.rs`, `rubber_offline.rs` | Race/career/save-flow modules present (`main.rs` mod list; `game.rs:1-90` shows race/results/bmt state). |
| Police/rivals/traffic/peds | `police.rs`, `rivals.rs`, `traffic.rs`, `traffic_offline.rs`, `roamers.rs`, `parked.rs`, `ambient.rs`, `peds.rs`, `drivers.rs` | Explicit police/rivals/traffic modules (`main.rs:54-55,130-132,136-138`). |
| Navigation/minimap/GPS/world streaming | `navjob.rs`, `railroute.rs`, `tcp_rail.rs`, `cruiserail.rs`, `cruiser.rs`, `cruisedrive.rs`, `cruising.rs`, `citymap.rs`, `fillmap.rs`, `hudmap.rs`, `hudmap_gpu.rs`, `hookicons.rs`, `ground_sheet.rs`, `occluder.rs`, `occlusion.rs`, `world.rs` | Nav/minimap/world modules present. |
| Audio/radio/cutscene audio | `audio.rs`, `sound.rs`, `sndobj.rs`, `engaudio.rs`, `collaudio.rs`, `ambaudio.rs`, `caraudio.rs`, `ptxaudio.rs`, `speech.rs`, `radio.rs`, `video.rs` | `game/Cargo.toml:44` uses `rodio`/symphonia. |
| Front-end/menus/UI/Flash | `flash_ui.rs`, `selfmovie.rs`, `menu3d.rs`, `menugloss.rs`, `subfont.rs`, `glyphs.rs`, `hud.rs`, `readouts.rs`, `catalog.rs`, `photoalbum.rs`, `garagein.rs`, `hangoutin.rs`, `modgarage.rs` | UI is Flash/movie-heavy plus in-game HUD. |
| Cutscenes/camera/story scenes | `cine.rs`, `cinecast.rs`, `cinecar.rs`, `cinedriver.rs`, `cutscene.rs`, `cutlights.rs`, `propanim.rs`, `propfx.rs`, `props/`, `storywarp.rs` | Story/cutscene modules present. |
| Input/controls/bindings | `pads.rs` (SDL3), `keybinds.rs`, `controls_ref.rs` (test) | SDL3 pad/audio/hid/sensor deps (`game/Cargo.toml:39-40`); keybind model shared via config crate (`config/keybinds.rs:1-23`). |
| Save/profile | `mc4.rs`, `mc4b.rs`, `save_gaps.rs`, `saveflow.rs`, `replay*.rs` | Save and replay-related modules. |
| Tuning/mods/assets helpers | `tunebuild.rs`, `modcars.rs`, `modfs.rs`, `modgarage.rs`, `assets.rs`, `catalog.rs`, `carblob.rs` | Mod/tuning/asset handling in-game. |

"1:1 with original" / status-tracking evidence (prompt asked): `README.md:36-41` states project standard is 1:1 and every original-executable function is tracked by status (ported-verified, ported-unverified, known-not-ported, replaced-by-converted-data, not-needed) with ~17% closed; the maintainer tracking mechanism in code is `mcla-tool registry` (`crates/tool/src/main.rs:12,32,73`, `crates/tool/src/registry.rs:1-84`) over `docs/registry/*.tsv` schema/statuses including `ported-verified/ported-unverified/deviation/replaced-by-data` (`registry.rs:56-90`). **I did not inspect `docs/registry/*.tsv` contents in this clone (not under sampled files)**; status is evidenced by tool/schema/readme, not by row-by-row audit.

## 3. Data/format knowledge relevant to SA plan

| Format/system in rusty-mcla | Evidence | Relevance to our SA world/race lanes (W04-W13, R01-R30) / MCLA district conversion (M3/M4) |
|---|---|---|
| RPF3 archive container (TOC, AES-256-ECB, hash-keyed entries, file/resource kinds, compressed/raw) | `crates/formats/src/rpf3.rs:1-120` (header/TOC layout, classify), `formats/src/lib.rs:3-9` | Directly useful as *format reference* for clean-room lister/importer design (W08/R26) and for understanding MCLA archive access constraints; do not copy code. |
| RSC5/resource + XMem/LZX | `formats/src/lib.rs:4-6,31`, `rpf3.rs:57-64` (resource kind flags), install uses formats/rpf3/rsc path | Useful for feasibility only: confirms resource wrapper complexity for any future texture/model extraction (W08/W13, M3 gate). |
| Script objects (`.sco`), encrypted/compressed disc form -> plain form; bytecode/string extraction helpers | `crates/formats/src/sco.rs:1-139` (magic forms Scr/scr/Scp, AES+zlib, raw form handling, opcode comments/strings) | Confirms race/event logic may live in scripts/data (supports plan caution R26 "event extraction not promised"). Useful for understanding what "script/data" means, not directly portable to SA. |
| String tables (`strtbl`), names/hash | `formats/src/lib.rs:29-35`, `hash.rs/names.rs` modules, `hooks.rs:121-128` language selection uses `mcla_formats::strtbl::set_language` | Useful for MCLA race/district inventory extraction idea (localisation keys) in W08/R26; SA has different localization system. |
| AVM1/Flash/SWF | `formats/src/lib.rs:12`, `rage/swf.rs` in rage dir, `flash` crate (`mcla-rs/README.md:11`) | Low direct SA relevance (SA UI is C++/RW/our menu), except as evidence MCLA HUD/UI is Scaleform/Flash-heavy (avoid importing UI code/assets). |
| RAGE resource parsers (`rage/*`: sector/drawable/texture/navmesh/props/vehicle tune etc.) | `crates/formats/src/rage/` listing (`sector.rs`, `drawable.rs`, `texture.rs`, `navmesh.rs`, `navsys.rs`, `props.rs`, `vehtune.rs`, `aitune.rs`, etc.) | High-value *map of data domains* for M3/M4 feasibility: sectors/nav/props/textures/drawables exist as structured resources. Reinforces that district conversion is format-heavy (W03/W08/W13). |
| Vehicle tuning `.r50` / tune schema | `mcla-rs/README.md:23-24` (`data/tune_schema.txt`, `VEHICLE_TUNING.md`), `rage/vehtune.rs` exists | Useful reference for class/tuning semantics if we ever map MCLA classes to SA handling (R01/R28 concept only); no direct format reuse in SA. |
| Save decode (`mc4.sav`, PS3 `RAGE.SAV`) | `crates/savedecode/src/lib.rs:1-104` (`convert`, STFS extract, validate, blank-save test helper; ports Python reference) | Limited SA relevance; pattern reference for "user-owned save/data decode tool with explicit container validation" (could inform future user-data tools) but not W/R core path. |
| Shader translation (Xbox 360 microcode -> WGSL; Python refs) | `mcla-rs/README.md:15,21,52-56`, `crates/install/src/shaders.rs` module (`install.rs:9`), `install` stage `shaders` (`install.rs:24-35`) | Conceptually useful: "generate derived render artifacts locally from user's disc during install, never ship them." Not directly reusable for SA (DX9 SM3.0, different shader stack). |
| Track/navigation formats | `rage/navmesh.rs`, `rage/navsys.rs`, `game/src/navjob.rs`, `railroute.rs`, `tcp_rail.rs`, `racescript.rs`, `checkpoints.rs` | Useful to shape expectations for MCLA route/race-data extraction difficulty (scripts + nav/track systems). Supports plan stance: event extraction not promised; start with inventory/lister (W08/R26). |

## 4. Patterns worth mirroring (not copying)

| Pattern | Evidence | Why mirror in skygfx_plus |
|---|---|---|
| Install/verify/repair manifest pipeline with resumable stages, progress/cancel, data-version migration | `crates/install/src/install.rs:24-177`, `manifest.rs:24-151`, `lib.rs:9-39`; `mcla-tool install/ffmpeg/shaders-wgsl` (`tool/src/main.rs:41-45`) | Good model for our future `tools/asset/list_xarchive.py` / importers: manifest/hash/verify, resumable steps, explicit stage status, no repo mutation. Maps to W08/W13/R26. |
| Registry-based function/status tracking (closed vs known, attrs, claim/release, coverage) | `crates/tool/src/registry.rs:1-120`, statuses/closed/RBD classes (`56-98`), README status model (`README.md:36-41`) | Useful discipline for our W/R lane tracking: explicit status vocabulary and evidence fields. Mirror as docs/report discipline, not code. |
| Settings schema + keybind model shared by app/game/launcher, atomic key writes | `crates/config/src/lib.rs:1-80`, `keybinds.rs:1-140` (32 actions, reserved keys, conflict rules, save-member editing), game reads settings (`hooks.rs:62-118`, `game.rs:106-129`) | Reinforces our append-only config-row + registry pattern (R03/R23). Also useful for future race/world keybind/settings rows (keep schema explicit, defaults, no ad-hoc parsing). |
| Test fixtures / reference comparers / small case files | `mcla-rs/tools/*_reference.py` listed (`README.md:21`), game has many `*_cases.txt`/`*_tests.rs` (`wheel_cases.txt`, `gear_cases.txt`, `park_spawn_tests.rs`, etc., src listing) | Mirrors need for synthetic fixtures and golden-case checks (R01 parser, R26/R27/W13 tools). We must use synthetic fixtures only (no MCLA-derived fixtures). |
| Headless `--screenshot` / deterministic capture hooks | `README.md:90-96` (`--screenshot out.png --frames ...`), `main.rs` has screenshot key and `MCLA_SHOT_*` hooks (`2785-2786,5301,5772,5782,5863,6139` grep) | Strong pattern for visual regression/receipts. Relevant to our manual QA capture discipline (W09/W11/R11/R16/R29) but our game/engine differs. |
| Explicit TODO/evidence discipline in code comments | pervasive `TODO`/decision markers in sampled files (`hooks.rs:14`, `game.rs:103`) and registry statuses/notes model (`registry.rs`) | Aligns with our report `[OPEN]/[V]/[INF]` and receipt discipline; keep claims tied to files/lines. |
| BYO-data local-only install/mod/support boundaries | `README.md:16-24,53-64`, `BUILDING.md:67-77`, launcher support export/logs/save tools (`launcher/README.md:28-36`) | Mirrors D1/D6/D12/D13: local user-owned inputs, no redistribution, clear user-run tooling. |

## 5. Licence / compliance boundary

| Item | Evidence | Boundary for skygfx_plus |
|---|---|---|
| Licence | `LICENSE` is GPL-3.0-only (full text), `mcla-rs/Cargo.toml:9`, `launcher/Cargo.toml:9` declare `GPL-3.0-only` | **Do not copy code** into skygfx_plus. Citing paths/observed behavior in docs is ok; code reuse would trigger GPL-3.0-only obligations for derivative distribution. |
| No game assets/keys distributed | `README.md:11,18-24,66-73`, `BUILDING.md:67-71` | Same as our BYO rule: no MCLA/SA Rockstar assets committed. |
| User-local derived artifacts | shaders translated on user machine into data cache (`README.md:52-56`, `mcla-rs/README.md:15`) | Good precedent for local-only generated outputs (tools under `tools/`, outputs outside repo / user game dir). |
| Third-party notices | `THIRD-PARTY-NOTICES.md` exists (top-level) | If we ever study dependencies, track licences separately; no vendoring. |
| Clean-room for this lane | This report only | No snippets copied from rusty-mcla source; only behavior/structure summaries with path+line citations. |

## 6. Mapping table (rusty-mcla feature -> our plan lane)

| # | rusty-mcla feature (evidence) | Our plan lane(s) | Gap / benefit for skygfx_plus |
|---:|---|---|---|
| 1 | Install pipeline: ISO validate/hash, extract, ffmpeg, audio/video, shader translation, manifest, verify/repair, resumable/cancel (`crates/install/src/install.rs:1-177`, `manifest.rs:24-151`) | W08, W13, R26 (tooling spikes/importers), D13 | **Benefit:** proven shape for robust user-run local pipeline. **Gap:** targets MCLA ISO/RPF/XMem/Xenon shaders, not SA RW formats; we need clean-room Python/std-lib tooling per plan. |
| 2 | RPF3 + RSC5 + XMem/LZX + SCO + string table format support (`formats/src/rpf3.rs:1-120`, `sco.rs:1-139`, `formats/src/lib.rs:3-35`) | W08, R26, R27, M3 feasibility | **Benefit:** confirms exact MCLA container/script domains to inventory. **Gap:** cannot be reused directly (GPL + Rust + different target); use as checklist for clean-room lister. |
| 3 | RAGE resource domain coverage (sector/drawable/texture/navmesh/props/vehtune) (`formats/src/rage/*`) | W03, W08, W13, M3/M4 | **Benefit:** narrows what MCLA district conversion would need (sectors/drawables/textures/props). **Gap:** conversion to SA DFF/TXD/COL/IPL/IDE remains very high risk (plan §7.3/§13). |
| 4 | Registry status system for original-function parity (`tool/src/registry.rs:56-98`, `README.md:36-41`) | R30, all wave checks (process) | **Benefit:** good evidence/status vocabulary (`ported-verified` vs unverified etc.). **Gap:** our project uses docs/reports/receipts, not this TSV tool; adopt discipline only. |
| 5 | Config schema + 32-action keybind model + atomic key write (`config/src/lib.rs:1-80`, `config/src/keybinds.rs:1-140`) | R03, R23, R24, D3/D4 | **Benefit:** validates explicit schema/default/conflict model for controls/settings. **Gap:** SA integration is different (RW/Win32 menu system, existing menu registry locks). |
| 6 | Headless screenshot/capture hooks and deterministic run options (`README.md:90-96`, `main.rs:294,2721-2786,5301-5863`) | W09, W11, R11, R16, R29 | **Benefit:** capture-first QA pattern. **Gap:** SA needs in-game/ASI capture receipts/log grep; no direct harness reuse. |
| 7 | Save decode/container validation for original MCLA saves (`savedecode/src/lib.rs:1-104`) | R17 (concept only), future optional tooling | **Benefit:** example of strict container validation and conversion tests. **Gap:** SA progression uses different save/runtime constraints (D7 open). |
| 8 | Game module separation (race/checkpoints/racescript/career/rubberband/police/rivals/nav/audio/UI) (`game/src/main.rs` mod list, `game.rs`) | R04-R22, W10-W11 | **Benefit:** confirms natural subsystem boundaries similar to plan's `src/race/*` decomposition. **Gap:** their implementation is MCLA-specific/wgpu; SA must hook RW/GTA systems. |
| 9 | BYO disc + local generated shaders/assets only (`README.md:16-24,52-56`, `BUILDING.md:69-77`) | W01, W06, W08, W13, D1/D6/D12 | **Benefit:** aligns with plan BYO/local-only policy. **Gap:** we still need explicit SA-side legal/provenance sheets (W01/W02/W13). |
| 10 | Launcher/update/save-manager/log-export UX around local install (`launcher/README.md:18-40,82-107`) | P6 polish / horizon (W14) / operator tooling (out of near-term race/world code) | **Benefit:** reference for user-friendly local install/update/support flow. **Gap:** separate product surface; not part of skygfx_plus ASI deliverable and must avoid GPL code copying. |

## 7. Top lessons + risks

### Lessons (actionable)
1. **Stage everything as resumable, verifiable, local-only pipelines.** rusty-mcla's install pipeline is a strong operational pattern (manifest/hash/stage state/verify/repair) (`install.rs:24-177`). Our W08/R26/W13 tools should mirror this shape (clean-room) with synthetic fixtures and no repo outputs.
2. **Track status with explicit evidence vocabulary.** Registry statuses (`ported-verified` etc., closed vs not closed) show the value of separating "present" from "verified" (`registry.rs:56-98`). Our W/R reports should keep the same hard distinction (already in plan, reinforce in wave checks).
3. **Separate data extraction/inventory from gameplay promises.** The codebase treats formats/scripts/resources as inspectable domains but keeps game behavior complex; this supports plan's decision to start with lister/inventory (W08) before any event extraction (R26) or district conversion (W13/M3).
4. **Generated-from-user-data artifacts stay local.** Shader WGSL is generated on user machine (`README.md:52-56`) — good compliance/packaging precedent for any MCLA-derived intermediate outputs.
5. **Subsystem boundaries are stable even across engines.** The game crate's module split (race/checkpoints/nav/AI/rubberband/police/UI/save) validates our `src/race/*` decomposition (plan §8.1) as a sane mental model, even though SA implementation will differ.

### Risks / cautions
- **Licence contamination risk (high):** GPL-3.0-only (`LICENSE`, Cargo metadata). Do not copy code/struct layouts/comments/tables into skygfx_plus.
- **MCLA format complexity risk (high):** RPF3/RSC5/SCO/XMem and many RAGE resource types (`formats/src/*`, `rage/*`) mean importer/converter scope can balloon; keep W08 read-only lister first.
- **False equivalence risk (medium):** rusty-mcla is a full Rust/wgpu reimplementation, not an SA mod; module names do not imply drop-in design for RW/GTA SA.
- **Doc drift in reference repo (low/medium):** README points to `../docs/*` files that are absent in this clone (`mcla-rs/README.md:2` vs find results); rely on code + present docs.
- **No runtime/data verification in this lane (known):** no ISO, no game run, no extracted assets inspected.

## 8. Recommended short "scaffold utilisation" list for next 2 waves

Aligned to plan priority (world expansion + remaster first; races side story later) and existing lane IDs:

1. **Wave A (P0/P1, docs+tooling discipline): W01/W02/W03 + W08 prep**
   - Use rusty-mcla only as a *checklist* for archive/script/resource domains (`formats/src/rpf3.rs`, `sco.rs`, `rage/sector.rs`) when writing W03/W08 lister spec.
   - In W08, implement a clean-room read-only lister (no extractor) with manifest/hash/log output pattern inspired by install pipeline stages (`install.rs` evidence) but no code reuse.
   - Keep R01 format/schema work independent (SA-native route/race format), but borrow the "evidence/status first" discipline from registry model.

2. **Wave B (P1/P2 bridge): W04/W05/W09 + R01/R28 (data-only) + R04 spike gate**
   - W04/W05: prioritize texture/asset override remaster path (local, removable) before any MCLA geometry conversion (matches plan and avoids RAGE->RW risk).
   - R28 data-only authored routes can proceed in parallel once R01 schema is frozen; do not block on MCLA import.
   - R04/R06/R07 only after world/remaster P1 receipts; use rusty-mcla module boundary as sanity check for race subsystem split, but implement SA-native hooks/state only.

(Out of next-2-wave scope but noted): R26/W13 import/conversion only after W08 lister outputs prove what exists; M3 remains go/no-go.

## Coverage

- Inspected (present): top-level docs (`README.md`, `BUILDING.md`, `LICENSE`), `launcher/README.md`, `launcher/Cargo.toml`, `mcla-rs/README.md`, `mcla-rs/Cargo.toml`, `mcla-rs/VEHICLE_TUNING.md` (path presence), crate manifests/sources for `game`, `install`, `formats`, `config`, `savedecode`, `tool` entry points; game src listing (209 files) and selected modules (`main.rs`, `hooks.rs`, `game.rs`); format modules (`rpf3.rs`, `sco.rs`, rage dir listing); registry/install/keybind code headers.
- Not inspected: `docs/PROJECT.md` / `docs/FORMATS_TOOLS.md` / `docs/LAUNCHER.md` / `docs/CONTROLS_OPTIONS.md` (not present in clone), full `docs/registry/*.tsv` contents, most gameplay module implementations, Python tools bodies, runtime build/test execution, any MCLA game data.
- Confidence: **high** on repo layout/licence/pipeline/module boundaries; **medium** on detailed gameplay semantics (names/modules inspected, not deep behavior audit); **not verified** on runtime parity claims except as stated by repo docs.

## 10-row mapping summary (quick scan)

| rusty-mcla | skygfx_plus lane | Note |
|---|---|---|
| Install/manifest/verify/repair pipeline | W08/W13/R26 | Mirror pipeline discipline, clean-room only |
| RPF3/RSC5/SCO format stack | W08/R26 | Inventory target, no code reuse |
| RAGE sector/drawable/texture/nav resources | W03/W08/M3-M4 | Feasibility map, high conversion risk |
| Registry status tracking | R30/process | Evidence vocabulary only |
| Config schema + keybind model | R03/R23 | Schema/default discipline |
| Headless screenshot hooks | W09/W11/R29 | QA receipt pattern |
| Save decode (mc4/PS3) | R17 concept | Validation pattern only |
| Race/checkpoint/nav module split | R04-R22 | Boundary sanity check |
| BYO/local-generated artifacts | W01/W06/W08/W13 | Policy alignment |
| Launcher local support/update UX | W14 horizon | Product-surface reference only |

Fix type: docs | Duration: 2026-12-25T18:52:00Z-2026-12-25T18:59:34Z | Files: docs/reports/rusty-mcla-scaffold-analysis.md
