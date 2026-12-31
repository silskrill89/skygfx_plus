# Run 0608 triage — 2026-12-24 05:58:59–06:08:29, deployed ASI 2,861,056 B

_2026-12-24 · docs lane · sources: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (54,621,088 B, 405,054 lines, one session, ends with `[HANG]`), `skygfx.asi` (2,861,056 B, mtime 05:48), `skygfx.ini` (mtime 05:58), `skygfx_hang_2026-12-24_060829.{dmp,txt}`, `skygfx_veh_2026-12-24_060[2-5]*.dmp` (37 files), `docs/reports/veh-av-renewed-rootcause.md`, `docs/reports/run-1636-triage.md`, screenshots in `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\`. Line numbers are `skygfx_dbg.log` unless prefixed `src/` or `ini:`._

## Verdict (TL;DR)

- **Config is PBR-on-IV-preset by explicit INI keys, not a bug by itself.** `gamePreset=12` (IV PC) seeds bp=2 / vp=9 / cf=7 / grade=1 (`L22`, `L718`), then explicit `pipeline=PBR`, `buildingPipe=PBR`, `vehiclePipe=Modern`, `colorFilter=Modern` (`ini:72,87,208,308`) win: `Config: pipeline=0 buildingPipe=3 vehiclePipe=10 colorFilter=8` (`L26`, `L719`). `PipeShaders` (`L302`) confirms `ivBldWant=0 ivBldBound=0 ivVehWant=0 ivVehBound=0` — the IV pipes were never requested or bound in this run.
- **Grade is off at boot, then on by hand.** First config read migrated `ivMode=0 -> ivGradeEnable` (`L27`), second read logged `[IVGrade] enable=0 mask=0x7F` (`L729`). Menu toggle at `06:03:16.593` (`L156203`, `op=2 ivTone=0 mask=0x7A`) switched the gate: 24 `-> SKIP` receipts `05:59:18–06:03:08`, 30 `-> RUN` receipts `06:03:18–06:08:09` (`L1181`, `L157239`, `L400933`). `op=2` is the LUT tonemap (not a user tone-off); `mask=0x7A` is `0x7F` minus the tone bits (`IVGradeTonemapOp`, `src/render/postfx_ivgrade_draw.cpp:109-139`), `applied=1`.
- **VEH storm is `Renewed120.asi+0xD41D`, not skygfx.** 380 `VEH[n]` lines + 190 `[VEH] code=` summaries (`06:02:34.946–06:05:55.067`, `L137190–L270528`), all `READ` at `eip=0x5C0FD41D`, fault `0x23` (110) / `0x29` (80); 37 dumps in-window. Same site as `veh-av-renewed-rootcause.md` (base `0x5C0F0000`, `mov eax,[eax+0x18]`). Non-fatal.
- **Two real skygfx defect families are live in the receipts:** (a) sprite additive flush state leak — `SfConsensus` 527 lines, `deferred-additive-hold` skipping repair every ~2 s from `05:59:37.101` to `06:08:13.439`; (b) decal/shadow state drift — `LegacySync` 127 lines, 122 drift events all `fixed=`, incl. `decal_stored drift=2`; `StateCoh`/`PipeState` alpha-exit drift 12/min.
- **Magenta-wall best-fit materials (06:07:46 shot):** `gen_chrome` (NODEPTH, blend on, `hasAlpha=0`) + `block2_high` pair drawn every frame `06:07:39.948–06:08:06.090` (`L362305–L396877`, 1285+1285 lines), `ws_dudelogo` TexDbMiss at the shot instant `06:07:46.959` (`L372800`), and `@hite` matCol=0 `material-zero` (`L372762`). `alleydoor9b` (`psBind=0`, ref 1/2, 509 lines) burst `06:07:06–06:07:13` (`L335914`) is the pre-shot candidate. `sjmlaeloda999` (3 lines at `06:08:12.280`, `L404265`) is the post-Wasted candidate. No receipt proves which canvas texel is magenta — see §4.
- **Black rectangle / C-arcs (06:07:53–06:08:03 shots) track the sprite flush path, not the shadow pass being broken:** `SfConsensus` leak immediately before/at each shot (`06:07:45.199`, `47.217`, `49.272`, `06:08:03.575`), `SfFlushAddSum cls=deferred forced=179` at `06:08:03.653` (`L394997`), `SpriteQuad tag=flush70CF20 ... col=(0,0,0,255)` at `06:08:11.437` (`L403784`), plus `LegacySync decal_stored drift=2` at `06:07:55.155` (`L385389`). Both paths are active; attribution needs the next-run probe in §7.
- **Hang is terminal-loop, not log rotation:** last `dbglog` line `06:08:13.994` (`L405053`, `PBRBuilding` frame 8666401 / `PBRConst` frame 545); `[HANG]` `06:08:29.213` (`L405054`) says `no heartbeat for 15219 ms` (stop time = 06:08:13.994 exactly). `skygfx_hang_*.txt` ring tail is **empty** (`--- LAST LOG ENTRIES ---` with nothing between). Process survived per orchestrator.
- **Deployed binary is stale vs the current tree.** Build line says `d0886dd+1 (guarded-Im2D VEH pass-through)` (`L4`); repo HEAD is `24d911a` (2026-12-17) and the working tree carries uncommitted/untracked receipt fixes naming this exact log (`src/entities/chars_ambient.cpp:146-157` PedAmbient 2 s budget vs 222,255 lines here; `src/render/treeWind.cpp:478-517` TreeAlphaBind tuple dedupe vs 4,510 lines here, log lines lack the `fmt=` field the new code prints). Rebuild before trusting the next run's volumes.
- **Logging itself is the biggest perf tax visible in this run:** 54.6 MB / 405k lines in 9.3 min ≈ 710 lines/s; `PedAmbient` alone 222,255 lines (54.9%). The 06:04:57 overview screenshot (11 FPS) coincides with the `06:05` volume peak (49,207 lines, 6.7 MB).

## 1. Session, build, config chain

| Field | Value | Evidence |
|---|---|---|
| Session | 2026-12-24 05:58:59 → `[HANG]` 06:08:29.213; pid 7600 | `L2`, `L405054` |
| ASI | 2,861,056 B, mtime 05:48; build `DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)` | `L4`; `ls -l` |
| Log | 54,621,088 B, 405,054 lines; only `[INFO ]` (404,483) + 571 unparsed (`VEH[n]` 380 + `[VEH]` 190 + `[HANG]` 1) | `wc -l`, level scan |
| INI | `E:\games\gtasa_skygfx_plus\skygfx.ini`, 7,890 B, mtime 05:58 (rewritten at launch: `adding any missing keys`, `L38`) | `ini` |
| Preset | `[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1` twice (attach `L22`, init `L718`) | `src/core/presets.cpp:75`, `src/core/presets_table.cpp:67-68` |
| Resolved | `Config: pipeline=0 buildingPipe=3 vehiclePipe=10 colorFilter=8 pipelineOverride=-1 colorFilterEnable=1` | `L26`, `L719` |
| Shaders bound | `variant pipeline=0 bldPipe=3 vehPipe=10 ivBldWant=0 ivBldBound=0 ivVehWant=0 ivVehBound=0 ivBldPair=1 ivVehPair=1 ps2Fx=1 pbrBld=1 pbrVeh=1` | `L302` |
| Grade at boot | `[IVMigrate] key=ivMode value=0 -> ivGradeEnable` (`L27`); `[IVGrade] enable=0 mask=0x7F` (`L729`) | `src/core/main_config.cpp:1745-1755` |
| Grade toggled | `[IVGrade] op=2 ivTone=0 mask=0x7A` / `[IVGradeMask] mask=0x7F effective=0x7A applied=1` at 06:03:16.593 | `L156203`, `L156204` |
| Grade gate | 30 RUN (`06:03:18.662` → `06:08:09.037`), 24 SKIP (`05:59:18.519` → `06:03:08.643`); 30 `[PostFX] DrawIVGrade` receipts, last `06:08:06.797` | `L1181`, `L157239`, `L400933`, `L397655` |
| `diagLevel` | `diagLevel = 1` in `ini:96`; receipts below still fire per-frame (see §5 D3) | `src/core/main_config.cpp:2263` |

Key INI lines that win over the preset: `gamePreset = 12` (`ini:131`), `buildingPipe = PBR` (`ini:72`), `colorFilter = Modern` (`ini:87`), `ivGradeEnable = 0` (`ini:166`), `ivMode = 0` (`ini:168`), `pipeline = PBR` (`ini:208`), `vehiclePipe = Modern` (`ini:308`), `pipelineOverride = -1` (`ini:209`). The first read happened before the missing-key rewrite, so `ivGradeEnable` was absent and the legacy `ivMode=0` migrated (`L27`); the 05:59:08 read sees the explicit key and logs `enable=0` (`L729`). Both routes end at 0 — no contradiction once the INI was rewritten.

## 2. Log volume

### 2.1 Per minute

| Min | Lines | ≈MB | PedAmbient | PBRBuilding | WallDepth | TreeAlphaBind | SfConsensus | LegacySync | StateCoh | PipeState | FlushShieldReapply |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 05:58 | 123 | 0.0 | 0 | 0 | 0 | 0 | 0 | 3 | 0 | 0 | 0 |
| 05:59 | 30,514 | 4.1 | 15,431 | 850 | 34 | 41 | 15 | 33 | 11 | 10 | 10 |
| 06:00 | 50,693 | 6.7 | 18,072 | 4,546 | 1 | 42 | 55 | 0 | 12 | 12 | 28 |
| 06:01 | 32,345 | 4.2 | 13,243 | 4,681 | 32 | 117 | 76 | 6 | 12 | 12 | 28 |
| 06:02 | 36,246 | 4.6 | 15,715 | 5,564 | 20 | 17 | 67 | 2 | 12 | 12 | 8 |
| 06:03 | 38,771 | 5.1 | 21,219 | 4,003 | 247 | 67 | 71 | 4 | 12 | 12 | 6 |
| 06:04 | 37,402 | 5.2 | 21,441 | 2,283 | 1,505 | 19 | 62 | 16 | 12 | 12 | 4 |
| 06:05 | 49,207 | 6.7 | 31,674 | 1,965 | 1,924 | 2,191 | 62 | 23 | 12 | 12 | 4 |
| 06:06 | 46,034 | 6.3 | 24,617 | 2,562 | 2,180 | 1,518 | 68 | 18 | 12 | 12 | 4 |
| 06:07 | 69,734 | 9.8 | 51,097 | 2,135 | 4,578 | 492 | 44 | 18 | 12 | 12 | 8 |
| 06:08 | 13,414 | 1.9 | 9,746 | 300 | 994 | 6 | 7 | 4 | 2 | 2 | 0 |
| **Total** | **405,054** | **54.6** | **222,255** | **28,889** | **11,515** | **4,510** | **527** | **127** | **109** | **108** | **100** |

Peak minute 06:07 (69,734 lines / 9.8 MB). 06:05 and 06:07 are the heavy minutes; the 11 FPS overview screenshot is 06:04:57. Note `legacySync` 16:38 report convention: log timestamps are local wall clock.

### 2.2 Top 40 tags (whole session)

| # | Tag | Lines | # | Tag | Lines |
|---:|---|---:|---:|---|---:|
| 1 | `[PedAmbient]` | 222,255 | 21 | `[SunBasis]` | 530 |
| 2 | `PBRBuilding:` | 28,889 | 22 | `[InteriorSun]` | 530 |
| 3 | `[TACveh]` | 26,943 | 23 | `[PostFX-REPORT]` | 527 |
| 4 | `[VehiclePBR]` | 21,338 | 24 | `[SfConsensus]` | 527 |
| 5 | `[CamSwap]` | 19,257 | 25 | `(plain)` | 479 |
| 6 | `[PBRConst]` | 18,660 | 26 | `[MirrorPass]` | 453 |
| 7 | `[BldDedup]` | 15,615 | 27 | `[VehGlass2]` | 452 |
| 8 | `[WallDepth]` | 11,515 | 28 | `[VehPaint]` | 424 |
| 9 | `[TreeAlphaCfg]` | 8,182 | 29 | `texdb:` | 424 |
| 10 | `[TreeAlphaBind]` | 4,510 | 30 | `[SkyRT]` | 402 |
| 11 | `[VehLight]` | 4,198 | 31 | `[EnvMap]` | 336 |
| 12 | `[WheelSpec]` | 1,920 | 32 | `[FX]` | 327 |
| 13 | `[PBR-Ambient]` | 1,539 | 33 | `Ragdoll poll:` | 293 |
| 14 | `[ShadowState]` | 1,126 | 34 | `[SfFlushAddSum]` | 292 |
| 15 | `[PostFX]` | 739 | 35 | `[CMP2-POST]` | 283 |
| 16 | `[CopPaint]` | 720 | 36 | `[CMP2]` | 283 |
| 17 | `[ZState]` | 643 | 37 | `[SpriteWin]` | 267 |
| 18 | `(unparsed)` | 571 | 38 | `[CoronaBlend]` | 266 |
| 19 | `[PtLightWin]` | 532 | 39 | `[CoronaDepthExit]` | 266 |
| 20 | `[PipeLights]` | 531 | 40 | `[MirrorState]` | 266 |

Below the cut, still cited: `[NeoRender]` 265, `[BldEntity]` 264, `[VEHICLE]` 238, `[Tree]` 237, `[VehBlack]` 236, `[SMAA-DIAG]` 227, `[VehExit]` 212, `[CoronaFlush]` 181, `[BldBlack]` 171, `[BUILDING]` 169, `[FlushDraw3L]`/`[FlushDraw]` 161 each, `[SkinMat]` 152, `[SpriteQuad]` 152, `[TexDbMiss]` 136, `[LegacySync]` 127, `[BldIblSamp]` 125, `[StateCoh]` 109, `[PipeState]` 108, `[FlushShieldReapply]` 100, `[TreeRoll]` 99, `[BldBlackSum]`/`[BldTACRoll]` 106 each, `[WallDepthSum]` 106, `[BldSplatRoll]` 103.

## 3. Key receipt anomalies (requested set)

### 3.1 `SfConsensus` — 527 lines, additive-hold leak

- Span `05:59:37.101` (`L10650`) → `06:08:13.439` (`L404810`), ~every 2 s, all `why=deferred-additive-hold mask=7`:
  - `state=src rw=2 drv=2 dev=5` ×193 (device at SRCALPHA vs additive ONE)
  - `state=dst rw=2 drv=2 dev=6` ×193
  - `state=blend rw=1 drv=1 dev=0` ×111 (device has ALPHABLEND disabled while caches say on) + `rw=1 drv=0 dev=0` remainder
  - `state=src rw=2 drv=2 dev=7` ×30
- Mechanism: `spriteConsensusHoldAdditive()` (`src/render/spriteflush_consensus.cpp:30-47`) deliberately skips device repair while `*(int*)0xC6A158 > 0` (deferred sprite batch pending), so the caches stay additive while the device sits at α-blend/disabled; logged at `src/render/spriteflush_consensus.cpp:464`.
- Companion volume: `[SfFlushAddSum]` 292 lines (`cls=deferred` 88, `cloud` 88, `cloudalpha` 100, `corona` 16). `cls=deferred forced=` climbs through the run to 561/586/600/620/633/650/655/672/681/703/740/**833** per 5 s window; `06:08:03.653 forced=179` (`L394997`) lands between the 06:07:58 and 06:08:02/03 screenshots.
- Only 8 `[SfFlushAddSample]` lines; the last is `06:08:11.437` (`L403787`, `site=flush70CF20 caller=00714019 ... rwTex(128x128 d=32 f=6 ras=08249450 tex=other) vcol=[150,150,150,255]`). `SpriteQuad tag=flush70CF20 ... col=(0,0,0,255)` at `06:08:11.437` (`L403784`) — black-vertex additive sprite batch.
- This is the strongest candidate for the black rectangle and dark arcs in §4: when `blend`/`src`/`dst` skips repair, a deferred batch rasterises with the wrong device blend (black/opaque instead of one/one additive).

### 3.2 `LegacySync` — 127 lines (3 hook installs + 1 latch guard + 123 reconcile receipts)

- Hooks at `05:58:59.555` (`stencil`, `decal_static`, `decal_stored`, `shadowContractEnable=0`); one-shot `latch guard` at `06:01:18.797` (`L91509`): `scoped write 0 -> [0x00C9A4EC] at pass entry (reason: stage-0 worker left latch=1 after the park transition)`.
- Drift sites (`drift` = fixed in every line): `decal_static` 80 (drift 1 ×73, drift 2 ×1, drift 0 ×6), `decal_stored` 26 (drift 2 ×24, drift 1 ×2), `stencil` 17 (drift 1 ×7, drift 2 ×1, drift 3 ×8, drift 4 ×1). Examples: `#1 site=decal_static f=4869 drift=1 fixed=1` (`L1104`), `#85082 site=decal_stored f=55032 drift=2 fixed=2 before blend=0|1|1 src=5|5|5 dst=6|6|6 zw=1|1|0 ... after blend=1|1|1 ... zw=0|0|0` (`L385389`, 06:07:55.155), `#87566 site=decal_stored f=57977 drift=2 fixed=2` (`L403802`, 06:08:11.446).
- `decal_stored` enters with device in `blend=1 src=ONE dst=ONE` while rw/drv think blend off (before `blend=0|0|1 src=2|2|2 dst=2|2|2`), i.e. the decal pass starts in additive state and is reconciled. Whether the reconcile is early/late relative to the shadow-quad draw is not proven by the receipt; see §4 and §7.
- Source owner: `src/render/shadowContract.cpp:2345-2376`, `2538`, `2669-2770`.

### 3.3 `CMP2` / `CMP2-POST` — 283 each

- All pairs at `site=71167F` / `site=711684`; first `05:59:18.488` (`L1107`), last `06:08:13.072` (`L404630`), 283 pairs over 9.3 min. Pre/POST capture shows device `s0=00000000(null)` every sampled frame and `stencil=1 sinfunc=8 sref=0` pre vs `sinfunc=4 sref=1` post (e.g. `05:59:18.488`), which is the PostFX colour-filter bracket. No mismatch flag in these lines; they are the read-only composite probe at `0x71167F`/`0x711684` installed in legacy mode (`src/render/shadowContract.cpp:1621,1845,1863,1918,2964`). 283/9.3 min ≈ one capture pair per drawn colour-filter pass pair (not per render frame).
- Note at `06:00:02.636` etc. `[SfFlushAddSample]` shows the same `flush70CF20` site (`caller=006FB482/0083BA3D`), separate from CMP2.

### 3.4 `StateCoh` 109 · `PipeState` 108 · `FlushShieldReapply` 100

- `StateCoh` (`src/render/pipeline_state.cpp`): 55 `l3 shadow invalidated (world baseline)` (first `05:59:04.762`, `L335`), 54 `alpha-exit restore!=pin` (`vtx=1/0 src=5/5 dst=6/6 ref=0/1|2/2|100/100 fn=5/5 op=1/1`), first `05:59:18.449`, last `06:08:08.489` (`L400143`).
- `PipeState` (`src/render/pipeline_state.cpp`): 54 `L3 drift: state=N want=0xN live=0xN` + 54 `alpha exit drifted pin` (`vtx=1 src=5 dst=6 ref=100|0 fn=5 op=1`); first `05:59:18.446` (`L959`), last `06:08:08.798` (`L400560`).
- `FlushShieldReapply`: 100 lines, 76× `state=zen layer=rw|drv 1->0`, 3× `0->1`, 18× `state=zw layer=rw|drv 0->1`, all `why=dev authority` (`src/render/spriteFlushShield.cpp` / `spriteflush_consensus.cpp`).
- Read together: the alpha-exit pin mismatch is a steady 12/min drumbeat (one per colour-filter frame sample), and `StateCoh`/`PipeState` treat the device as authority. Not fatal by itself; it is the same L3 layer the sprite/decal paths fight over.

### 3.5 `TreeAlphaBind` 4,510 · `TreeAlphaCfg` 8,182

- `TreeAlphaBind` is **not** deduped in the deployed binary: `seville` alone emits 3,670 identical `tex=seville tac=3 profile=0 psBind=1 ref=100` lines; `alleydoor9b` 509; `kb_ivy2_256` 131; `frontyard` 67; `newtreeleaves128` 37; `gragedoorkb2` 19; `rollin` 16; 19 textures total.
- `psBind=0` textures (TreeAlpha_Active false at receipt time): `alleydoor9b` 509, `gragedoorkb2` 19, `vegaspalm01_128` 6, `trunk5` 6, `sm_redwood_bark` 6, `veg_bevtreebase` 5, `ws_garagedoor2_green` 4, `kbtree3_test` 3, `oakbark64` 2, `cunte_roadwideside` 2, `Gen_Log` 2, `treegridtop_law` 1. All `tac=1 profile=0` (TAC_OPAQUE per `src/render/texalpha.h:24-27`).
- `alleydoor9b` burst: 68/83/69 lines in `06:07:06/07/08`, 65+92+102 in `06:07:11–13`, last `06:07:13.996` (`L335914`); `[Tree] pbr tex='alleydoor9b' ... ps=0CF3B1E8 (buildingPBRPS!) hasAlpha=0 ... fn=5 ref=2 tac=1 refDec=always(rwFn=5 rwRef=2)` appears 6 times (`06:04:52.280` `L225168`, `06:07:19.259` `L340744`). An opaque door texture is being routed through the tree-alpha path with the **building** PBR PS and ref 1↔2 (near-everything passes), 9–33 s before the 06:07:46 magenta shot.
- `TreeAlphaCfg` 8,182 = one `c0.x=1.000 c1=(1.000,0.392) c24=(...) bind=1` per tree draw sample; `[TreeRoll]` 99 lines (5 s windows) names visible foliage per window, incl. `gragedoorkb2 ... psBind=0` / `kbtree3_test psBind=0` at `06:08:08.580`, and `veg_bevtreebase psBind=0` at `06:08:12.280` (`L404266`).

### 3.6 `WallDepth` 11,515 (NODEPTH 6,058)

- Top NODEPTH textures: `sandnew_law` 1,689 (of 3,069 total), `gen_chrome` 1,285 (of 1,285 — **100% NODEPTH**), `lampost_16clr` 662/663, `sjmhoodlawn41` 589/1,177, `Was_scrpyd_wall_in_hngr` 585/586, `sanpedock5` 436, `backalley1_LAe` 180, `cos_hiwayout_256` 177, `trafficlight_64` 144.
- `gen_chrome` line shape (`L362306`): `pbr NODEPTH tex='gen_chrome' ps=0CF3B1E8 matA=255 hasAlpha=0 zw(rw=1 drv=1 dev=1) zen(...=1) zf(drv=4 dev=4) atest(dev=1 fn=8 ref=2 | rw fn=8 ref=2) blend(dev=1 src=5 dst=6 | rw vtx=0 src=5 dst=6)`. That is the exact "opaque-wall-runs-blended" case documented at `src/render/buildingPipe.cpp:951-980`: blend ON with `hasAlpha=0` → `noDepth=true` even though ZWRITE/ZENABLE are on. `block2_high` is paired on the same frames with `blend(dev=0 ...)` (normal opaque).
- Time-localised: `block2_high`/`gen_chrome` first `06:07:39.948` (`L362305`/`L362306`), last `06:08:06.090` (`L396876`/`L396877`); 1,281 pairs in 26.14 s ≈ 49 Hz × 2 draws/frame — a walls/fence pair drawn every frame while the camera looks at that spot. `ws_oldpaintedyello` is NODEPTH on the same first frame (`L362304`). `sjmlaeloda999` appears once as 3 lines at `06:08:12.280–.293` (`L404265–L404275`), normal depth/blend.

### 3.7 `PBRConst` 18,660 · `BldDedup` 15,615 · `VehiclePBR` 21,338 · `TACveh` 26,943

- `PBRConst`: `BldPBR frame=.. blocks_uploaded=.. blocks_reused=..` every 600 calls (`src/render/buildingPipe.cpp:2923-2931`); first `05:59:18.825` (`L~900`) with 135 uploaded/1065 reused, last `06:08:13.994` (`L405052`) 9/1191. Plus `VehEnvPBR` (e.g. `06:07:39.958` 55/4272). Steady-state reuse ~1,180–1,200 blocks.
- `BldDedup` (`src/render/bld_receipts.cpp:11`): `bind_skips≈1,300 const_skips≈8,300 tex_skips≈30` per line; 27 lines/s — a per-frame line, the #2 volume source in building draws.
- `VehiclePBR`: 21,338 lines; 2,584 in the 06:07:40–08:13 slice alone; `MESH@frame=...` 8-line blocks per vehicle mesh (glossiness/spec, envIntensity, ambientPS, tex/flags/matCol, surfProps, normalBuf, bits, tcAmb). All `normalBuf=00000000` (no normal buffer) and `tex=00000000` on the first mesh (e.g. 06:07:40.088).
- `TACveh`: 26,943 = 13,245 `cache collision slot=... evict ... -> tex=...` + 13,698 classifications (`tex='...' fmt=... WxH samples=... -> OPAQUE|FADED|CUTOUT`). Collisions are half the lines; cache thrash visible at `06:07:11.876` (`glassbake`), `06:08:06.275` (`vehiclepoldecals128`), `06:08:12.134/.158` (`ambulan92decal128`). `[TACvehSum]` 6 lines: `draws=242041 hits=241849 miss=192 evict=191 unique=256` at window end.

### 3.8 VEH / Renewed120

- Counts: 380 `VEH[n] AV READ eip=5C0FD41D fault=...` lines + 190 `[VEH] code=0xC0000005 addr=0x5C0FD41D op=0(READ)` summaries = 570 lines; 190 events: 110 fault `0x23`, 80 fault `0x29`. First event `06:02:34.946` (`L137203`, `VEH[1]` at `L137190`), last `06:05:55.067` (`L270528`, `VEH[380]` at `L270527`); per-minute 20 / 90 / 80 in 06:02 / 06:04 / 06:05. tid 27680 all.
- Dumps: 233 `skygfx_veh_*.dmp` in the game dir total (~12 MB on disk); **37** in this run's window — `06:02:34–38` (5), `06:04:24–32` (9), `06:04:50–58` (9), `06:05:42–55` (14), 1.9 MB; sizes 121,193 B ×1, 122,629 B ×30, 123,265 B ×2. 190 events vs 37 dumps → dumps are not 1:1 (likely write-throttled; the diag `[VEH]` summary is not).
- Root cause already established: `0x5C0FD41D = Renewed120.asi` base `0x5C0F0000` + `0xD41D`, `mov eax,[eax+0x18]` on a non-cutscene object; fault `0x29` = arg `0x11`, `0x23` = arg `0xB` (`docs/reports/veh-av-renewed-rootcause.md`, `veh-av-dump-parse.md`). Caught by `src/core/diagnostics.cpp:688/811` first-chance handler, non-fatal. Our lane did not re-parse the 37 new dumps (binary base inference from the constant EIP is sufficient).

### 3.9 `[HANG]`

- `[06:08:29.213] [HANG] no heartbeat for 15219 ms (count=29395) pass="" passId=1 hbPassId=1 sinceHb=0 cutscene=0 menu=0` (`L405054`). `06:08:29.213 − 15.219 s = 06:08:13.994` = the exact timestamp of the last dbglog line (`L405053`, `PBRBuilding: frame 8666401 object=1E1084A4 type=1 flags=0x2F`), immediately preceded by `[PBRConst] BldPBR frame=545` (`L405052`) and `[PedAmbient] ... tick=538366`.
- Nothing logged after 06:08:13.994; `skygfx_hang_2026-12-24_060829.dmp` = 407,938 B; `.txt` (178 B) contains the HANG line plus empty `--- LAST LOG ENTRIES ---` / `--- END LOG ENTRIES ---` (ring tail lost; compare `hang-d4-d1-triage.md` where ring lines were expected). `pass=""` — the phase tag was empty at stall.
- Process still alive after `[HANG]` (orchestrator observation); no `FREEZE DETECTED` / `Watchdog` line in the log.

### 3.10 Other live receipts worth naming

| Receipt | Count | Fact | Lines |
|---|---:|---|---|
| `[BldBlack]` | 171 | 48× `pipe=pbr why=mat verdict=material-zero tex='@hite' matCol=0,0,0,255` (plus 6× sphere `@hite`); 10× sphere `sandnew_law` `why=unknown`; `@hite` is a real game texture (fmt 22; `[BldTex] name='@hite'` matCol 150,150,150 at 05:59:18.445, then matCol 0,0,0 at 06:08:07.152) | `L372762`, `L~925`, `L400...` |
| `[VehBlack]` | 236 | 7× `tex='@hite'` (also 6/7/8 per minute) | e.g. 06:07:46.948 |
| `[TexDbMiss]` | 136 | first 32 distinct then 1/5 s; 06:07:40–06:08:13 slice: `ws_dudelogo` (46.959), `ADDWOOD`, `Tafficlights` ×2, `sjmndukwal1`, `roadsback01_LA` (06:08:11.957) → `fallback=faketexinfo` | `L372800`, `L404048` |
| `[PostFX] DrawVelocityBuffer: g_ssaoDepthTex NULL, skipping` | 45 | first 05:59:41.485, last 06:08:12.927 | `L13328`, `L404560` |
| `[SMAA] Pass3 skipped: motion vectors unavailable (velEnable=1 velTex=00000000 produced=0)` | 54 | all run — temporal SMAA never runs; `[SMAAHist] pass3 vel=00000000 prevDepth=00000000` | `L1201`, `L400944` |
| `[VEHICLE] ZWRITE off/desynced on entry ... forcing TRUE for cb` | 238 | per-vehicle-callback state repair; `[BUILDING]` same 43× | e.g. 06:07:46.440 |
| `[StateBlockDesired]` | 62 | e.g. `06:08:08.454 key=DESTBLEND state=20 expected=0x6 desired=0x2 applied=0x2` | `src/render/pipeline_state.cpp:373` |
| `[BldIblSamp] ... wrote=0` | 26 | sampler repair skipped (no-op repair); the `wrote=1` lines are the normal path | 06:08:04.001 |
| `MemPress` | — | priv 65,720K @05:58:59 → 504,852K @06:08:12 (ws 55,628K → 525,796K) — streaming + log buffers; no proof of leak in this window | `L1`, last 06:08:12.859 |

## 4. 06:07:45–06:08:12 slice — magenta wall and shadow polys

### 4.1 Screenshot map (ShareX mtimes, local clock)

| Time | File | Content (orchestrator read) |
|---|---|---|
| 06:01:08 | `gta_sa_UMOqR34Bkb.jpg` | clean LSPD street |
| 06:01:15 | `gta_sa_2hB27bcjUG.jpg` | clean |
| 06:01:18 | `gta_sa_brXNxwsQX6.jpg` | clean |
| 06:03:43 | `gta_sa_Axnowb2YOt.jpg` | CJ street, clean |
| 06:04:57 | `gta_sa_pzS8KiNPHd.jpg` | Willowfield overview, 11 FPS |
| 06:06:13 | `gta_sa_Yh0xRenIOY.jpg` | clean street, peds/vehicles |
| **06:07:46** | `gta_sa_GGQcmhwfT3.jpg` | brown car closeup; upper wall/fence background magenta/pink 2×2 noisy speckle over blue/yellow BADLANDS sign |
| 06:07:53 | `gta_sa_p7nA8LW9eS.jpg` | crash scene; dark rectangle bottom-right + black C-arcs |
| 06:07:58 | `gta_sa_WeG6GmkVlm.jpg` | crash scene |
| 06:08:02 | `gta_sa_GOU8lPLHwV.jpg` | crash scene |
| 06:08:03 | `gta_sa_JqLaGKwWbp.jpg` | crash scene |
| **06:08:10** | `gta_sa_wLwDtH6ilP.jpg` | Wasted screen; large left-wall region magenta/pink noise |

No whiteout / black-wedge / block-grid in any frame.

### 4.2 Receipt timeline in the slice (non-noise lines)

| Time | Line | Receipt / material | Note |
|---|---|---|---|
| 06:07:39.948 | `L362304–306` | `[WallDepth] pbr NODEPTH ws_oldpaintedyello`; `pbr block2_high`; `pbr NODEPTH gen_chrome` | wall pair starts; `ws_oldpaintedyello` NODEPTH on entry |
| 06:07:41.955 | `L365602` | `[TexDbMiss] ws_dudelogo ctx=pbr:no_texinfo -> faketexinfo` | 5 s window; repeats at 06:07:46.959 |
| 06:07:45.199 | — | `[SfConsensus] state=src/dst ... dev=5/6` | 1st leak inside slice |
| 06:07:46.309 | — | `[LegacySync] #83590 decal_static drift=1 fixed=1` | decal pass |
| 06:07:46.440 | — | `[VEHICLE] ZWRITE off/desynced` | veh cb repair |
| 06:07:46.457 | `L372760–762` | `WallDepth block2_high + gen_chrome`; `[BldBlack] pbr @hite material-zero` | **at the shot** |
| 06:07:46.583 | — | **screenshot GGQcmhwfT3** | magenta wall/fence |
| 06:07:46.835 | `L372762` area | `[BldBlack] pipe=pbr why=mat verdict=material-zero tex='@hite'` | `@hite` matCol=0 |
| 06:07:46.959 | `L372800` | `[TexDbMiss] ws_dudelogo pbr:no_texinfo` | **at the shot** |
| 06:07:47.217 / 49.272 | — | `[SfConsensus] src/dst dev=5/6` | every ~2 s |
| 06:07:47.398 | — | `[Tree] pbr tex='planta256' ... ps=0CF3CA20 ... ref=100`; `[TreeAlphaCfg] c24=(0.452,0.417,0.392)` | foliage path normal |
| 06:07:51.954 | — | `[TexDbMiss] ADDWOOD pbr:no_texinfo` | |
| 06:07:53.249 | — | **screenshot p7nA8LW9eS** | crash scene; dark rect bottom-right |
| 06:07:53.518 | — | `[BldSplatRoll]` (sjmhoodlawn41, plaintarmac1, dockwall1, lamppost, LanLODblokwall1, sandnew_law, Upt_Conc, cos_hiwaymid_256) | detail splats on ground materials |
| 06:07:53.768 | — | `[ShadowState] bld_shadow_in/out ... delta zWr 0->1` | shadow pass restores zWr; no mismatch |
| 06:07:55.155 | `L385389` | `[LegacySync] #85082 decal_stored drift=2 fixed=2 ... zw=1|1|0 ... after zw=0|0|0` | decal pass 2 s after shot 1 |
| 06:07:58.049 | — | **screenshot WeG6GmkVlm** | crash scene |
| 06:07:58.953 | — | `[BldBlack] pbr @hite material-zero` | |
| 06:07:59.771 | — | `[ShadowState] bld_shadow_in ... rw(cull=1 ...)` → out `delta` (cull) | shadow state |
| 06:08:02.118 | — | **screenshot GOU8lPLHwV** | crash scene; C-arcs |
| 06:08:03.575 | — | `[SfConsensus] src/dst dev=5/6` | 0.2 s after shot |
| 06:08:03.653 | `L394997` | `[SfFlushAddSum] cls=deferred forced=179 already=0 fail=0` | deferred additive spikes |
| 06:08:03.751 | — | **screenshot JqLaGKwWbp** | crash scene |
| 06:08:04.765 | — | `WallDepth stormdrain2_nt` etc (964 draws in this minute) | |
| 06:08:05.489 | — | `[LegacySync] #86707 decal_static drift=1 fixed=1` | |
| 06:08:06.090 | `L396876–877` | last `block2_high`/`gen_chrome` pair | wall pair stops (camera leaves / Wasted switch) |
| 06:08:07.152 | — | `[BldTex] name='@hite' fmt=22 matCol=0,0,0,255` + `[BldBlack] sphere @hite material-zero` | |
| 06:08:10.387 | — | **screenshot wLwDtH6ilP (Wasted)** | left-wall magenta |
| 06:08:11.436 | — | Ragdoll: all 5 remaining peds `gone/recycled, deactivating` | death/wasted moment |
| 06:08:11.437 | `L403784–787` | `SpriteQuad tag=flush70CF20 col=(0,0,0,255)`; `SfConsensus src dev=7`; `SfFlushAddSum cloud forced=50`; `SfFlushAddSample n=8/8 flush70CF20 rwTex fmt=6 ras=08249450 tex=other vcol=[150,150,150]` | additive sprite batch |
| 06:08:11.446 | `L403802` | `[LegacySync] #87565 decal_static drift=1`; **`#87566 decal_stored drift=2 fixed=2`** | decals after Wasted |
| 06:08:11.957 | `L404048` | `[TexDbMiss] roadsback01_LA pbr:no_texinfo` | |
| 06:08:12.280–293 | `L404264–275` | `WallDepth NODEPTH ws_rooftarmac...`, **`pbr tex='sjmlaeloda999'` ×3**, `TreeAlphaBind veg_bevtreebase psBind=0` | post-Wasted wall draws |
| 06:08:13.994 | `L405053` | last dbglog line (`PBRBuilding`) | 15.219 s before `[HANG]` |

### 4.3 Candidate → material/receipt/path, ranked

| Candidate | Receipts / path | Fit to the two magenta frames |
|---|---|---|
| **A. `gen_chrome` wall/fence, building PBR path, NODEPTH** | `WallDepth` 100% NODEPTH, 1,285 draws `06:07:39.948–06:08:06.090` (`L362306`); paired `block2_high`; `ps=0CF3B1E8` = `buildingPBRPS` (`L292`); `blend dev=1 src=5 dst=6` with `hasAlpha=0`; `BldTACRoll` lists `gen_chrome tac=1 matA=255 alphaCarrying=0 forceALWAYS=1` | **High for 06:07:46** — the only wall/fence material whose life matches the shot window; its state is already flagged pathological by our own receipt (`noDepth` from opaque-runs-blended). NODEPTH explains halo-over-wall; it does not by itself explain magenta, which needs the sampled texture/PS to be bad. |
| **B. `ws_dudelogo` TexDbMiss `pbr:no_texinfo`** | `TexDbMiss` at `06:07:41.955` and **`06:07:46.959`** (`L372800`), 0.38 s after the shot; fallback = shared `faketexinfo` | **Medium-high for 06:07:46** — the only texdb miss named at the shot instant and a sign/logo-class name near the BADLANDS-sign area. TexDbMiss only substitutes TexInfo (surface/detail metadata), not the texture, so it explains wrong material/splat treatment, not a missing-texture magenta; magenta still needs a sampler/PS/mip explanation. |
| **C. `@hite` matCol 0,0,0 `material-zero`** | `BldBlack pbr @hite` repeatedly at 06:07:45–06:08:11 (`L372762` 06:07:46.835; `BldTex @hite matCol=0,0,0` 06:08:07.152); `VehBlack @hite` 7× | **Medium** for a black/blank surface (or the dark rectangle); not a magenta source by itself — a zero-material draw is black, matching the 06:07-06:08 black polygon better than magenta. |
| **D. `alleydoor9b` tree-alpha path** | `TreeAlphaBind tex=alleydoor9b tac=1 profile=0 psBind=0 ref=1↔2` ×509, burst 06:07:06–06:07:13 (`L335914`); `[Tree] pbr ... ps=0CF3B1E8 ... hasAlpha=0 fn=5 ref=2` at 06:04:52/06:07:19 (`L340744`) | **Medium** for 06:07:46 — temporally the nearest anomalous material (33 s earlier, while approaching), and a door texture routed through the tree-cutout receipt with `psBind=0`, building PS and ref 1/2 is exactly the kind of mismatch that can alias into a noisy speckle; no receipt during 06:07:45–47 names it, so it would need the camera to still show that surface. |
| **E. `sjmlaeloda999` wall** | `WallDepth pbr` ×3 at `06:08:12.280–.293` (`L404265–275`), normal state (blend 0, depth on), `ps=buildingPBRPS`; no BldTex/TexDbMiss line | **Medium for 06:08:10 Wasted** — only new wall material in the death-cam window, drawn 1.9 s after the shot; first-sight receipt means no texinfo/format proof was logged. |
| **F. Sprite/deferred-additive leak (black polys)** | `SfConsensus` leak at 06:07:45.199, 47.217, 49.272, 06:08:03.575, 05.578, 11.437, 13.439; `SfFlushAddSum deferred forced=179` (06:08:03.653) / 833 peak; `SpriteQuad flush70CF20 col=(0,0,0,255)` (06:08:11.437); `SfFlushAddSample` flush70CF20 `rwTex fmt=6` | **High for the black rectangle / dark arcs** — wrong device blend during deferred additive batches (dev blend=0 or src/dst=5/6 while caches expect 2/2) draws additive sprites with α-blend or no blend; a quadruple with vertex colour black then lands as a solid dark polygon/arc. Fits 06:07:53–06:08:03 frames and the 06:08:11 Wasted frame. |
| **G. `LegacySync` decal drift (shadow decals)** | `#83590 decal_static` (06:07:46.309), `#85082 decal_stored drift=2` (06:07:55.155), `#86707 decal_static` (06:08:05.489), `#87025` (06:08:07.486), `#87565/87566` (06:08:11.446); `decal_stored` enters with device `src=ONE dst=ONE` | **Medium** — the shadow-decal access path is demonstrably entering with additive device state and being reconciled; the C-shaped arcs on the sidewalk are shadow-decal-shaped. Reconcile receipts are `fixed=`, so we have no proof the fix is late relative to the decal draw; pair with F in the morning probe. |
| **H. IV-grade / colour filter** | `DrawIVGrade` running `06:03:18–06:08:09`; `ColourFilter_Modern` grading normal; no NaN receipts | **Low** — magenta is a texture/state colour, not a grade artefact; grade toggling did not change clean frames at 06:03:43/06:06:13. Keep as control when A/B/E are tested. |

**What the slice does not prove:** none of the magenta-frame receipts records a D3D9 texture pointer or sampled pixel. `[WallDepth]` intentionally prints only state, `[BldPbrTexRoll]` is an 8-slot ring that no longer holds `gen_chrome` by 06:07:44 (it lists `des_reftower1`, `black64`, `des_pylon1`, `sanpedock7`, `BLOCK`, `chromepipe2_64HV`, `des_refpipes`), and the one-shot `[BldPbrTex]` cap was spent at startup. Next-run probe (§7) closes this.

## 5. Ranked actionable defects (owner + suggested lane scope)

| # | Defect | Evidence | Owner files | Suggested lane scope | Severity |
|---:|---|---|---|---|---|
| 1 | **Deferred-additive sprite hold leaves device in α-blend/blend-off while caches stay additive** → black/dark additive quads and arcs | `SfConsensus` 527 (`L10650`, `L404810`), `SfFlushAddSum deferred forced` up to 833, `SpriteQuad col=(0,0,0,255)` (`L403784`), screenshots 06:07:53–06:08:03 | `src/render/spriteflush_consensus.cpp:30-47,176-180,464`, `src/render/spriteFlushShield.cpp` | Sprite-flush lane: either force additive state on the held batch's draw instead of skipping repair, or cancel the deferred batch when hold triggers; add a receipt at the batch draw (not just 2 s throttle) | High (visual) |
| 2 | **Hang at 06:08:13.994 in building/IBL/PBR frame; watchdog ring tail empty** | `L405053` then `L405054` `no heartbeat 15219 ms`; `.txt` empty `LAST LOG ENTRIES`; `skygfx_hang_2026-12-24_060829.dmp` 407,938 B | `src/core/crashhandler.cpp:642-762,861`, `src/core/diagnostics.cpp:867`, last path `src/render/buildingPipe.cpp` | Hang lane: parse the new hang dump (stuck state/stack), fix ring-tail snapshot (empty despite 405k lines), decide whether hang follows Wasted/death transition (peds deactivated 06:08:11.436) or the pending `@hite`/IBL path | High (stability) |
| 3 | **Magenta wall: `gen_chrome` opaque-blended NODEPTH + `ws_dudelogo` texdb miss + first-sight wall `sjmlaeloda999`** | §4: `L362306`, `L372800`, `L372762`, `L404265`; `WallDepth` NODEPTH 6,058/11,515 (gen_chrome 1,285/1,285) | `src/render/buildingPipe.cpp:951-1145` (receipt), material state in `src/render/bld_material.cpp`; `src/extras/texdb_detail.cpp`, `texdb_lookup.cpp` | Building-material lane: probe `gen_chrome`/`block2_high` draw state (why opaque wall runs blended), inventory `ws_dudelogo`/`sjmlaeloda999` texdb entries and D3D format; capture full sampled tuple for the first 5 s around a repro, not just the 8-slot ring | High (visual) |
| 4 | **Decal/shadow state drift: `decal_stored` enters additive with device blend on; alpha-exit pin mismatch every output frame** | `LegacySync` 123 reconcile, `decal_stored drift=2` 24 (`L385389`, `L403802`); `StateCoh` 54 alpha-exit (`L400143`); `PipeState` 54 pin drift (`L400560`) | `src/render/shadowContract.cpp:2345-2376,2538,2669-2770`, `src/render/pipeline_state.cpp` | State-core lane: trace `decal_stored` entry from previous pass (who leaves `src=ONE dst=ONE`), verify reconcile timing vs decal draw, and make L3 alpha-exit pin repair instead of receipt-only | High (visual) |
| 5 | **Preset/INI dual authority silently drops IV pipe + grade** | `[Preset] IV PC(12)` (`L22`) vs `Config pipeline=0 bp=3 vp=10 cf=8` (`L26`); `PipeShaders ivVehBound=0` (`L302`); `[IVMigrate]` (`L27`) | `src/core/main_config.cpp:1015-1105,1240-1285,1745-1755`, `src/core/presets.cpp:75`, `src/core/presets_table.cpp:67-68` | Config lane: emit one explicit conflict receipt per overridden preset field (`preset bp=2 overridden by INI buildingPipe=PBR`), and decide whether `gamePreset=12` should warn when explicit PBR keys negate it | Medium (config clarity; not a crash) |
| 6 | **Log volume is self-inflicted: per-frame receipts ignore `diagLevel=1`** — 54.6 MB / 405k lines / 9.3 min; `PedAmbient` 54.9% | `PedAmbient` 222,255; `BldDedup` 15,615; `PBRConst` 18,660; `PBRBuilding` 28,889; `TACveh` 26,943; `VehiclePBR` 21,338; `TreeAlphaBind` 4,510 (undeduped — 3,670 identical `seville`); `WallDepth` 11,515; peak 06:07 69,734 lines/9.8 MB | `src/entities/chars_ambient.cpp:142-157` (working tree already has 2 s budget fix, untracked), `src/render/treeWind.cpp:478-517` (untracked rewrite with tuple history + `fmt`), `src/core/main_config.cpp:2263`; per-frame callers `src/render/bld_receipts.cpp:11`, `src/render/buildingPipe.cpp:2923-2931,3532`, `src/render/vehiclePipe.cpp:3726`, `src/render/vehicle_state.cpp:704` | Perf/docs lane: rebuild from current tree, verify volume drops (PedAmbient → ≤300/10 min, TreeAlphaBind → ≤~100+summaries); gate remaining per-frame lines on `diagLevel>=1` or 1/5 s summary; add a log-bytes/min budget receipt | Medium (perf + diagnosis) |
| 7 | **Stale deployed binary vs working tree (`d0886dd+1` vs `24d911a` + untracked receipt rewrites)** | `L4`; `git log`: HEAD `24d911a` 2026-12-17; `chars_ambient.cpp`/`treeWind.cpp`/`spriteflush_consensus.cpp` untracked, `buildingPipe.cpp` +3764/−583 | `tools/fast_build.py`, build/deploy; git tree | Build lane: rebuild + deploy from current tree before the morning probe; stamp git describe + dirty flag in the `skygfx build` line (`src/core/main.cpp:551-552`) so a stale binary is obvious | Medium (process) |
| 8 | **VEH first-chance AV storm from Renewed120 (190 events / 380+190 lines / 37 dumps)** | §3.8; root cause in `docs/reports/veh-av-renewed-rootcause.md` | external `Renewed120.asi`; bridge `src/core/diagnostics.cpp:688,811`, `src/core/crashhandler.cpp:1098` | External/containment lane: do not chase as skygfx; either disable Renewed's cutscene-object hook or add a dump-rate cap; archive/delete the 233 `skygfx_veh_*.dmp` (12 MB) after one sample is parsed | Low–Medium (noise/disk) |
| 9 | **SMAA temporal off all run (Pass3 skipped 54×, velocity print NULL 45×), `motion vectors unavailable`** | `L1201`, `L400944`; `[PostFX] DrawVelocityBuffer: g_ssaoDepthTex NULL` (`L13328`) | `src/render/postfx_smaa_pass.cpp`, `src/render/postfx_temporal.cpp` | PostFX lane: wire velocity buffer or suppress the `velEnable` path; `SSAO=0` in `PostFX-REPORT` means `g_ssaoDepthTex` is always NULL in this config, so motion blur/SMAA temporal are silently off | Medium (feature silently off) |
| 10 | **`ZWRITE off/desynced` forced on entry for every vehicle (238) and building (43) callback** | `06:07:46.440`, counts §3.10 | `src/render/vehiclePipe.cpp`, `src/render/buildingPipe.cpp` (entry guard), `src/render/zstate.cpp` | State-core lane: find who leaves ZWRITE off before VehSwitch/BuildingSwitch; this is the same class as `[ZState] restore why=veh_glass` (212) | Medium (state hygiene) |
| 11 | **Tree-alpha path handles opaque non-foliage textures (`alleydoor9b`, `gragedoorkb2`, `ws_garagedoor2_green`, `veg_bevtreebase`) with `psBind=0` and ref 1/2** | §3.5; `TreeRoll ... psBind=0`, `TreeAlphaBind psBind=0` 575 lines total | `src/render/treeWind.cpp:478-620`, `src/render/texalpha.cpp:20-27` | Vegetation lane: check why opaque door textures enter the tree-alpha callback (model grouping vs TAC class) and whether `psBind=0` draws fall back to buildingPBRPS with the tree ref bracket | Medium (visual candidate) |
| 12 | **BldBlack `@hite` material-zero draws (48 pbr + 6 sphere) and `VehBlack @hite`** | §3.10; `L372762`, `06:08:07.152 BldTex @hite matCol=0` | `src/render/bld_material.cpp:620-630`, `src/render/bld_receipts.cpp:819-1121`, `src/render/vehiclePipe.cpp` | Materials lane: confirm `@hite` is the game's white placeholder and whether matCol=0 comes from the source model (legit black mesh) or a material override leak | Low (probable legit model) |

## 6. Owner map (receipt → source)

| Receipt / tag | Primary owner | Secondary |
|---|---|---|
| `[Preset] applied`, `IVMigrate` | `src/core/presets.cpp:75`, `src/core/main_config.cpp:1745-1755` | `src/core/presets_table.cpp:67-68`, `skygfx.ini` |
| `Config: pipeline=...` | `src/core/main_config.cpp:1723` | `:1015-1105`, `:1240-1285` |
| `PipeShaders` | `src/render/pipeline_shaders.cpp:560` | `src/render/pipelinecommon.cpp` (variant selection) |
| `[IVGrade]`, `[IVGradeMask]`, `[PostFX] DrawIVGrade`, `IVGrade GATE` | `src/render/postfx_ivgrade_draw.cpp:109-139`, `src/render/postfx_colourfilter_switch.cpp:499` | `src/core/menu_presets.cpp`, `src/render/postfx_ivgrade.cpp` |
| `[SfConsensus]`, `[SfFlushAddSum]`, `[SfFlushAddSample]`, `[SpriteQuad]`, `[FlushShieldReapply]` | `src/render/spriteflush_consensus.cpp`, `src/render/spriteFlushShield.cpp:762-965,1293` | `src/core/main_lights.cpp` (SpriteQuad) |
| `[LegacySync]` (hooks, latch guard, reconcile), shadow decals | `src/render/shadowContract.cpp:2345-2376,2538,2669-2770` | `src/render/bld_shadow.cpp` |
| `[StateCoh]`, `[PipeState]`, `[StateBlockDesired]` | `src/render/pipeline_state.cpp:373,437` | `src/render/zstate.cpp` |
| `[WallDepth]`, `[BldDedup]`, `[BldBlack]`, `[BldTex]`, `[BldEntity]`, `[TexDbMiss]`, `[BldSplatRoll]`, `[BldPbrTexRoll]` | `src/render/buildingPipe.cpp:951-1145,1647,2056,2426,3532,4401`, `src/render/bld_receipts.cpp:11,819-1121,1280-1330` | `src/render/bld_material.cpp:620-630`, `src/extras/texdb_detail.cpp`, `src/extras/texdb_lookup.cpp` |
| `[CMP2]`, `[CMP2-POST]` | `src/render/shadowContract.cpp:1621,1845,1863,1918,2964` | `src/render/spriteflush_consensus.cpp` (shares file-level constants) |
| `[PBRConst]`, `VehEnvPBR` | `src/render/buildingPipe.cpp:2923-2931`, `src/render/vehicle_state.cpp:704` | — |
| `[VehiclePBR]`, `[VehBlack]`, `[WheelSpec]`, `[VehGlass2]`, `[VehPaint]` | `src/render/vehiclePipe.cpp:3726-3730`, `src/render/vehicle_state.cpp`, `src/render/vehicle_glass.cpp` | — |
| `[TACveh]`, `[TacClass]`, `TreeAlphaBind` TAC fields | `src/render/texalpha.cpp`/`texalpha.h:20-27`, `src/render/vehicle_state.cpp` (collision/cache) | — |
| `[TreeAlphaBind]`, `[TreeAlphaCfg]`, `[Tree]`, `[TreeRoll]` | `src/render/treeWind.cpp:305-340,478-620` | — |
| `[HANG]`, `[VEH]`, `VEH[n]`, `skygfx_*` dumps | `src/core/crashhandler.cpp:212,642-762,861,1098`, `src/core/diagnostics.cpp:688,811,867` | `src/core/main.cpp:551-552` |
| `[SMAA] Pass3 skipped`, `DrawVelocityBuffer ... NULL` | `src/render/postfx_smaa_pass.cpp`, `src/render/postfx_temporal.cpp` | `src/render/postfx_smaa_init.cpp` |
| `[ZState]` | `src/render/zstate.cpp` | — |
| `[PostFX-REPORT]`, `PostFX` | `src/render/postfx_receipts.cpp`, `src/render/postfx.cpp` | — |
| `[PedAmbient]` | `src/entities/chars_ambient.cpp:142-157` (untracked rewrite in working tree) | — |
| `[CoronaFlush]`, `[CoronaBlend]` | `src/render/coronaShield.cpp` | — |

## 7. Morning probe checklist (append)

1. **Rebuild + deploy first, and stamp provenance.** Run `python tools/fast_build.py --rebuild --shaders` (or at least `--fastest`), confirm `skygfx.asi` mtime/size changes, and check the new `skygfx build` line (`src/core/main.cpp:551-552`) shows `24d911a`/dirty instead of `d0886dd+1`. Without this, items 5–6 cannot be re-measured.
2. **Verify the volume fixes in the tree actually fire.** Expect `[PedAmbient]` ≤ 1 line/2 s (or `[PedAmbientSum]`), `[TreeAlphaBind]` deduped with `fmt=` field and `summary win_ms=10000`, and log growth well under ~10 MB / 10 min. If `seville` still emits 3,670 identical lines, the tree's `treeWind.cpp` is not in the build.
3. **Capture clean magenta repro (A/B/C/D/E).** Same spot/time as 06:07:46, 1080p, screenshots at t, t+0.5 s. Before the shot, raise the `[BldPbrTexRoll]` ring to ≥16 or add a one-shot receipt for `gen_chrome`, `block2_high`, `ws_dudelogo`, `sjmlaeloda999` (name, fmt, D3D pointer, texinfo source, sampler, PS). Toggle one variable per run: (a) baseline, (b) `detailMaps=0` split test if `ws_dudelogo` is the face, (c) tree-alpha off / `alleydoor9b` forced building path for the alley door, (d) IV grade off (`ivGradeEnable=0`) as control.
4. **Shadow/black-poly repro (F/G).** At the crash scene (06:07:53–06:08:03): capture `[SfConsensus]`/`[SfFlushAddSum]`/`[SfFlushAddSample]`/`[SpriteQuad]` and `[LegacySync] decal_static/decal_stored` with timestamps around frame. Also run once with `spriteConsensusHoldAdditive` recording every held batch (or disabling the hold) to prove the black rectangle; run once with `shadowDecalPass=0` (`ini:42`) to isolate `decal_stored`.
5. **Hang repro.** Repeat Wasted transition at the same location; save `skygfx_hang_*.dmp` + `.txt` immediately (do not overwrite), check whether `.txt` ring tail is still empty, and check `tasklist`/process liveness before killing. Note the hang stop time equals last dbglog timestamp — compare against `hang-d4-d1-triage.md` dump states (`NtReadFile`, WER wait, etc.). If the hang reproduces only after Wasted, record `cutscene/menu/passId/sinceHb` fields (`L405054`) and the last `PBRBuilding` frame.
6. **VEH storm confirmation.** Verify `Renewed120.asi` is still loaded and its base is `0x5C0F0000` for that run (EIP `0x5C0FD41D`); do not attach it to skygfx. Cap/disable the `skygfx_veh_` dump write rate (37 dumps for 190 events) and clean old dumps (233 files, 12 MB) after keeping one sample.
7. **Preset/INI conflict test.** Run A: `gamePreset=12` with `buildingPipe/vehiclePipe/colorFilter/pipeline` keys removed → expect bp=2/vp=9/cf=7 and `PipeShaders ivVehBound=1`; Run B: current INI → expect the conflict receipt proposed in §5 row 5 and `ivVehBound=0`. Record both `Config:` and `PipeShaders` lines.
8. **SMAA/motion vector check.** Confirm `SSAO=0` is intended for this preset; if not, `g_ssaoDepthTex` stays NULL and `Pass3 skipped` repeats every frame (`L1201`). Capture one run with SSAO enabled to see whether velocity/SMAA temporal recovers.
9. **Log hygiene during probes.** Keep `diagLevel=1`; if volume still dominates the frame budget (06:04:57 shot at 11 FPS), re-run overview at `diagLevel=2` or with per-frame tags suppressed to separate render cost from log cost.

---

## References (log line anchors)

- Session/build/config: `L2`, `L4`, `L22`, `L26–27`, `L38`, `L302`, `L718–719`, `L729`
- Grade: `L1181`, `L156203–156206`, `L157239`, `L161524`, `L397655`, `L400933`
- Volume peaks: 06:07 minute `L~330000–405053`; 06:05 minute `L~240000–300000`
- Slice: `L362304–362306`, `L365602`, `L372760–372762`, `L372800`, `L385389`, `L394997`, `L396876–396877`, `L400143`, `L400560`, `L403784–403802`, `L404048`, `L404265–404275`, `L405053`
- VEH: `L137190`, `L137203`, `L270527–270528`
- Hang: `L405054`, `skygfx_hang_2026-12-24_060829.txt`, `.dmp`

Fix type: docs | Duration: 06:10:38-06:16:30 UTC | Files: docs/reports/run-0608-triage.md
