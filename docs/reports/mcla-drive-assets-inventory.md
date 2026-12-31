# MCLA Drive Assets Inventory (2026-03-25)

## Scope / safety
- Read-only on ISO and K:\ sources. No writes to K:\ root or ISO. No assets committed to git.
- Bounded outputs only: text listings/TSV under `skygfx_plus/_mcla_extract/` (local, untracked). Broken clean-room probe script removed.
- No Rusty-MCLA code copied into skygfx_plus (GPL-3.0-only). Used local temp clone only to run its tool.
- Extraction paths: not performed (no mass extract). Any future extract must validate resolved paths stay under output dir (path-traversal guard) before writing.

## What is on K: (top-level)
`ls K:/` (observed):
`C22167221459861C74BD18B65940C9DB.iso` (6,570,151,936 B), `art/`, `games/`, `GOG Games/`, `installs/`, `mc_pipeline/`, `OpenMW 0.50.0/`, `PSAutoRecover/`, `SteamLibrary/`, `System Volume Information/`, `tools/`, `vids/`, `tmp-parity-scratch/`, recycle/err/txt leftovers.

`K:/tools`: `gtexture/`, `sannybuilder/`, `sparkiv/`, `Advanced.Uninstaller.PRO...`, `Microsoft Visual Studio/`, `Red-Reality/`, `SoftEther VPN-V4.41/` (no XISO extractor binary observed; `7z` fails on XGD per task note).

## ISO contents (verified)
ISO: `K:\C22167221459861C74BD18B65940C9DB.iso` (6,570,151,936 bytes). Raw XDVDFS (XISO magic at 0x10000), game partition base `0x0`.

`mcla-tool ls` (exit 0) entries:

| size | path |
|---:|---|
| 8,493,056 | /$SystemUpdate |
| 71,680 | /$SystemUpdate/su20076000_00000000 |
| 8,009,728 | /$SystemUpdate/system.manifest |
| 6,505,582,592 | /attract576_16x9.bik |
| 6,442,444,800 | /attract576_4x3.bik |
| 6,007,771,136 | /attract720.bik |
| 9,252,864 | /default.xex |
| 6,070,939,648 | /intro576_16x9.bik |
| 6,194,774,016 | /intro576_4x3.bik |
| 6,318,606,336 | /intro720.bik |
| 1,425,408 | /nxeart |
| 30,720 | /root_directory_padding.pad |
| 1,615,757,312 | /xarchive_audio.rpf |
| 1,463,189,504 | /xarchive_audlo.rpf |
| 2,130,739,200 | /xarchive_cache.rpf |
| 780,304,384 | /xarchive_music.rpf |

## Working way to read / unlock (verified)
- `7z` cannot read XGD/XDVDFS ISO (known). No `extract-xiso`/mcla-tool binary found on K: or temp.
- Built Rusty-MCLA tool locally (temp clone, not copied into project):  
  `cd C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\rusty-mcla\mcla-rs && cargo build -p mcla-tool --release` -> **exit 0** (1m49s, deps cached).
- Read ISO: `mcla-tool ls "K:/C22167221459861C74BD18B65940C9DB.iso"` -> **exit 0** (output: `_mcla_extract/iso_ls.txt`).
- Decrypt/list RPF3 TOC (AES-256-ECB x16; key derived by scanning decrypted `default.xex` against `xarchive_cache.rpf` TOC plausibility):  
  `mcla-tool rpf "K:/C22167221459861C74BD18B65940C9DB.iso" "xarchive_cache.rpf"` -> **exit 0** (`_mcla_extract/xarchive_cache_rpf_list.txt`, 23931 entries, 0 named without names file).  
  `mcla-tool rpf "K:/C22167221459861C74BD18B65940C9DB.iso" "xarchive_cache.rpf" ".../mcla-rs/names.txt"` -> **exit 0** (`_mcla_extract/xarchive_cache_rpf_named.txt`, 23931 entries, 5503 with known names).
- Key/RPF format facts (from local rusty-mcla source, reference only): RPF3 header+TOC@0x800, AES-256-ECB x16, key is 32-byte window in decrypted `default.xex` image; XEX2 normal-encrypted/basic-compressed, retail XEX key is published console constant; `keys::derive` finds window by plausible TOC entries. No key material written to report.

## xarchive_cache.rpf inventory (decrypted TOC)
- Total entries: **23,931**. Named (via mcla-rs names.txt 4241 names): **5,503**. Unnamed remain hash-only.
- Entry kinds (named list lines): 7,140 files + 1,863 dirs = 9,003 named rows shown; remainder hash-resolved entries unnamed.
- Top-level named dirs (by named-row count): `tune` (4943), `script_obj` (1880), `resources` (1478), `shaders` (423), `ui` (99), `textures` (57), `vehicle` (43), `audio` (31), `fx` (19), `sky` (14), `preload` (5), `anim` (4), `raceeditor` (3), `city` (3).

