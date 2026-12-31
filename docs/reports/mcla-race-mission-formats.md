# MCLA Race/Mission Formats (bounded cache sample)

## Scope / safety
- Read-only ISO source: `K:\C22167221459861C74BD18B65940C9DB.iso` (XDVDFS/RPF3 unlocked via local rusty-mcla mcla-tool; no code copied into repo).
- Bounded extraction only. No writes to K: root. No game assets committed to repo.
- Extracted metadata to `K:\art\mcla_extract\cache\` (pre-existing dir contained other files; only files listed in `_mcla_extract/extract_sel.log` were written by this pass).
- Second tiny sample pass to `_mcla_extract/samples2/` (local, untracked) for SCO/traffic/big-race inspection.

## Bounded extraction log / summary
- Tool: `extract_sel` (temp-built from rusty-mcla workspace, local run) with per-file cap 2MB, total cap 400 files / 200MB.
- Command (exit 0): `extract_sel.exe "K:/...iso" "xarchive_cache.rpf" ".../names.txt" "K:/art/mcla_extract/cache" "tune/career/missions" "tune/checkpoint" "tune/race/" "tune/vehicle" "tune/city" "racestartgridmapping" "tune/cutscene/racestart" "career/events" "careerscript" "careervoices" "subtitle" "district" "tune/ambients/traffic"`
- Result: `SUMMARY extracted=400 bytes=2750236 skipped_big=0` (log: `_mcla_extract/extract_sel.log`).
- Second pass (exit 0): patterns `script_obj/game/career/events/BEAT_GH_04_MUSCLE_READY_TO_START_ON_ENTER.sco`, `tune/ambients/traffic`, `tune/race/0xf55d78a1` -> `SUMMARY extracted=257 bytes=878061 skipped_big=0` (`_mcla_extract/samples2/`).

### Extracted counts by category (pass 1, from log)
| category (path prefix) | files | notes |
|---|---:|---|
| `tune/career` (missions) | 166 | mission XMLs (district/race/tournament/hangout/timetrial/beat/find) |
| `tune/vehicle` | 111 | vehicle lists/tune text + hashed blobs |
| `tune/cutscene` | 90 | racestart grid mapping + racestart generated entries (many tiny bnd/hash files) |
| `tune/checkpoint` | 15 | checkpoint visual/param defs (hashed names) |
| `resources/ui` | 6 | subtitle font textures refs |
| `tune/city` | 5 | `city.lst`, `grid.aogrid`, `grid.grid`, `ambientnight.act/raw` |
| `tune/audio` | 4 | CareerScript/Voices XMLs |
| `tune/race` | 3 | race list/def blobs (`0x0f1f4d8d`, `0x40706a57`, `0xf55d78a1`) |
| **total** | **400** | 2,750,236 bytes written |

## Observed formats (clean-room facts)

### 1) Mission definitions (`tune/career/missions/*.xml`) — XML text
- Evidence: `K:\art\mcla_extract\cache\tune\career\missions\EXOTIC_CHAMP.xml`, `RACES_IN_BEACHES.xml`, `RACE_GH_02.xml` (`file`: XML 1.0 ASCII CRLF).
- Root: `<mcMission>`.
- Fields: `szId`, `szTitleId`, `szDescriptionId`, `szHookmanNameId`, `szDistrictName`, flags (`bAlwaysHidden/AutoStart/AutoComplete/Repeatable/...`), `aPrerequisites` (requirements/conditions: `mcConditionStat`, `mcConditionMission`), `aObjectives` (`mcConditionTallyRace` with `nTally`, `szRaceType`, `szRaceSubType`, `nMinimumPlacement`, `szDistrict`; or `mcConditionString` mission events), `aRewards` (`mcRewardMission` unlocks), `aEvents` (`mcMissionEventScript` with script names like `Game/Career/Events/...`), reminders, `szDirectory`, `nDownloadableBitfield`.
- Maps to race/mission graph: district, race type/subtype, placement/lap/tally goals, unlock chain.

### 2) Race definitions (`tune/race/0xf55d78a1` big blob; `0x0f1f4d8d` list) — ASCII text (custom key/block)
- Evidence: `_mcla_extract/samples2/tune/race/0xf55d78a1` (615,934B named in TOC; text), `0x0f1f4d8d` (14,914B).
- `0x0f1f4d8d`: `City sc` + repeated `Race { Id game/Race/<District>/<Type>/<name> }` index.
- `0xf55d78a1`: repeated race blocks keyed by race id path (`game/Race/...`) with fields observed: `SafetyCam`, `AllowRaceStarter`, `EasyRace`, `DevOnly`, `RaceType` (Ordered/etc), `SubType` (Circuit/Ordered/etc), `District`, `NumLaps`, `StartBeaconPosition` (xyz), `StartBeaconRadius`, `FFAInnerRadius/OuterRadius`, `OpponentsAllowed`, `CarConfigName`, `TargetTime` (multiple), `GoalTargetTime`, `TargetDamage`, `GridType` (e.g. `2x4_Race_Grid`), `NumCheckpointPositions` (count observed; 3634 "Checkpoint" token occurrences in file).
- Maps directly to route/race schema: id, mode/type, laps, district, start beacon, grid, opponent count, targets, checkpoint count/positions.

### 3) Checkpoint tune (`tune/checkpoint/*`) — ASCII text (RAGE-like config block)
- Evidence: `K:\art\mcla_extract\cache\tune\checkpoint\0x17d15e2a` (`ASCII text`).
- Content: `type: a` + `mcCP { m_lightColor1/2, m_ParticleColor, m_ParticleShadowColor, m_LightColumnColor, m_flickerRandom/Speed, m_innerDiscColor1/2, m_outerDiscColor1/2 }`.
- Visual checkpoint style params, not route coordinates.

### 4) Career script/voices (`tune/audio/CareerScript.xml`, `CareerVoices.xml`, SC variants) — XML-ish text
- Evidence: `K:\art\mcla_extract\cache\tune\audio\CareerScript.xml` (318,467B named; starts `<Scenarios> <Scenario ...>`), `CareerVoices.xml`.
- Scenario/dialogue metadata (name, delay/freq, mixer, lines). Not race geometry.

### 5) Event scripts (`script_obj/game/career/events/*.sco`) — compiled binary (SCO)
- Evidence: `_mcla_extract/samples2/script_obj/game/career/events/BEAT_GH_04_MUSCLE_READY_TO_START_ON_ENTER.sco` (372B). Header bytes `53 63 72 0e ...` ASCII `Scr` (u32le0 0x0e726353 / "Scr\\x0e").
- Compiled script object; not parseable as text. Needs SCO/RSC script decoder.

### 6) Racestart grid mapping (`tune/cutscene/racestartgridmapping*.tbl`) — ASCII text table
- Evidence: `K:\art\mcla_extract\cache\tune\cutscene\racestartgridmapping.tbl`.
- `RacestartGridMappingTable { Grid <name> <id> { Cutscene game/cinescripts/generated/racestart/... } }` (grid layouts like `1x1_Race_Grid`, `2x4_Race_Grid`).

### 7) Vehicle tuning/lists (`tune/vehicle/*`) — mixed ASCII text + hashed binary/deflate
- Evidence: `K:\art\mcla_extract\cache\tune\vehicle\wheel_models.list` (text tree), `vinyl_shapes.list`, `OpponentVinylList.list`, `stockBrakeIndex.txt` (names seen in TOC/named list); other hashed entries.
- Vehicle class/tuning/visual selection lists; some binary configs unresolved.

### 8) Traffic/ambient tuning (`tune/ambients/traffic/*`) — XML text
- Evidence: `_mcla_extract/samples2/tune/ambients/traffic/0xc8610a7e/mcAmbientType.xml` (`mcAmbientType`: instance count, taxi flag, wheel count, audio type, speed/accel/decel/steer/turning radius).
- Also `mcAmbientRenderCarType.xml`, `mcAmbientCarTypeColor.xml`, `mcAmbientWheelTuning.xml` etc.

### 9) City/map support (`tune/city/*`) — mixed binary/text
- Evidence: `tune/city/city.lst` (text, 12515B), `tune/city/sc/grid.aogrid`/`grid.grid` (small binary/deflate), `ambientnight.act/raw` (binary). HUD map textures in `ui/hudmap/`.

### 10) Localisation/subtitles — text
- Evidence: `tune/cutscene/Story/*/subtitle.txt` and `.csv` (38 named). UI fonts/subtitle font textures also present.

## Mapping into our race_packs schema (.race/.route/classes/series)

| MCLA field/source | race_packs target | note |
|---|---|---|
| race id (`game/Race/<District>/<Type>/<name>`) | `.race`/`.route` id + pack path | normalize to stable slug; preserve original id as source_id |
| `RaceType`/`SubType` (Ordered/Circuit/...) | race mode/type enum | map Ordered->sprint/point-to-point; Circuit->circuit/laps |
| `NumLaps` | laps | 0 => point-to-point |
| `District` | district/region/series tag | Hollywood/Beaches/Hills/Downtown/SC etc. |
| `StartBeaconPosition` + Radius | start position/radius | xyz + radius |
| `NumCheckpointPositions` / checkpoint blocks | route checkpoints | need full block parse from big race blob (positions/order) |
| `OpponentsAllowed` | max opponents/grid size | direct |
| `GridType` | grid/start template | map via racestartgridmapping table |
| `GoalTargetTime`/`TargetTime`/`TargetDamage` | objectives/medals/targets | optional |
| `CarConfigName` / vehicle lists | vehicle class restriction / recommended car | map to classes schema |
| mission XML objectives/rewards/prereqs | series/progression graph | unlock chain, district champs, tally races |
| subtitle IDs (`szTitleId`/Desc) | localisation keys | keep IDs; resolve via subtitle/career voice tables where possible |

## 10 concrete conversion recommendations (for `tools/race/import_xarchive.py` R26 + R27 remap)
1. **Input manifest first:** consume `_mcla_extract/xarchive_cache_rpf_named.txt` (or RPF TOC) as index; select by path regex (`tune/career/missions/*.xml`, `tune/race/*`, `tune/checkpoint/*`, `racestartgridmapping*.tbl`) with per-file size cap and path-traversal-safe output resolution.
2. **Parse mission XML as primary graph:** read `mcMission` fields (`szId`, district, objectives, `mcConditionTallyRace`, rewards/unlocks) into an intermediate JSON model; this defines series/progression, not geometry.
3. **Parse `tune/race` text blocks:** implement a line/block parser for `Race { ... }` records (key/value pairs, nested checkpoint/position blocks). Emit one intermediate record per race id.
4. **Normalize race IDs:** split `game/Race/<District>/<Type>/<name>` into `{district,type,name,source_id}`; slugify for pack filenames; keep original id for traceability.
5. **Map modes/laps:** `SubType/Circuit + NumLaps>0` => circuit; `Ordered + NumLaps==0` => ordered/sprint; preserve raw `RaceType/SubType` for R27 review.
6. **Extract checkpoints/beacons:** map `StartBeaconPosition/Radius` to start; parse `NumCheckpointPositions` and checkpoint position entries into ordered route points; flag missing/ambiguous coordinate blocks as blocker records (do not guess).
7. **Grid/opponent mapping:** map `GridType` via `racestartgridmapping.tbl` and carry `OpponentsAllowed`; emit warnings when grid template missing.
8. **Vehicle/class mapping:** link `CarConfigName` / opponent vehicle refs to `tune/vehicle` lists where named; output class hint fields, but mark unresolved hashed vehicle tunes as `needs_manual_map`.
9. **R27 remap layer:** generate a remap table (`source_id -> target_pack/race/route/class/series`) with confidence + TODO fields; never auto-commit guessed routes. Use mission rewards/prereqs to build series ordering.
10. **Binary/SCO handling:** for `.sco` (`Scr` magic) and hashed binary blobs, emit metadata-only records (path, hash, size, magic, source parent mission) and mark `blocked:needs_decoder`; do not attempt unsafe parse.

## Blockers (exact)
- Hash-only names: 18428/23931 cache entries unresolved by names.txt; includes many checkpoint/race/vehicle blobs.
- Route geometry not fully decoded: `tune/race/0xf55d78a1` clearly contains checkpoint-related fields (`NumCheckpointPositions` 3634 tokens) but full checkpoint position block structure needs a focused parser (text appears structured; feasible).
- Event scripts are compiled SCO (`Scr` magic `53 63 72 0e ...`, u32le0 0x0e726353) — binary, needs decoder; mission XML only references script names.
- `tune/checkpoint/*` samples are visual params (mcCP colors/flicker), not world checkpoint coordinates.
- No audio/music/audlo RPF inventory/extract in this pass.
- Proprietary assets/licensing: BYO-local only; no commit/redistribution.

## Validation
- Extraction logs exist: `_mcla_extract/extract_sel.log` (400 lines OK + SUMMARY), second pass command output captured in shell (257 extracted).
- Sampled files readable: mission XML, race text blobs, checkpoint text, gridmapping tbl, vehicle lists, traffic XML, SCO binary header.
- No gigabyte dump; total extracted by our passes ~3.6 MB.
- No K: root writes; no repo asset commits.