### Category hits (named entries; lowercased substring)
| category | named hits | notable paths/samples |
|---|---:|---|
| race | 1690 | `tune/race/` (3 files: `0x0f1f4d8d` 14914B, `0x40706a57` 1591B, `0xf55d78a1` 615934B deflate); `tune/career/missions/RACES_IN_BEACHES.xml`, `RACES_IN_DOWNTOWN.xml`, `sc/RACES_IN_SC.xml`, `RACE_*` mission XMLs; `tune/cutscene/racestart*`, `racestartgridmapping*.tbl`; `script_obj/game/career/events/*READY_TO_START_ON_ENTER.sco`; `resources/ui/raceeditor/` |
| checkpoint | 19 | `tune/checkpoint/` (14 hashed entries, small 299-478B deflate); `tune/rmptfx/textures/checkpoint_arrows_anim_{0,1,2}.dds` |
| career | 640 | `tune/career/` (24 dir entries incl missions/); `tune/audio/CareerScript.xml` (318467B), `SC_CareerScript.xml`, `CareerVoices.xml`, `SC_CareerVoices.xml`; `script_obj/game/career/events/` (110 named) |
| tune | 4952 | broad: vehicle/audio/camera/lighting/ui/sky/rmptfx/physics/career/city/ambients/traffic/checkpoint/race/etc. |
| vehicle | 674 | `tune/vehicle/` (29 entries incl `wheel_models.list`, `vinyl_shapes.list`, `OpponentVinylList.list`, `stockBrakeIndex.txt`, globalgfxtuning); `resources/vehicle/` (107+ vehicle model dirs, `vp_*`/`va_*`/`vpd_*`) |
| localisation | 0 (by "locali") | but localisation-like data exists: `tune/cutscene/Story/*/subtitle.txt` + `subtitle.csv` (38 named subtitle files; intro/district/city champs/find/beach etc.), `ui/fonts/` (7), `vehicle/shared_font/` (4). No `localization` dir name found. |
| frontend | 0 | no explicit `frontend` name; UI exists under `tune/ui/`, `resources/ui/`, `ui/`. |
| district | 22 | `tune/career/missions/district_champs*.xml` (beaches/hills/downtown); `tune/cutscene/Story/CUT_STORY_DISTRICT_CHAMPS(_NIGHT)/` |
| map | 20 | `ui/hudmap/` (mask/stencil/dds/raw refs), `resources/ui/hudmap/`, `tune/cutscene/racestartgridmapping*.tbl`; also env-reflect maps/textures (not world route map). |
| landmark | 0 (named) | `ambience_landmarks` exists in names.txt but no matching named RPF entry observed; may be hash-only/unresolved. |
| mission | 337 | `tune/career/missions/` (168 named incl `EXOTIC_CHAMP.xml`, `DOWNTOWN_TOURNAMENT.xml`, `HANGOUT_*`, `TIMETRIAL_*`, `TOURNAMENT_*`, `BEAT_*`, `FIND_*`, `RACE_*`, `REPEAT_*`, subdir `sc/`) |
| route | 0 | no `route` name; route/waypoint data likely inside hashed race/checkpoint/mission blobs (not name-resolved). |
| traffic | 299 | `tune/ambients/traffic/` (43 dirs, many `va_*` vehicle ambient profiles) |
| garage | 1676 | `resources/ui/textures/garage/*` (vinyls/icons/reward vehicles), `resources/ui/garage/` |
| event | 140 | `script_obj/game/career/events/` (109 dir children; mostly `*_READY_TO_START_ON_ENTER.sco`) |

### Samples / evidence (bounded)
- Full named listing: `_mcla_extract/xarchive_cache_rpf_named.txt` (23932 lines). Hash-only listing: `_mcla_extract/xarchive_cache_rpf_list.txt`.
- ISO listing: `_mcla_extract/iso_ls.txt`.
- No binary game assets extracted into repo; no gigabyte extraction performed.

## Compatibility mapping to race_packs/base (R01/R28) and W04/W10/W13 lanes
| MCLA source (observed) | Our lane/format | Mapping note |
|---|---|---|
| `tune/career/missions/*.xml` (race/mission defs, districts, tournaments, hangouts, time trials) | R01/R28 race pack definition inputs; W10 mission/race scripting lane | Closest conceptual match to race/mission metadata. Needs schema translation (MCLA XML/SCO ecosystem != our RPFM/R01 pack). |
| `script_obj/game/career/events/*.sco` | W10 mission/script lane | Compiled script objects; useful as behavior reference, not directly portable. |
| `tune/race/*` (3 files, mostly hashed) | R28 route/race tuning | Likely race tuning blobs; names unresolved except dir. Requires format decode. |
| `tune/checkpoint/*` (hashed small defs) | R28 checkpoint/route lane | Candidate checkpoint definitions; unresolved names/format. |
| `tune/cutscene/racestartgridmapping*.tbl` | R01/R28 start/grid mapping | Directly relevant to race start positioning; text/table-like asset worth extracting as sample later. |
| `tune/vehicle/*` (`wheel_models.list`, `vinyl_shapes.list`, `OpponentVinylList.list`, tune blobs) | W13 vehicle tuning lane | Good source for vehicle tuning/visual lists; not 1:1 with SA handling/vehmods. |
| `resources/vehicle/vp_*` / `va_*` | W13 vehicle art/resources lane | Art/model resources, Xbox 360 formats; conversion needed. |
| `tune/ambients/traffic/*` | W04 world/traffic lane | Traffic ambient tuning; map to ped/traffic population concepts. |
| `tune/city/*` (`city.lst`, `grid.*`, `ambientnight.*`) | W04 world/map lane | City/grid/ambient data; partial map/world hints, not full route geometry. |
| `ui/hudmap/*`, `racestartgridmapping*` | W04 map/race UI lane | Minimap/grid support data. |
| `tune/cutscene/Story/*/subtitle.*` | localisation/support lane | Localisation/text evidence (csv/txt), not race route. |

## What remains blocked
- **Full name coverage:** only 5503/23931 cache entries named by `mcla-rs/names.txt`; route/checkpoint/landmark blobs mostly hash-only.
- **Format decode for hashed blobs:** checkpoint/race tune/resource blobs need MCLA-specific decoders (RSC/SCO/XML/bin schemas) beyond TOC listing.
- **Audio/music/audlo RPFs not inventoried:** present on ISO; TOC can be listed same way, but not done (bounded scope).
- **No direct port:** MCLA assets/formats are not drop-in for SA/RPFM race_packs; conversion + licensing constraints apply.
- **Licensing/legal:** game assets are proprietary; BYO-local only, no redistribution/commit. Rusty-MCLA is GPL-3.0-only (do not copy into this repo).
- **Extraction tooling:** mcla-tool can extract, but full cache extract is ~2GB+ and contains proprietary assets; only bounded metadata samples should be copied.

## Complete extraction feasibility (from hard drive now)
- **Feasible now (technically):** Yes, from local ISO on K: using built `mcla-tool` (or equivalent clean-room XDVDFS+RPF3 reader) with `default.xex`-derived key.
- **Commands (proven):** `mcla-tool ls <iso>` and `mcla-tool rpf <iso> <archive> [names.txt]` both exit 0.
- **Full extract command (available, not run):** `mcla-tool extract "K:/C22167221459861C74BD18B65940C9DB.iso" "xarchive_cache.rpf" "K:/art/mcla_extract/cache_full" ".../mcla-rs/names.txt"` (would extract/decompress; large). Same pattern for `xarchive_audio.rpf`, `xarchive_audlo.rpf`, `xarchive_music.rpf`.
- **Prereqs present:** ISO, cargo/rustc, pycryptodome, rusty-mcla temp clone source, names.txt.
- **Not done / caution:** full extraction not executed due bounded/no-gigabytes instruction; if run, output must go to `K:\art\mcla_extract\` or local temp, path-traversal-safe, not committed.

## Commands used (exit codes)
```text
pwd && ls rusty-mcla temp clone                       # inspected
ls K:/ ; ls K:/tools ; ls skygfx_plus/_mcla_extract  # inspected
cargo build -p mcla-tool --release (in rusty-mcla/mcla-rs)  # exit 0
mcla-tool ls "K:/C22167221459861C74BD18B65940C9DB.iso" > _mcla_extract/iso_ls.txt  # exit 0
mcla-tool rpf "K:/...iso" "xarchive_cache.rpf" > _mcla_extract/xarchive_cache_rpf_list.txt  # exit 0
mcla-tool rpf "K:/...iso" "xarchive_cache.rpf" ".../names.txt" > _mcla_extract/xarchive_cache_rpf_named.txt  # exit 0
python (inline) category counts over named list        # exit 0
rm -f _mcla_extract/mcla_iso_rpf3_cleanroom.py        # exit 0 (cleanup broken probe)
```

## Validation
- `_mcla_extract/iso_ls.txt`, `xarchive_cache_rpf_list.txt`, `xarchive_cache_rpf_named.txt` exist and readable; line counts 17 / 23932 / 23932.
- TOC decrypt/list succeeded (exit 0) proving key derivation + AES-256-ECB x16 TOC decrypt worked against real ISO.
- No writes to K:\ ISO/root; no git add/commit performed.
