# Next lanes - standing work queue (orchestrator read at every compression)

## State @ 2026-12-26 00:10 UTC (late landings 2026-12-25 23:00 – 2026-12-26 00:10 UTC; ASI 2,756,608 B @ 2026-12-26 00:02:30 UTC)

**Deployed ASI** `E:/games/gtasa_skygfx_plus/skygfx.asi` = **2,756,608 bytes,
mtime 2026-12-26 00:02:30 UTC** (stat by this lane; was 2,739,712 @ 23:37:32Z;
final reconcile pending the native-menu U6/U8 lane). **Runtime UNVERIFIED** —
no boot recorded in this slice. Numbered board rows unchanged (**111 rows /
46 done / 65 open**); no id renumbered or deleted. Recorded here + MASTER-TODO
§3 fold-in 2026-12-26 00:10 UTC + ledger D51.

Landed 2026-12-25 23:00 – 2026-12-26 00:10 UTC (tree greps, 00:0x UTC):

- **Foliage chroma / speckle fix** — `texAlphaVerdict` restores `TAC_FADED` for
  genuinely soft-alpha textures (binary masks ≤2 % fringe stay `CUTOUT`);
  TreeAlpha bind gate is now **per material** (`[TreeAlphaBind] … psBind=1`,
  `treeWind.cpp:501,719,724,831`); `docs/reports/foliage-chroma-speckle-fix.md`.
- **Preset row 14 `doglare` 1 → 0** — additive `CVehicle::DoSunGlare`
  (`zen=0`) was the clipped yellow core + magenta fringe; IV PC index 12 intact
  (`presets_table.cpp` row 14 comment; `foliage-chroma-speckle-fix.md` §0.2).
- **CAR_GTAIV vehicle on modern EnvPBR** — `case CAR_GTAIV` →
  `CustomPipeRenderCB_EnvPBR` + PS2 fallback (`vehiclePipe.cpp:4830,4839,4843`);
  `[VehRefl] envBound=1` (`:4061`), `[VehGlassRefl] glass=1 envBound=1`
  (`:3102`), `[VehAmbient]`/`[VehSun]` (`vehicle_specular.cpp:249,389`).
- **HeightFog analytic + night floor** — `[HeightFog] depth src=none`
  (`postfx_atmos.cpp:67`), `maxFog` 0.15; `[Tonemap] night floor SKIP`
  (`postfx_colourfilter_modern.cpp:506`) for interior/cutscene/`sceneLuma<=0`.
- **Cutscene light dirty flag + residuals** — `[PedLight] … rw=1 … saved=… out=…`
  (`chars_ambient.cpp:403`); `ambOverridden` set before `chars_PedAmbientEnter`
  + SEH fence (`cutscene-light-residuals.md`).
- **Shadow decal min-state** — `[DecalFix]` (`shadowContract.cpp:2861`) +
  `[DecalState]` read-only pass-entry snapshot (`:2612,2693`); class-B blobs =
  three-layer state desync (`shadow-art-director-pass.md`).
- **Water art pass** — `[Water] depthValid=1 src=prepass` (`waterPipe.cpp:397`),
  `[WaterDraw] vp/dsrc`; caveat: `depthValid=1` is the quarter-res prepass alias
  (PBR meshes only = partial coverage) (`water-art-director-pass.md`).
- **R17/R19/R20 wired** — `race_progress/rewards/gate` in
  `build/skygfx.vcxproj:187-200,325-338` + `Race_InstallHooks`/`Race_Shutdown`/
  `RaceCore_FinishRace` (`race_core.cpp:64-132`, `race_gate.cpp:159,172`).
- **MCLA R27 remap tool** — `tools/race/remap_routes.py`, 103 races →
  `race_pack_sa` (208 files), `placed=false`; blockers `class_mask_empty=103`,
  no district placement, 64 caps (mcla-R27-remap.md).
- **Cleanups**: `leak-audit-state-core.md` (state_txn F1 + pipeline_state
  guards), `sprite-flush-residual.md` (`FlushDraw blend=0/zen=0` = pre-repair
  snapshots), `log-flood-residual-pass.md` (change-gated + 60 s heartbeat),
  `hardening-main-cpp.md` H1-H6 (`diag_shutdown` on detach, RW-teardown skip on
  `lpReserved`, log-path/read guards, `s_detachDone` latch).

Pending / next: **native menu U6/U8 lane in flight** (final ASI reconcile);
MCLA R27 blockers (`class_mask_empty`, district placement, 64 caps, axis sign);
docs sync; race R07/R08/R09/R10/R11/W12; expansion X1+; user runtime verify of
cutscene/whiteout, foliage, water prepass caveat, `[Race]` progress/reward/gate,
preset-14 visuals (morning probe checklist §7 greps).

## State @ 2026-12-25 23:40 UTC (cleanup + preset/reflection/atmosphere wave; ASI 2,739,712 B @ 23:37:32 UTC)

**Deployed ASI** `E:/games/gtasa_skygfx_plus/skygfx.asi` = **2,739,712 bytes,
mtime 2026-12-25 23:37:32 UTC** (stat 23:47Z; ragdoll-removal build was
2,728,448 @ 21:45:17Z). **Runtime UNVERIFIED** — no boot recorded this wave.
Numbered board rows unchanged: **111 rows / 46 done / 65 open**; the wave is
recorded here + MASTER-TODO §3 fold-in 23:40 UTC + §8 D50.

Landed 2026-12-25 ~20:50–23:40 UTC (tree greps 23:45–23:47 UTC):

- **Ped ragdoll + Bullet removed** — `src/entities/ragdoll.cpp/.h`,
  `src/extras/ragdoll_death.cpp/.h`, `src/extras/dismember.cpp/.h` deleted;
  Bullet include dirs + TUs removed from `build/skygfx.vcxproj`; `ragdollEnable`
  config/menu/preset surface removed; `grep -rn 'ragdoll\|Ragdoll\|Bullet' src/`
  = 0; `third_party/bullet/` kept on disk (`ped-ragdoll-bullet-removal.md`).
- **Maximum (Default) preset row 14** — bp=PBR vp=CAR_MODERN cf=Modern grade=1,
  vcsTrails=0, detailMaps/stochastic/doglare/neoWaterDrops owned; default when
  `gamePreset` absent (`main_config.cpp:1508-1525`; cite was stale `:1452-1455` —
  verified 2026-12-26); IV PC row 12 kept
  (`presets_table.cpp:17,92-115`; `default-maxed-preset.md`).
- **IV vehicle → modern PBR** — `case CAR_GTAIV` calls `CustomPipeRenderCB_EnvPBR`
  with PS2 fallback (`vehiclePipe.cpp:4830,4839`; `vehicle-reflections-iv-fix.md`).
- **Reflection/glass polish + lighting consistency** — `[VehRefl]` envBound
  capture artifact fixed (`vehiclePipe.cpp:4061`), `Glass_Vehicle` +
  `VehiclePBR_Modern` clearcoat/window/sun glint, `[VehGlassRefl]`
  (`vehiclePipe.cpp:3102`), `[VehAmbient]` (`vehicle_specular.cpp:389`)
  (`vehicle-reflections-polish.md`, `vehicle-lighting-consistency.md`).
- **HeightFog analytic rewrite** — depth-independent ray/horizon fog, maxFog
  15 % (`HeightFog.hlsl:108`), `[HeightFog] depth src=none` receipt
  (`postfx_atmos.cpp:67,107`), interior skip (`:153`), prepass gate
  `QuarterDepth_ConfigOn` includes `heightFogEnable` (`depthPrepass.cpp:458-460`)
  (`heightfog-mosaic-fix.md` supersedes `distance-fog-implementation.md`).
- **Washout fixes** — `[Tonemap] night floor SKIP` (`postfx_colourfilter_modern.cpp:506`);
  interior fog skip above.
- **Cutscene whiteout + light dirty flag** — `chars_ambient.cpp` `RpLightSetColor`
  wrapper (`:22,398-403` `rw=1`, `saved==out` proves no raise), default-pipe
  `ctx=cutscene-default` (`main_ped.cpp:524`) (`cutscene-whiteout-lightfix.md`).
- **Shadow decal min-state** — `[DecalFix]` (`shadowContract.cpp:2813`).
- **Menu parity audit + polish** — 30 sections, 7 tabs, 7 tools, native dynamic
  counts, skin gate in changed list + INI keys pane
  (`menu-parity-audit.md`); registry re-scan 23:47Z = **356 rows / 315 unique
  keys** (report's 166/152 is stale).
- **R23 Race & World** section idx 29 (`menu_sections.cpp:187`;
  `menu-R23-race-world-section.md`).
- **Radar indoor map hook** — `CRadar::DrawMap` detour + `[UISkin] radar` receipts
  (`radar_hooks.cpp:166,356`; `radar-map-fix.md`).
- **Water high-altitude fallback + `[WaterDraw]`** (`waterPipe.cpp:621`;
  `water-high-altitude-fix.md`).
- **Race/world landings**: R13 AI, R14 rubberband, R15 ranking, R26 import tool,
  R28 route packs, X0 expansion ABI, W13 texture tool + asset legal.

Pending / next: foliage chroma speckle; MiMo water art pass; MiMo shadow art
pass; 8 paid lanes + 2 angels in flight; R17/R19/R20 wiring (R17 + R20 TUs
exist unwired, no R19 report); race R07/R08/R09/R10/R11; expansion X1+; W12
polish tracker; ped gray / vehicle-reflection visual verify on the next run.

## State @ 2026-12-25 ~19:25 UTC (native-menu V-wave V1–V12 complete static + race/world P0/P1/P2 landed)

**Native-menu V-wave DONE (static/build) through V12**: V1–V9-fix landed the
GTA VI-look Style Spec v1 skin (tokens/helpers, rows/bar/rail/truncation, shell
chrome, markers/armed/copy, motion clocks 140/120/90 ms, `vi-night` backdrop,
V9 D1/D2/D5 fixed, D3 accepted, D4 skipped); V10 (P4 icons/font) **deferred by
decision**; V11 acceptance + V12 closeout docs written
(`docs/reports/native-menu-v12-closeout.md`, `native-menu-v11-acceptance.md`).
**Race/world P0/P1/P2 landed** in the same tree/ASI: R01, R02, R02b, R03, R04,
R06, R18, R28, W01–W08, W10; W09 and W11 static checks **PASS with 3
conditions** (`world-W09-wave-check.md:9-15`, `world-W11-wave-check.md:8-15`).
Deployed ASI `E:/games/gtasa_skygfx_plus/skygfx.asi` = **3,193,344 bytes,
mtime 2026-12-25 19:17:33 UTC**, sha256
`2d6a5b29a604ab4ba080411ca0a886d6dd890c75be30d4870459a2d754e41e0d` (verified
19:19–19:20Z: stat/sha256/tasklist/binary grep; `gta_sa` not running; style +
`[Race]`/`[World]` receipt templates present). **Runtime UNVERIFIED** — no
post-build boot; user test = V11 §2 receipts + §3 screenshots +
`world-W11-wave-check.md` §4 boot lines; SA/V toggle; slot-4 restore; row
counts 361/316. Residuals: V10 deferred, footer left note omitted,
tooltip/footer polish, V9 D3/D4, V6 D2, doc drift (`SKYGFX PLUS` in execution
report), detach release unwired, pack deploy `[OPEN]`. **Remaining lanes:
R07 markers, R08 route line, R09 HUD, R10 integration (frame-tick hook +
`RaceCheckpoints_Update`, drop link anchor), R11 check, W12 HUD/UI polish
tracker, ISO/MCLA listing wait (W08 lister awaits user BYO copy; ISO status
NOT EVIDENCED), user runtime test.** Rollback: `docs/plans/
gta6-look-menu-rearrangement-plan/baseline/` (`baseline-pre-v1.txt`,
`menu-family-pre-v1-2026-12-25.tar.gz`, `skygfx.ini.pre-v1.bak`), in-game
`skygfx.ini.pre-partc.bak`/`skygfx.ini.bak_uilook_20261225`, git HEAD
`24d911a` with `src/core/menu_native.cpp` + `docs/reports/` untracked (488
porcelain entries). Numbered board rows 100–111 unchanged (V-wave tracked by
the plan ledger + closeout report; section N stays 111 rows / 46 done / 65
open).

## State @ 2026-12-25 17:02 UTC (native-menu perfection plan Part C executed)

**Native-menu plan row DONE (static/build)**: agents A1–A20 landed; final report
`docs/reports/native-menu-execution-report.md`. Shared `src/core/menu_core.h/.cpp`
(12 kinds / 24 gates / 14 step overrides; golden 62,364/0); native adopts core
(`NREK_*` mirror deleted); Tools & Config (11 rows + Back: Presets, Named configs,
Reset defaults, Changed only, Info, Diagnostics, Search (overlay), Save INI,
Reload INI, Open overlay); Row options on every setting-row Accept; 29 sections
(28 original + Shields, section 29) / **57 section pages** / **361 registry rows**
(A20 static parse; 316 unique keys, 40 dup keys — plan/parity said 363/318, row 100
confirms at runtime); GTA IV = 22 rows; art pass title/screen-27 row 7 =
**`SKYGFX PLUS`** (`+` is not a plus glyph, ch 87 step 2 fallback); CFont snapshot/
restore; slot-4 backup/restore + page staleness rebuild. Deployed ASI
`E:/games/gtasa_skygfx_plus/skygfx.asi` = **3,045,888 bytes, mtime 2026-12-25
16:59:12 UTC**, sha256 `331448be…66c113` (pre-P0 2,971,136 @15:15:56Z).
**Runtime verification is UNRUN** — rows 100–101 (user test script + receipt grep
list in report §5–§6; screenshots orchestrator/MiMo). Residuals rows 102–111
(step diffs vs prose, `kKeyDefaults`, `RowNeedsRestart`, `Forward+` glyph,
Vegetation desc, page-map/history-map/parity/polish/part-c doc rewrites,
`a1_golden` in temp, commit). Rollback: `docs/plans/native-menu-perfection-plan/
baseline/` (`baseline-2026-12-25.txt`, `menu-family-2026-12-25.tar.gz`),
`skygfx.ini.pre-partc.bak`, per-lane recipes in the a1–a19 reports. No game ran.
Board totals: **111 numbered rows, 46 done, 65 open** (new section N, ids
100–111; old rows 1–99 unchanged) plus the unnumbered native-menu plan row
(marked done above, static/build).

## State @ 2026-12-24 09:52 UTC (final reconciliation)

All remaining overnight queue rows landed after the 09:36Z snapshot and the
**Q65 final build is green**; no code row is open any more. Closed in this
pass (source re-grepped 09:52-09:57Z):

- **Q14 DONE** - `bldDedupLog` is now a 5 s wrap-safe `GetTickCount` window,
  silent unless a skip counter moved (`src/render/bld_receipts.cpp:4-29`,
  `bld_receipts.h:51`); `grep "% 600"` = 0.
- **Q26 DONE** - `texAlphaVerdict` CUTOUT arm for an alpha-carrying format with
  any zero-alpha texel (`src/render/texalpha.cpp:274-283`; all-zero stays
  OPAQUE).
- **Q24 DONE** - `bldSplatTerrainOnly` key (`skygfx.h:906`,
  `main_config.cpp:953,2401-2405,2681-2682,2749,2992-2993,3468`) + terrain-only
  gate `bld_variants.cpp:170-178` + `[BldSplat] name= detail= tile= reason=`
  receipt (`bld_variants.cpp:44-95,215-217`; `[BldSplatOvf]` 1/5 s).
- **Q41 DONE** - `applyLegacyFaithfulOverrides` zeroes `bldSplatTerrainOnly`,
  `bldTacOpaqueAlphaGuard`, `ededWindEnable` (`main_config.cpp:953-955`).
- **Q30 DONE** - `bldTacOpaqueAlphaGuard` gates the `TAC_OPAQUE` `ALWAYS`
  bypass (`buildingPipe.cpp:4545-4560`); polarity **1 = gate active and default
  1 everywhere** (`main_config.cpp:954,2406-2412,2683-2684,2750,2994-2995,3469`)
  so the live F2 guard is preserved; `legacyFaithful` forces 0; report
  `docs/reports/q30-building-pbr-guard.md` (09:50Z).
- **Q43 DONE** - `myPluginAttach` chains `EDEDPluginAttach()` + `[EDED] attached=1`
  receipt (`src/core/main_hooks.cpp:133-145`); WIND consumers gated on
  `ededWindEnable` default 0 (`motion_fx.cpp:213-222`,
  `buildingPipe.cpp:1951-1956,2351,3796`); report `docs/reports/q43-eded-wind.md`
  (09:51Z).
- **Q65 DONE** - `python tools/fast_build.py --fastest` exit 0, 96 unique CSOs
  0 failed; deployed ASI **2,948,608 bytes, mtime 2026-12-24 09:51:42 UTC**
  (was 2,934,784 @09:33:56Z); `E:` free 3245 MB; `git status --short` 465
  entries = 154 M / 45 D / 266 ?? (branch `expIV-work`, HEAD `24d911a`).

Board rows updated: **96/97/98 DONE** (all their sub-items closed), **99
partial** (Q65 build half done, morning probes MP1-MP14 still unrun) - totals
**99 rows, 46 done, 53 open**. Open rows = the 07:15Z open list minus row 91
(done via Q31 at 09:36Z) and minus the three rows 96/97/98 closed here; they
are now probes only, plus the three non-code rows 93-95 (INI docs debt,
epoch-wrap external pins, teardown residuals). Stale absence claims in older progress cells (rows
17/42/65 naming `bldSplatTerrainOnly`/`bldTacOpaqueAlphaGuard`/dxtA as missing)
are **superseded by this block**. `morning-probe-checklist.md`'s 06:55Z
tree-state table likewise predates Q24/Q26/Q30/Q43 (keys present now; Q24
default 0, Q30 default 1). No game run happened; MP1-MP14 own every runtime
verdict. Full evidence: `docs/reports/overnight-run-report.md` §8.

## State @ 2026-12-24 09:36 UTC

Second leak-audit wave landed 07:37-09:34Z while the 07:15 docs pass was in
flight. **22 `leak-audit-*.md` + 3 `hardening-*.md` (+ `water-const-reuse-fix.md`) reports now on disk** (the
overnight 10 + `chars` + this wave's `forwardplus` 07:38Z,
`pipeline-shaders-lights` 07:39Z, `core-hooks` 07:40Z, `postfx-colour-iv`
07:40Z, `postfx-smaa-luma-ibl` 07:40Z, `extras-entities` 07:41Z,
`postfx-pipe-atmos-temporal` 09:32Z, `postfx-rad-ssao` 09:32Z,
`postfx-receipts` 09:32Z, `vehicle-render` 09:34Z, `neo` 09:34Z).
Queue rows closed by `docs/reports/hardening-building-group.md` (07:41Z):
**Q20 DONE** (`bldConstLog` 5 s window + `[WallDepth]` 5 s gating),
**Q25 DONE** (`bldLogPbrTex` helper + PBR-cb/`bld_material` call sites,
`buildingPipe.cpp:4244`), **Q27 DONE** (`bldSamplerGuardS3`
`bld_material.cpp:310`, called `buildingPipe.cpp:3969`, `[BldMatSamp]` gains
`bias`), **Q31 DONE** (`bldPSProbeSphere` `bld_receipts.cpp:678`, called
`buildingPipe.cpp:2938`, first 3 sphere draws emit `[BldPS] px=` without
`postfxDumpDebug`). Still open: **Q14** (`bldDedupLog` still `% 600`,
`bld_receipts.cpp:6-14`), **Q24** (`bldSplatTerrainOnly` 0 hits), **Q26**
(dxtA not consumed), **Q30** (`bldTacOpaqueAlphaGuard` 0 hits; `bldLogPbrTex`
now exists), **Q41**, **Q43**, **Q65**. Deployed ASI re-stat: **2,934,784
bytes, mtime 2026-12-24 09:33:56 UTC** (was 2,894,336 at 07:14:53Z).
Board rows updated: 91/96/97/98 annotated (Q25/Q27/Q31 landed), 99 re-dated;
totals now **99 rows, 43 done, 56 open** (row 91 newly done via Q31 code-side
acceptance; the runtime `px=` read is MP3). A further refresh pass is owed when
the second wave fully settles (ASI size may move again).

## State @ 2026-12-24 07:15 UTC

Overnight window (06:10-07:14Z) ran the autonomous queue
`docs/plans/overnight-queue.md` (Q01-Q66) plus three follow-up hardening lanes.
Landed and mirrored here: **Q01-Q23, Q28-Q66 minus the open rows below** -
IV rework audit fixes (Q01-Q10), tree alpha bind dedupe + `treeAlphaMipBoost`
(Q13/Q28), PedAmbient log budget (Q12), log-flood cuts (Q13/Q19/Q22/Q23),
crash/watchdog/logging hardening (Q15/Q17/Q18/Q48), dead-source/dead-TU
disposition (Q34/Q44-Q47/Q49/Q54-Q57/Q60), state/contract (Q33/Q35/Q37/Q39),
**Q50-Q53 bias columns DONE**, shader proofs (Q29/Q66), build-tool CSO
collision fix (Q59, `docs/reports/q59-cso-collision.md`), reports
`docs/reports/overnight-run-report.md` (Q61) and
`docs/reports/morning-probe-checklist.md` (Q62), all **10 leak audits**
(`leak-audit-{postfx-lifecycle,env-ibl,mirror,water,rw-plugins,texdb,depth-sunshadow,pipelinestate,diagnostics-crash,sprite-corona}.md`)
and the follow-up hardening lanes (`docs/reports/leak-audit-chars.md`,
`water-const-reuse-fix.md`, `hardening-particles-gpu.md`,
`hardening-postfx-fx-passes.md`). Also landed after 07:00Z: class-G residual
magenta-wall L3 blend pin (`src/render/buildingPipe.cpp:948-963`, 07:00Z mtime)
and TACveh/PBRConst flood cut v2 (`src/render/vehicle_state.cpp:31-136,792-808`,
`src/render/texalpha.cpp:23-94`, 07:13-07:14Z mtimes); ground-shadow analysis
is `docs/reports/run-0608-shadow-analysis.md` (06:18Z: C-arcs = `CSkidmarks`
skid ribbons, grey polys = legitimate static shadow, composite state healthy).
Deployed ASI: `E:/games/gtasa_skygfx_plus/skygfx.asi` = **2,894,336 bytes,
mtime 2026-12-24 07:14:53 UTC** (stat); working tree still uncommitted.

Board state at 07:15Z: **99 rows, 42 done, 57 open** (was 92/41/51 at 02:05Z;
row 92 newly done via Q42 `rw-deferred-state.md`, rows 93-99 appended as theme M
for the remaining overnight open items and leak-audit residuals).
**Done rows:** the 02:05Z list plus 92. **Open rows:** 3-4, 6-8, 10, 15, 17,
24, 27, 29, 31-32, 42-60, 64-67, 69-70, 72-76, 79-80, 82, 88-91, 93-99.
**No game run happened in the overnight window** - everything visual, every
probe and every runtime receipt is in `docs/reports/morning-probe-checklist.md`
(MP1-MP14 + visual D slate). Residual overnight risks with no code fix yet:
Q14 `bldDedupLog` (`bld_receipts.cpp:6-14` %600), Q20 partial `bldConstLog`
(`buildingPipe.cpp:2938` %600), Q24 `bldSplatTerrainOnly` absent, Q25/Q30
`bldLogPbrTex`/`bldTacOpaqueAlphaGuard` absent (substance pre-existing),
Q26 dxtA classifier not consumed by policy, Q27 `bld_material.cpp` untouched,
Q31 `[BldPS] px=` still `postfxDumpDebug`-only, Q41 new keys absent to zero,
Q43 `EDEDPluginAttach` not chained, Q65 clean `--fastest` confirmation owed.
Full evidence: `docs/reports/overnight-run-report.md` §2-§7 and the wave log
entry below (`2026-12-24 06:10-07:15 UTC`).

## State @ 2026-12-24 05:45 UTC

Latest wave (05:30-05:45Z): IV rework Waves 1-6 landed (`iv_mode.cpp` /
`iv_mode_modular.h/.cpp` deleted, `ivMode` -> `ivGradeEnable`, `[GTAIV]` keys
are load-time aliases / dead stored keys, GTA IV is an ordinary preset row);
tree edge speckle/foliage bind done; motion blur fixed; cyan trim demoted;
night cloud band fixed; IV vehicle crash (stack overflow) fixed. Build green,
ASI **2,860,544 bytes** (05:44Z), tree uncommitted. Totals below are the 02:05Z
snapshot (92 rows, 41 done, 51 open); this wave added no row ids - see the
05:30-05:45Z wave log entry for the next-user-run verification list (IV preset
activation: `[Preset]` applied, `[IVGrade] enable=1`, `[IVBld]`,
`[VehIV]`+`[VehIVpost]` no crash, `[IVFallback]` 0; legacy `ivMode` migration;
night band / cyan trim / speckle / motion blur visually).

## State @ 2026-12-24 02:05 UTC

Rows 1-40 are the base queue; rows 41-60 (theme I) are the Dec 23 classes A-I;
rows 61-68 (theme J) are the wave-2 items; rows 69-70 (theme J) are the
20:25-20:40 follow-ups; rows 71-78 (theme J) are the 20:40-21:05 follow-ups;
rows 79-87 (theme K) are the 21:30-22:35 follow-ups; rows 88-92 (theme L) are
the RW3.6 deferred-state follow-ups opened by the 01:52-01:56 run on build
2,837,504. Ids are stable handles (rule 3). Session ids are not recorded here.
Totals at 02:05Z: **92 rows, 41 done, 51 open** (was 87 rows, 37 done, 50 open
at 01:05Z; 4 newly done in the 01:05-02:05 wave: 63, 71, 78, 85).

**Done rows (carry `[done ...]` in their `why` cell):**
1, 2, 5, 9, 11, 12, 13, 14, 16, 18, 19, 20, 21, 22, 23, 25, 26, 28, 30, 33, 34,
35, 36, 37, 38, 39, 40, 41, 61, 62, 63, 68, 71, 77, 78, 81, 83, 84, 85, 86, 87.

**Newly done 2026-12-24 01:05 -> 02:05Z (4):** 63 + 78 (PostFX slim COMPLETE:
`postfx_finaleffects.cpp` landed 01:09:57Z, `postfx.cpp` = 353 lines at
01:08:00Z, 34 role TUs `build/skygfx.vcxproj:277-310`, built + deployed ASI
2,836,992 bytes 01:11:06Z, 2,837,504 bytes 01:30Z), 71 (`legacyFaithful`
F1-F19 postfx gates landed: `postfx_lf()` `postfx_internal.h:19-33`, gates in
20 postfx TUs, `postfx.cpp` 0 hits; per-gate parity receipt still unrun), 85
(`docs/reports/dead-source-inventory.md` 01:14Z). Prior wave (22:35-01:05Z, 8):
9, 14, 26, 81, 83, 84, 86, 87.

**Latest run 2026-12-24 01:52-01:56 (build 2,837,504):** whiteout ABSENT
(`[WhiteFrame]` 0; `[WfStage] armed`, two non-white events); performance much
better (30-96 FPS typical, heavy scenes 6-18). Remaining classes: black
wedges/black buildings still dominant; block-grid black squares with colored
dots; `[SpriteQuad] tag=flush70CF20` up to 265k quads/5 s, `maxSize=2338px`
half-extent; `[CoronaFlush]` s0 `cloud1` `tf` garbage; `[CMP2]` 123/150
volume-state (re-interpreted via RW3.6 deferred dirty-list semantics - samples
the last flushed state before DrawRect, NOT proof of swallowed writes);
`[LegacySync]` fixes 1-4 states at pass entry; `[StateCoh] alpha-exit
restore!=pin` vtx/ref/fn drift; `[BldBlack]` sphere `verdict=unknown` with clean
inputs. Full detail in `## State @ 2026-12-24 02:05 UTC (refresh receipt)` at
the end of this file.

**Rows marked `[OPEN-PROBE]` (probe sheet / A/B still unrun):** 10, 24 (probe
landed, read pending -> row 75), 27 (gate fixed + callee hook + legacy sync
landed, contract on/off run still owed), 29 (cone runsheet
`docs/reports/corona-cone-bisect-runsheet.md` landed 21:55Z, arms unrun), 64, 65,
69 (wiring + gates landed, A/B run -> row 72), 70 (gates outside postfx landed,
F1-F19 -> row 71 done), 72, 73, 74, 75, 76, 79, 80, 82 (implementation landed,
R1/R2 arms unrun; runsheet `docs/reports/shadow-contract-ab-runsheet.md` 22:35Z).

**Blocked-by-lane flags from the 01:05Z snapshot are cleared (02:05Z):** all
four legacy-sync lanes (`postfx_colourfilter_modern`, `postfx_radiosity`, corona,
`shadowContract`) and slim step 33 landed by 01:11Z, so rows 8, 32, 46, 47, 49,
57, 59, 60, 63, 66, 71, 78 are no longer `[blocked on postfx.cpp]` and rows
10/24/27/42/44/45/75 are no longer `[blocked on shadowContract legacy-sync lane]`.
The `[progress ...]` notes in those rows that name a lane as live are historical
(01:05Z snapshot); read the 01:56Z progress notes or this block for current state.

Slim state at 02:05Z: `postfx.cpp` = **353 lines** (01:08:00Z; holds only
`Grain_PS2` `:62`, `ReleaseDefaultPoolResources` `:138`, `Initialise` `:310`,
`Initialise_skygfx` `:317`), 34 postfx role TUs registered
`build/skygfx.vcxproj:277-310` plus `postfx.cpp:275` and `postfx_temporal.cpp`
`:276` (36 postfx `.cpp`); `DrawFinalEffects` at `postfx_finaleffects.cpp:34-35`;
deployed ASI **2,837,504 bytes at 01:30Z** (`E:/games/gtasa_skygfx_plus/skygfx.asi`,
built after `postfx_wfreceipt.cpp` 01:29:09Z, link 01:30:20Z).

- 16 `vehPrelightFallback` clamp + floor upload (`vehiclePipe.cpp:297,2012`)
- 18 paint composite shader audit: `main()` `saturate()` guards on the c22/c23 and
  c44 weights (`shaders/ps/VehiclePBR_Modern.hlsl:511-513,523,709`) + ordered
  positive guards c3.x/c1.y/c1.w/c44.y (`:855-857`); main entry 1038->1036 slots,
  the other 6 entries byte-identical, 113/0 shader build
- 19 glass blend: `VehGlassAlphaState` 3-layer exact restore inside the `__finally`
  fence (`vehiclePipe.cpp:2405-2406,2529-2534`, `vehicle_glass.h:93,107,114`,
  `vehicle_glass.cpp:707,759`) + bounded `[Glass]` receipt (first 16 draws,
  `vehicle_glass.cpp:784,823`)
- 20 glass IBL parity: s3/c28 bound in the glass branch (`vehicle_glass.cpp:330-361,
  480`; sky-only c28 fallback comment `:253-258`)
- 21 ped-white per-material resync: `chars_PedStage0Resync` per-material sweep +
  `chars_PedPostDrawCheck` (`chars_texture.cpp:89,448,486`), `[PedWhite]` extended
  (`chars_texture.cpp:69,359,424`), callers (`chars_render.cpp:732-749`,
  `main_ped.cpp:404,584`, decls `chars.h:56,61`); ASI 2,780,160 bytes (21:24Z)
- 22 `ZFUNC` save/restore + `FxZfuncDriftReceipt` (`postfx.cpp:4409,5021-5051`)
- 23 `sunShadow` M1 wired: `sunShadow.h/.cpp` in `build/skygfx.vcxproj:149,302`,
  `sunShadowEnable` parsed/validated/INIfied/`SunShadow_SetEnabled`
  (`main_config.cpp:525-529,2116-2118,2411-2412,2468,3110`), caster
  (`buildingPipe.cpp:3919-3934`), composite (`postfx.cpp:6556`), release
  (`postfx.cpp:7149`)
- 25 depthPrepass c220-c222 fallback + `[PrepassConst] fallback=1 reason=`
  (`depthPrepass.cpp:402-403`)
- 28 `[CoronaFlush]` s0 raster receipt (`coronaShield.cpp:777,844,1039`)
- 33 `[Water] depthValid=/clipZ=/reflMix=` receipt (`waterPipe.cpp:323-339`)
- 36 `[IVDeadKey]` receipt + `[dead]` menu tags (`main_config.cpp:882-894,1641-1668`)
- 37 `docs/reports/spriteflush-split-proof.md` landed (B green, D object-level;
  P/M blocked on the missing pre-split original - row verdict in the doc is
  "not DONE", tracked as row 61+ only if the original is found)
- 38 shadow module M2: legacy fix install moved into `shadows.cpp` behind
  `Shadows_InstallLegacyFixes()` (`shadows.cpp:1125`, called from the startup
  path at `main_hooks.cpp:528`; ownership note `shadows.cpp:14-17`;
  decl `shadows.h:183`); M3 contract absorption still open in `shadows-master.md`
- 39 `docs/reports/postfx-slim-plan.md` (33 role TUs + `postfx_internal.h`)
- 40 `MASTER-TODO.md:36-38,263` fold entry + `baseline-parity-windows.md`
  row 9/10 ColorWrite ALL reconciliation
- 61 Radiosity AO gate: `s1` uv domain (`c2.zw` = frontbuffer/screen scale)
  + `[RadAOC]` receipt (`shaders/ps/radiosityPS.hlsl:1-66`,
  `src/render/postfx.cpp:2303-2318`)
- 62 `sunShadow` M1 build wiring - same slice as row 23 (vcxproj, config key,
  caster, composite, release listed under row 23); the enable A/B run is
  tracked as row 69
- 68 `kSvColumnName` `SC_BASE_COUNT` sentinel slot + ColorWrite ALL comment
  (`src/render/shadowContract.cpp:831-834,1182`)
- 1 VEH AV READ `eip=5B94D41D fault=0x23`: external `Renewed120.asi` bug, skygfx
  not in the call chain (`docs/reports/veh-av-renewed-rootcause.md`, 22:02Z -
  Renewed reads `CCutsceneObject`-only fields `+0x17C`/`+0x180` past a plain
  `CObject`, `+0xD41D` derefs `[entity+0x180]+0x18`, fault `0x29`/`0x23`; gated
  by `Renewed120.ini` `CutsceneSkeleton=1`); mitigation `CutsceneSkeleton=0`,
  verification run is row 79
- 2 shutdown AV `eip=0x7F36C2`: `RwTexDictionaryDestroy` (`0x7F36A0`) on our
  `detailTxd` at detach (`docs/reports/shutdown-av-7f36c2.md`); FIX landed -
  `releaseDetailResources` skips the destroy and leaks `detailTxd` to the OS
  (`texdb_detail.cpp:14-15,220-235`, `[TexdbDetail] shutdown skip destroy ...`
  receipt) + detach-policy comment (`main.cpp:825-836`)
- 5 Silent vanish vs `Renewed120` (A/B): root cause report landed
  (`docs/reports/veh-av-renewed-rootcause.md`) - the AV family is Renewed's own
  `CutsceneSkeleton=1` feature; the 1-key A/B (`CutsceneSkeleton=0` -> 0 `VEH[`
  at `+0xD41D`) is row 79
- 11 `SP_ShadowVolume` enter gate fixed: `ShadowContract_SessionEnabled` honours
  an explicit `shadowContractEnable=1` even when the resolved `shadowMode` stays
  LEGACY (`shadowContract.cpp:296-312`, gate `:405-420`); the run proof
  (`[SV-PROF] applied=1`, `[SV-SUM] entered>0`) is row 27
- 12 static shadow callee hooked: `ShadowContract_InstallStaticPass` hooks
  `CShadows::RenderStaticShadows` at entry `0x708300` with prologue/chain check
  (`kStaticPassAddr`, `kStaticHead`, `shadowContract.cpp:1666-1700`, called
  `:1958`); both static call sites are diagnostic-only (`:1883-1884`), install
  receipt prints `static callee hooked` (`:1972-1976`)
- 13 `Shadows_DecalOpacity` wired: `ShadowContract_CompositeDecalColor` calls it
  (`shadowContract.cpp:1001-1026`, call site `:1152`, `[DecalOpacity]` receipt
  `:1018`; definition `shadows.cpp:568`, decl `shadows.h:301`) - the stale
  `shadows.cpp:540`/`shadows.h:291` citations corrected; runtime `[SV-CMP]`/A/B
  read in rows 27/75
- 30 sun shafts exposure config-driven: `config->godRaysExposure` with
  `kSunShaftsExposureDefault = 0.0034f` (`postfx_fx_passes.cpp:276-335`,
  `postfx_newfx.cpp:197`) replaces the hard-0 `kSunShaftsExposure`;
  `[FX] SunShafts armed+drawn` receipt (`:334`); confirmation run is row 81
- 34 `[TexDbMiss]` bounded receipt: `bldTexDbMissReceipt` prints
  `site= tex= ctx= -> fallback=` once per distinct `(site, ctx, name)` (cap 32 +
  1/5 s overflow) on the `ps2/xbox/sphere/pbr` paths (`buildingPipe.cpp:382-460`,
  calls `:1856,2295,2487,3725`); the fallback named is the existing
  `faketexinfo`/`white`/`skip-draw` - no new neutral texture was added
- 35 `ivGradeMask=0` semantics fixed: `ResolveIvGradeMask` returns
  `raw & IVG_ALL`, so 0 = every bit cleared = no IV grade
  (`postfx_ivgrade_draw.cpp:54-77`), and `DrawIVGrade` early-outs before any
  PS/camera copy/state when no live stage bit is set (`:194-201`)
- 41 `[BldBlack]` verdict + `[BldBlackSum]`: verdict taxonomy
  `material-zero/no-texture/ambient-zero/black-tex/unknown`
  (`bld_receipts.cpp:814-882`), `why=` is the fired test or the verdict (never
  the literal "probe"), each logged line bumps one per-pipe counter
  (`:1111-1127,894-940`), PBR line `buildingPipe.cpp:3896`
- 77 interop contracts doc: `docs/reports/interop-contracts.md` (21:33Z) -
  shared-surface single-writer note (state L1/L2/L3, `pipeUploadPBR` c22/c23,
  `g_iblTex`, depth alias/sunShadow, legacy-shadow/contract split) with
  source-verified receipts and 3 comment-only drift notes (`statecontract.h:159`,
  `buildingPipe.cpp:86`, `vehiclePipe.cpp:195`)

**Docs landed 21:30-22:35Z (no queue row of their own; read-only reports):**
`docs/reports/veh-av-renewed-rootcause.md` (22:02Z),
`docs/reports/shutdown-av-7f36c2.md` (21:56Z),
`docs/reports/corona-cone-bisect-runsheet.md` (21:55Z),
`docs/reports/shadow-bias-model.md` (21:55Z),
`docs/reports/interop-contracts.md` (21:33Z, row 77).

**Docs landed this wave (no queue row of their own; read-only reports):**
`docs/reports/baseline-parity-{building,ped,postfx,vehicle,windows}.md`
(windows row 9/10 reconciled), `black-mass-owner-map.md`,
`legacy-faithful-plan.md`, `screenshot-issues-register.md`,
`pink-yellow-halo-analysis.md`, `postfx-slim-plan.md`,
`spriteflush-split-proof.md`, `blockgrid-receipts.md`,
`corona-square-analysis.md` (class E three-log analysis, proposals only).
None of them closes a code row other than the eleven listed above; the
parity-* and legacy-faithful docs are reference/design only.
(`black-mass-owner-map.md` §0 says `light-cone-black-analysis.md` and
`black-mass-light-projection.md` are absent from `docs/reports/`; both files
are present on disk - the map's sentence is stale.)

**In-flight lanes (17:xx dispatch, file scope):**

- `state_profiles` / `statecontract` - `src/render/state_profiles.cpp`, `statecontract.cpp`
- `shadows` - `src/render/shadows.cpp/.h`
- `texdb` - `src/extras/texdb*.cpp/.h`
- `BloomPyramid` / `TonemapPass` - `src/render/postfx.cpp` (bloom + tonemap path)
- `postfx_temporal` - `src/render/postfx_temporal.cpp/.h`
- `spriteFlushShield` / `spriteWindow` / `main_lights` - `src/render/spriteFlushShield.cpp`, `spriteWindow.cpp`, `spriteflush_*.cpp`, `src/core/main_lights.cpp`
- `corona_draw` / `corona_state` / `corona_window` - `src/render/corona_draw.cpp`, `corona_state.cpp`, `corona_window.cpp`
- `depthPrepass` - `src/render/depthPrepass.cpp/.h`
- `interior_shadows` - `src/render/interior_shadows.cpp/.h`
- `treeWind` / `TreeAlpha` - `src/render/treeWind.cpp`, `buildingPipe.cpp` (`GetTreeAlphaPS`)
- `chars_texture` - `src/entities/chars_texture.cpp/.h`
- `texalpha` - `src/render/texalpha.cpp/.h`
- `transparency` - `src/render/transparency.cpp/.h`
- `bld_shadow` - `src/render/bld_shadow.cpp/.h`
- `bld_material` - `src/render/bld_material.cpp/.h`
- `pipeline_lights` - `src/render/pipeline_lights.cpp/.h`
- `state_sync` / `state_txn` - `src/render/state_sync.cpp`, `state_txn.cpp`
- `mirror_*` - `src/render/mirrorPass.cpp`, `mirror_gate.cpp`, `mirror_state.cpp`, `mirror_spans.cpp`
- `sunShadow` - `src/render/sunShadow.cpp/.h`
- `chars_ambient` - `src/entities/chars_ambient.cpp/.h`
- `PC_PlantsMgr` - `src/render/PC_PlantsMgr.cpp/.h`, `PC_PlantsMgr_overlay.cpp`

**Live at 22:35Z (from the 21:30-22:35 wave):**

- postfx slim `postfx_pipechain_pass.cpp` step - scope `src/render/{postfx.cpp,
  postfx_pipechain_pass.cpp,postfx_pipechain.cpp,postfx_internal.h}`; the TU is on
  disk (22:31Z, 15,455 bytes) but **not yet in `build/skygfx.vcxproj`** (last
  entry is still `postfx_pipechain.cpp` at `:305`); `postfx.cpp` = 1,778 lines
  (22:31Z) with `DrawPipeChain` removed and `DrawHeightFog`/`DrawGodRays`/
  `OnDeviceReset`/`ColourFilter_switch`/`DrawFinalEffects` still in it
- SSAO shader lane - `shaders/ps/SSAO.hlsli` (22:31Z), `SSAO.hlsl` (22:44Z),
  `SSAO_Temporal.hlsl` (22:45Z), `SSAO_VertexDepth.hlsl` (22:48Z) - **in flight,
  not marked done**
- `legacyFaithful` F1-F19 placement map - doc lane in flight (touched files not
  yet on disk; `postfx*.cpp` still 0 `legacyFaithful`/`lf(` hits, row 71)
- next-run probe checklist - doc lane in flight (no file on disk yet)
- `ragdoll_death`, `texalpha`, `bld_material` lanes - in flight; no write since
  21:30Z in `ragdoll_death.cpp` (20:16Z), `texalpha.cpp/.h` (19:17Z),
  `bld_material.cpp` (20:39Z)
- menu comment cleanup - in flight; no write since 21:30Z in `src/core/menu_*.cpp`
  (newest `menu_sections.cpp` 20:05Z)
- shadow bias runtime model implementation (report `docs/reports/shadow-bias-model.md`
  21:55Z) - in flight; `shadowBiasModel` / `[ShadowBias]` not yet in `src/`
- body-alpha classification (row 17) - unchanged since 21:27Z (`vehiclePipe.cpp`
  21:27Z, partial code `vehBodyAlphaReceipt` `:1799,1811`, `bodyAlphaClass`
  `:3230-3290`)

**Also running (not in the list above):**

- `[BldBisect]` harness removal - `src/render/buildingPipe.cpp` (harness
  `kBlackMassBisect` still on disk, comment `:2634` says default OFF)
- `[ShadowDark]` receipt - `src/render/shadowContract.cpp`
- `[VehParity]` receipt - `src/render/vehicle_specular.cpp`

**Done rows:** 1, 2, 5, 11, 12, 13, 16, 18, 19, 20, 21, 22, 23, 25, 28, 30, 33,
34, 35, 36, 37, 38, 39, 40, 41, 61, 62, 68, 77 carry `[done 2026-12-23 ...]`
(listed above; 1/2/5/11/12/13/30/34/35/41/77 newly marked in the 21:30-22:35 wave).
Rows 3-4, 6-10, 14-15, 17, 24, 26-27, 29, 31-32, 42-60, 63-67, 69-76 and 78-87 are
still open (see the wave log below for the per-row annotations; slim remainder is
rows 63/78 with steps 30-33 unapplied; `legacyFaithful` F1-F19 gates are row 71
and still blocked on the slim split; 31/48 `[WhiteFrame]` input histogram landed
but the white capture run is row 80; 26 bias audit landed, implementation in
flight and the run is row 82; 27/13 runtime contract read still unrun; 69/72
sunShadow A/B unrun; 73 block-grid bisect unrun; 74 magenta/yellow probes unrun;
75 `[CMP2]`/`[ShadowDark]` read unrun; 76 FPS verification unrun). Docs refreshed
this wave: `docs/MASTER-TODO.md` (22:35Z).
Pre-row work already folded into "Current state" below: `postfx_receipts` step 1,
the `SP_ShadowVolume` exe correction, and the 16:36 `[BldBisect]` read.

**Dec 23 new classes (A-I):** A black building silhouettes, B black ground blobs
(shadow composite), C block-grid mosaic, D white overexposed, E flat colored
squares / giant yellow triangles, F black point-light cones under streetlamps,
G magenta palms/ground strips, H flat yellow mission markers, I low FPS.
Each is mapped to rows 41-60 in theme I with a `covered` column so a lane already
in flight is not dispatched twice.

### Wave log 2026-12-24 09:36-09:57 UTC (final late landings + Q65 build; closing state)

Completed: **Q14, Q24, Q26, Q30, Q41, Q43, Q65**. Source edits mtimes 09:44-09:51Z
(`bld_receipts.cpp/.h` 09:44:22Z, `texalpha.cpp` 09:44:32Z, `bld_variants.cpp`
09:44:57Z, `main_config.cpp` 09:48:25Z, `buildingPipe.cpp` + `motion_fx.cpp`
09:51:07Z). Reports landed in the same slot: `docs/reports/q30-building-pbr-guard.md`
(09:50Z), `docs/reports/q43-eded-wind.md` (09:51Z), `q59-cso-collision.md`
(06:57Z, folded for the record). Docs slice: `overnight-run-report.md` §8
(final-session block), this state block + rows 96/97/98 marked done, row 99
annotated, `MASTER-TODO.md` header/§3/§5b/§6/§8 refreshed.

Hardening/leak-audit suite final count: **22 `leak-audit-*.md` + 3
`hardening-*.md` + `water-const-reuse-fix.md` = 26 reports** (plus
`ini-hardening.md`); the suite is complete as static + compile-time proof,
with no runtime leak/refcount observation yet (MP11/MP12).

Final build evidence (Q65): `python tools/fast_build.py --fastest` exit 0, 96
unique CSOs 0 failed, deployed `E:/games/gtasa_skygfx_plus/skygfx.asi` =
**2,948,608 bytes, 2026-12-24 09:51:42 UTC**, `E:` free 3245 MB, `git status
--short` 465 entries (154 M / 45 D / 266 ??), 18 key strings present in the ASI
(incl. `LegacySync`, `StateCoh`, `[Preset] applied`, `bldTacOpaqueAlphaGuard`,
`bldSplatTerrainOnly`, `ededWindEnable`, `treeAlphaMipBoost`, `[EDED]`).

Remaining: morning probes **MP1-MP14 only** (`docs/reports/morning-probe-checklist.md`)
plus the non-code rows 93-95 (INI docs debt, epoch-wrap external pins, teardown
residuals). `ededWindEnable` stays default 0 until toggled; Q24 default 0, Q30
default 1 (F2 gate live), both forced 0 under `legacyFaithful`.

### Wave log 2026-12-24 07:37-09:36 UTC (second leak-audit wave, still settling)

Completed this wave (no new row ids; rows 91/96/97/98/99 annotated; row 91
newly done): 11 more audit/hardening reports landed while the 07:15 docs pass
was in flight - `leak-audit-forwardplus.md` (07:38Z),
`leak-audit-pipeline-shaders-lights.md` (07:39Z), `leak-audit-core-hooks.md`
(07:40Z, main_scene/main_hooks/main_misc/main_lights/main_grass: null-guarded
original callbacks, SEH fences on skidmark/tag/grass/cloud paths, FBWP
`OpenThread` handle fix, grass PS re-create leak fix),
`leak-audit-postfx-colour-iv.md` (07:40Z, colourfilter/ivgrade/finaleffects
TUs), `leak-audit-postfx-smaa-luma-ibl.md` (07:40Z, unchecked `RwFrameCreate`
in `SMAATryInitRasters` fixed, SearchTex retry after AreaTex fixed),
`leak-audit-extras-entities.md` (07:41Z, `wheels` init latch reset,
`Ragdoll_DestroyWorld` on every partial-failure path),
`hardening-building-group.md` (07:41Z, **Q20/Q25/Q27/Q31 DONE** + H1 1x1
readback unlock/Release fences, H2 `bldPbrProbeStage` Release fence),
`leak-audit-postfx-pipe-atmos-temporal.md` (09:32Z, `s_pipeChainNoPackTex`
released on reset, classify c0/c1 save/restore),
`leak-audit-postfx-rad-ssao.md` (09:32Z, depth-fallback device tracking,
checked RT/VP capture in `PostFX_CopyDepthToTexture`),
`leak-audit-postfx-receipts.md` (09:32Z, `FxPostWfSampleRT0` LockRect
`locked` flag + `pBits` guard + volatile SEH state),
`leak-audit-vehicle-render.md` (09:34Z, `vehiclePipe_cleanup()` on the three
`vehIvFence*` fault exits), `leak-audit-neo.md` (09:34Z, Neo VS handle
ownership/recreate seam, `ONCE` idempotence, tweak-table finite guards).
Queue rows: Q20/Q25/Q27/Q31 closed; Q14/Q24/Q26/Q30/Q41/Q43/Q65 remain open.
Deployed ASI re-stat: **2,934,784 bytes, 2026-12-24 09:33:56 UTC**. Board
totals after this pass: **99 rows, 43 done, 56 open**. Caveat: the wave was
still writing at 09:34Z when this pass read the tree - if more
`leak-audit-*.md` or TU edits land after 09:36Z, re-run the stat and fold
again (Q63/Q64 refresh owed).

### Wave log 2026-12-24 06:10-07:15 UTC (overnight queue Q01-Q66 + follow-up hardening)

Completed this wave: queue rows **Q01-Q23 and Q28-Q66 minus the open rows**
landed per `docs/reports/overnight-run-report.md` (06:56Z, 30/66 rows evidenced
landed at window close, 14 doc-only reports, 10 leak audits) and the follow-up
reports written 06:57-07:00Z; one board row newly done (92 via Q42), seven
theme-M rows appended (93-99). No board row id was renumbered or deleted.
Deployed ASI at the end of the window: **2,894,336 bytes, mtime 2026-12-24
07:14:53 UTC** (`E:/games/gtasa_skygfx_plus/skygfx.asi`, stat). Build trail
from the lane reports: 2,867,200 (Q02/Q03 06:15-06:16Z) -> 2,871,296 (Q45
06:22Z) -> 2,883,072 (Q57 ~06:40Z) -> 2,886,144 (mirror audit 06:47Z) ->
2,889,728 (all ten leak audits 06:52-06:54Z, on-disk 06:54:35Z) -> 2,891,776
(water-const-reuse 06:59:14Z) -> 2,893,312 (postfx_fx_passes 07:00:26Z) /
2,893,824 (particles_gpu 06:59:51Z) -> 2,894,336 (07:14:53Z, after the 07:00
`buildingPipe.cpp` plus 07:13-07:14 `vehicle_state.cpp`/`texalpha.cpp` edits).

- **PedAmbient log budget (Q12)**: 2 s window, one `[PedAmbient]` per change else
  `[PedAmbientSum]` (`src/entities/chars_ambient.cpp:146-157,262-277`; kills the
  222,255-line top tag = 54.9 % of the 06:08 census).
- **TreeAlpha bind dedupe + mip boost (Q13/Q28)**: distinct-tuple
  `[TreeAlphaBind]`/`[TreeAlphaCfg]` + 10 s summaries (`treeWind.cpp:540,597,903-943`);
  `treeAlphaMipBoost` key default 0 (`skygfx.h`, `main_config.cpp:446-448,945,2386-2390`,
  `treeWind.cpp:24,111,181`, `TreeAlpha.hlsl`), zeroed under `legacyFaithful` (Q41).
- **IV rework audit fixes (Q01-Q10)**: `[GTAIV]` aliases only `ADD_IF_MISSING` when
  `iniGet2(...).empty()` (`main_config.cpp:2739-2747`); `[Config] resolved
  bp=%d vp=%d cf=%d grade=%d` receipt (`main_config.cpp:2851`); preset columns
  24/24 and Vanilla 32/32 reset (`presets.cpp`, `presets_vanilla.cpp:39`,
  `q02-preset-columns.md`, `q03-vanilla-preset-columns.md`); INI doc citations
  fixed (`q04-ini-doc-citations.md`); menu/comment/grade-key alignment
  (`menu_presets.cpp:34-36`, `menu_settings.cpp:884-891`, `skygfx.h:1001`,
  `postfx_ivgrade_draw.cpp`, `debugmenu_ui.cpp`).
- **Log flood + crash/logging hardening (Q15/Q17/Q18/Q19/Q22/Q23/Q48)**: 16 MB
  cap + `[LogVol] capped` + newest-4 archive (`diagnostics.cpp:88,199-204,1240`),
  `[LogVol]` top-5 (`:691`); `[HANG]` adds `eip=`/`top=`
  (`crashhandler.cpp:736,773,779,806,911,923-932`); `s_faultSeen` watchdog
  suppression (`crashhandler.cpp:70,314,702-740,1153-1175,1242`);
  `vehReceiptGate` (`vehiclePipe.cpp:1782,2270-2290,3876-3899`); `[CoronaFlushSum]`
  (`coronaShield.cpp:1091-1100,1147`); `[SfConsensusSum]`
  (`spriteflush_consensus.cpp:88-89,419,483`); Q15/Q17/Q18 re-verified preserved
  by `leak-audit-diagnostics-crash.md`.
- **State / contract (Q33/Q35/Q36/Q37/Q39/Q50-Q53)**: `[CMP2]`/`[CMP2-POST]`
  paired pending read (`shadowContract.cpp:1707-1722`); flush once in
  `state_txn.cpp:401` / `:60`, 0 flushes in `statecontract.cpp`; `PipeRWFlushAt`
  + alphaexit flush-then-pin (`pipeline_state.cpp:107-152,436,560-576`); txn
  block APIs documented INERT (`statecontract.h:158-170,211`, `state_txn.cpp:331`);
  shared bias helper (`sunShadow.cpp:525-562`); **bias columns Q50-Q53 DONE** -
  `SC_DepthBias`=30/`SC_SlopeBias`=31/`SC_COUNT`=32 (`statecontract.h:125-128`),
  `kScProfile[SP_COUNT][SC_COUNT]` 448 DWORDs (`state_profiles.cpp:7-13`),
  masked extended capture (`state_txn.cpp:96-235`), override API + `dbi`/`sbi`
  (`shadowContract.cpp:284,1061-1084`).
- **Dead-source / dead-TU / build hygiene (Q34/Q44-Q47/Q49/Q54-Q57/Q58/Q60)**: `q34-shadows-cleanup.md`
  (`Shadows_LegacyDecalAlpha` removed, header wiring reconciled), `DrawProfilerTab`
  gone, `q45-imgui-recreate.md` (`[ImGuiReset] created=` verified in ASI),
  `FxEntryFrameIsWhite`/`FxBloomInfoReceipt`/`FxWhiteFrameReceipt` 0 hits,
  `ModeManager_*` 6 stubs (`debugmenu_ui.cpp:1867-1878`, `modeManager.h:5,30`),
  `gta.cpp` 233 lines, `temporal.cpp/.h`, `SMAA.cpp/.h`, `EdgeDetection.h`,
  `normalmap_plugin.cpp`, `HLSL_hook.cpp/.h`, `test.cpp`, `PC_PlantsMgr*`,
  `custom_mode.cpp`, `mobile.cpp`, `pc_patched_mode.cpp`, `ps2_mode.cpp`,
  `xbox_mode.cpp`, `skygfx_bridge.cpp`, `menu_inject.cpp/.h` deleted;
  `q57-skygfx-cleanup.md` (10 dead mode decls removed, 6 orphan headers 0 includers);
  vcxproj/filters touched 06:41Z; `VehShaders_ResetSurfaceMemo`/`InvalidateSurfaceTypeCache`
  0 hits (`veh_shaders.cpp`, `brdfLibrary.h`, `wheels.*` 06:24Z).
- **Q59 build-tool CSO collision fix**: `docs/reports/q59-cso-collision.md`
  (06:57Z) - `multi_entry` table moved above the single-entry scan, its
  basenames form `reserved_cso`, colliding single-entry `neoVehiclePass1VS/2VS.hlsl`
  rows skipped with a `NOTE:` (multi-entry wins, no CSO names/IDs changed),
  duplicate-output `RuntimeError` guard, `--check-shaders` covers all 113 via
  temp files; `py_compile` exit 0, `--check-shaders` 113 passed / 0 failed,
  `--shaders` 96 unique CSOs / 0 duplicate / 0 failed.
- **Shader proofs (Q29/Q66)**: `q29-shader-bounds-proof.md` (`--check-shaders`
  exit 0, 113/0, bounds PASS for `buildingPipePS.hlsl`/`VehiclePBR_Modern.hlsl`,
  7 residual low/visual notes); `class-g-splat-gate-code-proof.md` (R1 PASS for
  `block2_high`/`gen_chrome`/`sjmlaeloda999`/`ws_dudelogo`, CPU gate absent,
  shader slope gate live, 0 shader edits).
- **Ten leak audits (06:45-06:54Z)** landed code across ~30+ TUs, all listed
  with in-scope TUs and fixes in `overnight-run-report.md` §2.7: postfx
  lifecycle, env/IBL, mirror, water, rw-plugins, texdb, depth/sunShadow,
  pipeline_state (F1 epoch wrap, F2 device change, F3 key epoch), diagnostics/
  crashhandler, sprite/corona (L1 HIGH `SPRITE_WIN_FLUSH` frame-net leak fixed;
  O1 `particles_gpu.cpp:835` noted out of scope).
- **Follow-up hardening lanes (06:57-07:00Z)**:
  `docs/reports/leak-audit-chars.md` (ped backend: failed-call COM ref
  hardening, entry-capture balance bits, `legacyFaithful` live-toggle balance
  leaks, SSS sampler/constant restore, pDirect fill ordering + finite guards;
  `chars_render/texture/contract/ambient.cpp` 06:59Z);
  `docs/reports/water-const-reuse-fix.md` (`WaterConstReuse` treats `count` as
  float4 register count, compares/copies `count*4` floats, slot bounds 4 regs /
  16 floats, null/tier/finite guards in `water_upload.cpp`, ASI 2,891,776 at
  06:59:14Z);
  `docs/reports/hardening-particles-gpu.md` (O1 `SpriteFlushShield_Capture`
  inside `__try`, `FillVB` VB unlock on fault, `EnsureVB`/`Shutdown` release
  safety + device tracking, `FxCamBuild`/`FxProject` finite guards, capped
  `FrameFlush` bound, `GetDeviceCaps` SEH; `particles_gpu.cpp`, ASI 2,893,824
  at 06:59:51Z);
  `docs/reports/hardening-postfx-fx-passes.md` (`FxPassToRT`/`FxFramePass`
  capture-flagged viewport/DS/scissor save-restore, SEH-fenced pass body +
  restore, `FxDepthState` pre-seed, RT0 probe, `DrawSunShafts`/`DrawDOF`
  finite clamps; `postfx_fx_passes.cpp`, ASI 2,893,312 at 07:00:26Z).
- **Magenta wall L3 blend pin (07:00Z)**: `buildingPipe.cpp:948-963`
  `buildingPipe_setVertexAlpha` now also pins the device
  `D3DRS_ALPHABLENDENABLE` (L1/L2 pair was `applied[]`-gated, so raw writers
  could leave the device blended while the cache held FALSE; opaque
  `TAC_OPAQUE` meshes then drew blended and let under-alpha RGB bleed through
  as speckle - `[WallDepth]` proves `NODEPTH ... hasAlpha=0 ... blend(dev=1)` on
  `block2_high`/`gen_chrome`/`ws_oldpaintedyello`/`cos_hiwaymid_256`/`sandnew_law`/`ws_carparknew2a`).
- **TACveh/PBRConst flood cut v2 (07:13-07:14Z)**: `vehicle_state.cpp:31-136`
  run-bounded `[TACveh]` (per-texture/per-verdict caps + change-only reprint,
  collision first 16/process, one 5 s `[TACveh] summary`; v1 printed 26,943
  lines in 9 min), `texalpha.cpp:23-94` `[TACvehSum]` 5 s summary; `pbrConstLog`
  one line per ~10 s per tag (`vehicle_state.cpp:792-808`). File mtimes
  07:13/07:14Z; deployed ASI 2,894,336 at 07:14:53Z.
- **Ground-shadow analysis**: `docs/reports/run-0608-shadow-analysis.md`
  (06:18Z) - no shadow-composite/decal state failure in 06:07:40-06:08:10;
  black C-shaped arcs = `CSkidmarks` tyre-mark ribbons (`particleskid`, default
  black {0,0,0,255}); dark-grey polygons = legitimate static/projected shadow
  geometry; `[CMP2-POST]` tuple healthy (`blend=1 src=5 dst=6 zen=0 stencil
  EQUAL ref=1`); `[LegacySync]` reconciled every logged pass entry;
  `[FlushDraw3L]` rw=drv=dev agreement.
- **Docs (Q61/Q62)**: `docs/reports/overnight-run-report.md` (06:56Z) and
  `docs/reports/morning-probe-checklist.md` (06:57Z, 16-stage schedule
  MP1-MP14 + visual D slate, 14 decision tables T1-T14, safety protocol,
  capture/grep recipe).
- **Board rows annotated**: 24, 42, 43, 44, 45, 55, 59, 65, 76, 88, 89, 90,
  91, 17, 27, 64, 92 (done).
- **Open rows (morning/queue)**: Q14, Q20 partial, Q24, Q25, Q26, Q27, Q30,
  Q31, Q41, Q43, Q65; board rows 24/27/29/64/65/69/72/73/74/75/76/79/80/82/91
  and the other open-probe rows above. Residual risks from the leak audits:
  `WaterConstReuse` FIXED (`water-const-reuse-fix.md`), `particles_gpu` O1
  FIXED (`hardening-particles-gpu.md`), `postfx_fx_passes` viewport/scissor
  FIXED (`hardening-postfx-fx-passes.md`), `chars_*` FIXED (`leak-audit-chars.md`);
  still open: epoch wrap external consumers (row 94), detach/normalmap cleanup
  gaps (row 95), INI key-audit doc debt (row 93), class-G absent keys (row 96),
  log-flood remainder (row 97), Q26/Q27 (row 98), Q65 final build + morning
  probes (row 99).
- **Open verified in current tree (06:55Z re-grep + 07:39Z spot-check)**:
  Q14 `bldDedupLog` `bld_receipts.cpp:6-14`; Q20 `bldConstLog`
  `buildingPipe.cpp:2938`; Q24/Q25/Q30/Q31/Q41 new keys 0 hits; Q26 policy
  `buildingPipe.cpp:4333`; Q27 `bld_material.cpp` unchanged; Q43
  `EDEDPluginAttach` defined `extendedplg.cpp:102`, `ededWindEnable` 0 hits;
  Q50-Q53 done (see above).

### Wave log 2026-12-24 00:30-01:05 UTC (20-lane Go wave)

Completed this wave (8 rows newly marked `[done 2026-12-23/24 ...]`: 9, 14, 26,
81, 83, 84, 86, 87; all other items are receipts/edits folded into existing rows
or docs, no new row unless named). The 20-lane Go wave ran 22:35-01:05Z; all
lanes but the four legacy-sync lanes below have landed.

- row 26 shadow bias model (implementation landed 22:33-22:34Z): `shadowBiasModel`
  key parsed/clamped/INI-written (`main_config.cpp:2348-2359,2530-2531,2681,2867`,
  `skygfx.h:1014-1019`), `sc.biasModel` copied (`shadows.cpp:759`), default-off gate
  + `Shadows_BiasModelEnabled`/`Shadows_ComputeBias`/`Shadows_BiasReceipt`/
  `Shadows_BiasAppliedReceipt` (`shadows.cpp:1074,1193,1214,1244,1308-1309`; decls
  `shadows.h:401-410`), in-span hardware DEPTHBIAS/SLOPESCALEDEPTHBIAS apply/restore
  + `[ShadowBias]` receipts (`shadowContract.cpp:242-349,735-744`); runsheet
  `docs/reports/shadow-contract-ab-runsheet.md` (22:35Z) = R0-R3 arms - **row 26
  done, R1/R2 run is row 82**
- row 87 TACveh flood cut: `[TACvehSum]` 5 s summary (`texalpha.cpp:23-26,84`),
  per-frame `[TACveh]` classification budget + suppression receipt
  (`vehicle_state.cpp:31-50,78-96`), set-index hash mix kills the ~30% thrash
  (`texalpha.cpp:42-51`); ragdoll placement audit `[RagdollDeath] placement checked ok`
  (`ragdoll_death.cpp:535-542`, 22:37Z), COM-relative `applyImpulse` offset
  (`:1019-1023`), guarded `dismemberState` release (`:611-617,1155`); `bld_material.cpp`
  unchanged since 20:39Z - **row 87 done**
- WallDepth dedupe (`buildingPipe.cpp`, 22:31Z): `[WallDepth]` at-draw receipt now
  prints first 8 lines/process + one line per distinct descriptor tuple (seen[64])
  + NODEPTH<->ok transitions, `[WallDepthSum]` 5 s totals, logging-only
  (`buildingPipe.cpp:984-1035,1049,1120-1175`, calls `:2098,2457,4148`) - rows
  42/43/74 annotated
- row 84 SSAO shader lane: `SSAO.hlsli` (22:31Z) 1e-7 length/denominator guards
  (`:30-35`), signed-denominator magnitude clamp (`:50-52,80-82`), zero-length
  tangent guard (`:96`), neighbour-depth validity (`:159,177`); SSAO CSOs rebuilt
  22:32Z; `SSAO_Temporal.hlsl` hash path single-remapped (`:64-72,136-151`) -
  **row 84 done**
- row 86 menu cleanup (`menu_settings.cpp`/`menu_presets.cpp` 22:34Z): shadow-mode
  surface unified and duplicate legacy DebugMenu Ped/Stencil rows removed
  (`menu_settings.cpp:497-500,512-518`), `[dead]` grade keys labelled
  (`:943-1008`), stale bias help text at the old `:548` replaced (`:545-549`) -
  **row 86 done**
- rows 81/83 docs: `docs/reports/next-run-probe-checklist.md` (22:33Z, class A-I
  tag lookup + zero-hit gate) - **row 81 done**;
  `docs/reports/legacy-faithful-f1-f19-placements.md` (22:32Z, per-TU anchors for
  F1-F19) - **row 83 done**
- postfx slim steps 30-32: `postfx_atmos.cpp` (`DrawHeightFog` :38, `DrawGodRays`
  :315 with F12 gate `:318-320`) and `postfx_reset.cpp` (`OnDeviceReset` :318,
  `PostFX_DeviceResetHook` :101) landed 00:52Z, registered
  `build/skygfx.vcxproj:307-308`; `postfx_colourfilter_switch.cpp` (548 lines,
  `ColourFilter_switch` :24, `EnsureDeviceResetHook` :30, `[WfStage]` samples
  `:89,352,371,375,383,431,472,476,495,502,509,514`) landed 01:03:49Z, registered
  `build/skygfx.vcxproj:309`; `postfx.cpp` = **520 lines** at 01:03:44Z (was 1,049
  at 00:49Z, 1,778 at 22:31Z); only step 33 `postfx_finaleffects.cpp` remains
  (`DrawFinalEffects` still `postfx.cpp:148`) - rows 63/78 annotated, still open
- row 9 postfx reset lifecycle fixes: `postfx_reset.cpp` release-only Reset hook
  (`:25-77,101-213`), `[RESET] enter/Reset returned/recreate/exit` + `[ResetChurn]`
  lines (`:104,113,189-213`), early arming from DllMain via WM_TIMER
  (`PostFX_ArmDeviceResetHookEarly` `:294-303`), `StateContract_ReleaseDeviceBlocks`
  (`:174`), `PipelineState_DropStateBlockCache("device reset")` (`:184`), guard-state
  reset + `[PostFxLife] reset` (`:350-367`) - **row 9 done**
- shadow black-mass root-cause fix (`pipeline_state.cpp` 00:50Z): L3 shadow epoch
  invalidation `[StateCoh] l3 shadow invalidated` (`:129-142`), exported
  `PipelineState_DropStateBlockCache` (`:357-373`), world-baseline drop
  `StateBlockInvalidate()` + `PipeL3ShadowInvalidate("world baseline")`
  (`:1434-1435`), device-readback L3 re-issue + `[PipeState] L3 drift` (`:391-432`),
  `[ShadowState]` stencil/depth probe (`:1358-1391`); `pipeDeviceStateSet` block
  filter (`:594-628`) is the c1 mechanism in `shadow-black-analysis.md:334` -
  rows 44/45/10 annotated
- sprite consensus device-authority fix (`spriteflush_consensus.cpp` 00:50Z): the
  DEVICE is the authority; `rw==drv!=dev` heals both cache legs, never the device
  (`:13-32,101-160`); read-validity leak guard seeds 0xFFFFFFFF and never repairs
  an unread leg (`:37-49,187-196,272`); unresolved split emits bounded
  `[SfConsensus]` (`:47,339`); re-applied on every flush
  (`spriteFlushShield.cpp:627,643`) - rows 50/52 annotated
- GodRays/HeightFog/Tonemap guards (00:50-00:54Z, CSOs rebuilt 00:51/00:54Z):
  GodRays NaN-safe degenerate guards, tap clamp + edge fade
  (`GodRays.hlsl:31-36,45-49,61-64,100-125`, CSO 00:51Z); HeightFog
  `saturate(depth)` + denom guard + clamped tau/fog (`HeightFog.hlsl:26-40,71,76-96,98-100`,
  CSO 00:51Z); TonemapPass/TonemapLUT toeStrength clamp to `[0.18,0.55]`
  (`TonemapPass.hlsl:113-123`, `TonemapLUT.hlsl:76-84,393-402`, CSO 00:54Z);
  `docs/reports/whiteout-timeline.md` (00:51Z) ranks DrawGodRays > DrawHeightFog >
  Bloom - rows 31/48/49/80 annotated
- row 14 ambient per-frame freeze: `GameAmbientThisFrame` is ONE value per game
  frame (frame tick `CTimer::m_snTimeInMilliseconds` `0xB7CB84`, per-channel max
  of game-owned `pAmbient`), exposed as `PipelineAmbientFrozenGameAmbient`
  (`pipeline_ambient.cpp:222,244-354`); the `skyL >= kNightSkyEnd` early-out is
  gone (`:583-587,609` `[PBR-Ambient] raw= final= game= floor=` receipt); ped side
  frame-keyed (`chars_ambient.cpp:9-12,30-65`) - **row 14 done** (dawn/night A/B
  run read is row 76/next run)
- ped owner order fixes: bounded `[PedOwnerOrder]` open/close/orphan_close
  receipts (`chars_contract.cpp:485-561`), ambient owner once per span ordered
  against the contract exit (`:482-561`), frame-boundary update
  (`chars_render.cpp:168-189`); analysis `docs/reports/ped-interior-flicker-analysis.md`
  (23:52Z) - rows 14/21/81 annotated
- WfStage instrumentation: `[WfStage]` per-stage whiteout bisect (arm + bounded
  per-stage luma + one-shot `armed` line) in `postfx_wfreceipt.cpp:164-303`,
  decls `postfx_internal.h:224-231`, sample sites
  `postfx_colourfilter_switch.cpp:89,352,371,375,383,431,472,476,495,502,509,514,519,523`
  and `postfx_colourfilter_modern.cpp:152-154,631-636` - rows 31/48/80 annotated
- docs landed this wave: `docs/reports/shadow-contract-ab-runsheet.md` (22:35Z),
  `next-run-probe-checklist.md` (22:33Z), `legacy-faithful-f1-f19-placements.md`
  (22:32Z), `ped-interior-flicker-analysis.md` (23:52Z), `whiteout-timeline.md`
  (00:51Z)
- legacy sync lanes in flight at 01:05Z: `postfx_colourfilter_modern.cpp` (00:53),
  `postfx_radiosity.cpp/.h` + `postfx_radiosity_body.cpp` + `postfx_radiosity_vcs.cpp`
  (00:54; F7/F8 at `:48,73-99`), corona (`coronaShield.cpp`/`corona_draw.cpp` 00:52,
  `main_lights.cpp` 00:50; W4/W5/W6/W8 gates), `shadowContract` legacy sync
  (`[LegacySync]` reconcile `shadowContract.cpp:1812-2130`, `shadowContract.h:78-92`,
  00:52); `postfx_temporal.cpp` (00:53) and `depthhook.cpp`/`depthPrepass.cpp` (00:52)
  also touched. Rows blocked by these lanes are flagged in the state block above.
- rows 3, 4, 6, 7, 8, 10, 15-17, 24, 27, 29, 32, 42-60, 63-79, 82, 85: no
  tree change recorded this wave (rows 63/78 stayed open on the remaining slim
  step; rows 46/47/49/57/59/60/66/71/78 stay `[blocked on postfx.cpp]`)

### Wave log 21:30-22:35 UTC

Completed this wave (11 rows newly marked `[done 2026-12-23 ...]`: 1, 2, 5, 11,
12, 13, 30, 34, 35, 41, 77; all other items are receipts/edits folded into
existing rows or new open rows, no new row unless named):

- row 1/5 `Renewed120` VEH AV root cause: `docs/reports/veh-av-renewed-rootcause.md`
  (22:02Z) - fault is `Renewed120.asi+0xD41D` reading `CCutsceneObject`-only
  fields `+0x17C`/`+0x180` past a plain `CObject` (pool stride `0x19C` vs
  `sizeof(CObject) 0x17C`), gated by `Renewed120.ini` `CutsceneSkeleton=1`; fix
  is `CutsceneSkeleton=0` (or upstream), skygfx not in the call chain - **rows 1
  and 5 done, verification run is row 79**
- row 2 shutdown AV `0x7F36C2` root cause + FIX: `docs/reports/shutdown-av-7f36c2.md`
  (21:56Z) pins `RwTexDictionaryDestroy(0x7F36A0)` on our `detailTxd` at detach;
  `releaseDetailResources` now skips the destroy and leaks `detailTxd` to the OS
  (`texdb_detail.cpp:14-15,220-235`, `[TexdbDetail] shutdown skip destroy ...
  detailTxd=%p` receipt), detach-policy comment updated (`main.cpp:825-836`) -
  **row 2 done**
- row 11 shadow contract gate fix: `ShadowContract_SessionEnabled` now returns
  true for an explicit `shadowContractEnable=1` even when the resolved
  `shadowMode` stays LEGACY (`shadowContract.cpp:296-312`, gate `:405-420`) -
  **row 11 done, runtime proof in row 27**
- row 12 static shadow callee hook: `ShadowContract_InstallStaticPass` hooks
  `0x708300` at entry with prologue/chain verification (`kStaticPassAddr`,
  `kStaticHead`, `shadowContract.cpp:1666-1700`, call `:1958`), static call sites
  diagnostic-only (`:1883-1884`), install receipt `static callee hooked`
  (`:1972-1976`) - **row 12 done**
- row 13 `Shadows_DecalOpacity` wiring: `ShadowContract_CompositeDecalColor`
  (`shadowContract.cpp:1001-1026`, call `:1152`, `[DecalOpacity]` `:1018`;
  definition `shadows.cpp:568`, decl `shadows.h:301`) - **row 13 done**, stale
  `shadows.cpp:540`/`shadows.h:291` citations corrected in rows 44/45
- row 30 sun shafts: exposure is now `config->godRaysExposure` with
  `kSunShaftsExposureDefault = 0.0034f` (`postfx_fx_passes.cpp:276-335`,
  `postfx_newfx.cpp:197`), `[FX] SunShafts armed+drawn` receipt (`:334`) -
  **row 30 done**
- row 34 `[TexDbMiss]` receipt: bounded `bldTexDbMissReceipt` (`buildingPipe.cpp:382-460`,
  calls `:1856,2295,2487,3725`) prints `site= tex= ctx= -> fallback=` - **row 34
  done** (fallback is the existing faketexinfo/white/skip-draw path)
- row 35 `ivGradeMask=0`: `ResolveIvGradeMask` returns `raw & IVG_ALL`
  (`postfx_ivgrade_draw.cpp:75-77`) and `DrawIVGrade` early-outs on no live bit
  (`:194-201`) - **row 35 done**
- row 41 `[BldBlack]` verdict: taxonomy `material-zero/no-texture/ambient-zero/
  black-tex/unknown` (`bld_receipts.cpp:814-882`), `why=`/`verdict=` + one
  counter bump per logged line (`:1111-1127`), `[BldBlackSum]` per-pipe summary
  (`:894-940`), PBR line `buildingPipe.cpp:3896` - **row 41 done**
- row 77 interop MD: `docs/reports/interop-contracts.md` (21:33Z) - **row 77 done**
- `[WhiteFrame]` real tonemap-input histogram landed in the slim moves:
  `FxPostWfTonemapInputSample` (`postfx_wfreceipt.cpp:156-165`) called pre-draw
  (`postfx_colourfilter_modern.cpp:592`), exit receipt prints `in p99/mean/clip`
  + `inValid=` + `bloomMipsCreated=` + `bloomMipMax=` (`postfx_wfreceipt.cpp:186`),
  cadence key fixed to the per-call counter (`postfx_receipts.cpp:442-456`) -
  rows 31/48 annotated, capture run is row 80
- shadow bias audit: `docs/reports/shadow-bias-model.md` (21:55Z) - 16-site
  inventory, exe truth (`0x859934`=0.06f, `0x8CD4F0`=2.0f, `0x8CD4EC`=2^-24,
  13 `D8 05 34 99 85 00` sites, z-hack wraps decals only), `shadowBiasModel`
  gate + `[ShadowBias]` receipt + R1/R2 runsheet; implementation lane in flight
  (no `shadowBiasModel` in `src/` yet) - row 26 annotated, run is row 82
- corona cone runsheet: `docs/reports/corona-cone-bisect-runsheet.md` (21:55Z)
  replaces the old five-key sheet with current keys/receipts/decision table;
  TFACTOR fields landed in the flush receipts (`spriteFlushShield.cpp:510-560`
  `[FlushDraw] ... tf=%08X`, `coronaShield.cpp:911-930` `[CoronaFlush] ... cop=
  aop= tf=%08X body=`) - row 29 annotated (still OPEN-PROBE, arms unrun)
- row 7 `DrawIVGrade` now lives in `postfx_ivgrade_draw.cpp:169-302` with the
  camera End/Begin inside `__try/__finally` (`:282-300`), `RwCameraBeginUpdate`
  failure receipt (`:298`) and frame-copy raster failure receipt (`:257`) -
  annotated, run in row 81
- row 22 citation correction: `ZState_Save`/`FxZfuncDriftReceipt` now live in
  `postfx_newfx.cpp:232-310` (grep `D3DRS_ZFUNC`); the moved TU is the file to edit
- rows 44/45 citation correction: `Shadows_DecalOpacity` is `shadows.cpp:568`
  (decl `shadows.h:301`), not `:540`/`:291`
- postfx slim state at 22:31Z: steps 16-29 landed as `postfx_colourfilter_modern.cpp`
  (21:29), `postfx_colourfilter_dispatch.cpp` (21:32), `postfx_fx_passes.cpp` /
  `postfx_fx_post.cpp` / `postfx_ivgrade_draw.cpp` (21:34-21:36), `postfx_depth.cpp`
  (21:51), `postfx_ssao.cpp` (21:54), `postfx_ssao_overhaul.cpp` (21:56),
  `postfx_smaa.cpp` (21:59), `postfx_smaa_init.cpp` (22:03), `postfx_smaa_pass.cpp`
  (22:05), `postfx_ibl.cpp` (22:07), `postfx_normal.cpp` (22:09),
  `postfx_pipechain.cpp` (22:27, registered `build/skygfx.vcxproj:305`),
  `postfx_pipechain_pass.cpp` (22:31, not yet registered); `postfx.cpp` = **1,778
  lines** at 22:31Z (was 7,169 at 21:27Z); deployed ASI 2,784,256 bytes (22:28Z);
  remaining steps 30-33 (`postfx_atmos.cpp`, `postfx_reset.cpp`,
  `postfx_colourfilter_switch.cpp`, `postfx_finaleffects.cpp`) - rows 63/78
  annotated
- rows 3, 4, 6, 8, 9, 10, 14, 15, 24, 27, 32, 42-60, 64-67, 69-76, 79-87: no
  tree change recorded this wave (rows 46/47/49/57/59/60/63/66/71/78 stay flagged
  `[blocked on postfx.cpp]` for the same reason)
- new rows appended as ids 79-87 (theme K): 79 Renewed120 gate verification run,
  80 white-frame capture run, 81 next-run probe checklist, 82 shadow bias model
  implementation + R1/R2 run, 83 legacyFaithful F1-F19 placement map, 84 SSAO
  shader lane, 85 dead-source inventory, 86 menu comment cleanup, 87 carry-over
  lane receipts (ragdoll_death / texalpha / bld_material)

### Wave log 21:05-21:30 UTC

Completed this wave (4 rows newly marked `[done 2026-12-23 ...]`: 18, 19, 20, 21;
rows 63/78 annotated; all other items are receipts/edits folded into existing rows
or docs, no new row unless named):

- `postfx` slim steps 11-15 landed: `postfx_radiosity_vcs.cpp` (21:02),
  `postfx_radiosity.cpp` (21:04), `postfx_radiosity_body.cpp` (21:07),
  `postfx_ivgrade_draw.cpp` (21:18), `postfx_colourfilter.cpp` (21:27, on disk and
  registered `build/skygfx.vcxproj:292`; `postfx_internal.h` seam comment at
  `:257-258`) - 16 TUs total at `build/skygfx.vcxproj:277-292`; `postfx.cpp` =
  **7,169 lines** at 21:27Z (was 9,007 at 20:59Z); next plan §3 step is 16
  `postfx_colourfilter_modern.cpp` (`postfx-slim-plan.md:108`) - **rows 63/78
  stay open, annotated**
- row 19 glass blend: `VehGlassAlphaState` 3-layer exact restore inside the
  `__finally` fence (`vehiclePipe.cpp:2405-2406,2529-2534`; `vehicle_glass.h:93,
  107,114`; `vehicle_glass.cpp:707,759`) + bounded `[Glass]` receipt
  (`vehicle_glass.cpp:784,823`) - **row 19 done**
- row 20 glass IBL parity: s3/c28 bound in the glass branch (`vehicle_glass.cpp:
  330-361,480`; sky-only c28 fallback comment `:253-258`) - **row 20 done**
- row 21 ped-white per-material resync: `chars_PedStage0Resync` per-material sweep
  + `chars_PedPostDrawCheck` (`chars_texture.cpp:89,448,486`), `[PedWhite]`
  extended (`chars_texture.cpp:69,359,424`), callers (`chars_render.cpp:732-749`,
  `main_ped.cpp:404,584`, decls `chars.h:56,61`); deployed ASI 2,780,160 bytes
  (21:24Z) - **row 21 done**
- row 18 paint composite shader audit: `main()` `saturate()` guards on the c22/c23
  loads and c44 weights (`shaders/ps/VehiclePBR_Modern.hlsl:511-513,523,709`) +
  ordered positive guards c3.x/c1.y/c1.w/c44.y (`:855-857`); main entry 1038->1036
  slots; the other 6 entries byte-identical; 113/0 shaders - **row 18 done**
- row 17 body-alpha classification: in flight on `vehiclePipe.cpp`; partial code on
  disk (`vehBodyAlphaReceipt` `:1799,1811`, `bodyAlphaClass` `:3230-3290`) - row
  stays open, not marked
- row 35: `DrawIVGrade`/`ResolveIvGradeMask` now live in `postfx_ivgrade_draw.cpp`
  (`:69,73-76`), `0` still returns `IVG_ALL` - row stays open, now flagged
  `[blocked on postfx.cpp]`
- `legacyFaithful` F1-F19 design doc `docs/reports/postfx-legacy-gates-design.md`
  (21:03Z) exists; `postfx.cpp` still has 0 `legacyFaithful` tests - row 71 stays
  blocked on the slim split
- docs: `docs/MASTER-TODO.md` refreshed (21:05Z); `SKYGFX_CAPABILITIES.md` written
  at `E:\dev(dave)\projects\sa_tuning_overhaul\SKYGFX_CAPABILITIES.md` (21:04Z)
- `[BldBisect]` harness still present in `buildingPipe.cpp` (`kBlackMassBisect`,
  comment `:2544` says default OFF); removal stays in flight - rows 65/74 unchanged

### Wave log 20:40-21:05 UTC

Completed this wave (row 38 marked `[done ...]` above; rows 23 and 62 were already
done at 20:40Z; all other items are receipts/edits folded into existing rows or
new open rows, no new row unless named):

- `sunShadow` skip receipts + interior gate: bounded `SunShadow_LogSkip` with
  `[SunShadow] skip reason=<name> (n=)` first 4 per reason (`sunShadow.cpp:91-146,
  542-553,714-718`); interior gate `SunShadow_InInterior()` reads `CGame::currArea`
  (`sunShadow.cpp:154-156`, used at caster `:542` and composite `:714`) - rows 23/62
  already done, row 69 annotated, A/B run is row 72
- `shadows` M2 migration: legacy fix install now lives in `shadows.cpp` behind
  `Shadows_InstallLegacyFixes()` (`shadows.cpp:14-17,1125`, call
  `main_hooks.cpp:528`, decl `shadows.h:183`) - **row 38 done**
- `postfx` slim steps 1-11 landed as 11 role TUs: `postfx_receipts`, `postfx_state`,
  `postfx_guard`, `postfx_utils`, `postfx_colorcycle`, `postfx_frontbuffer`,
  `postfx_luminance`, `postfx_ivgrade`, `postfx_newfx`, `postfx_fx_helpers`,
  `postfx_wfreceipt` (`build/skygfx.vcxproj:141,277-287`; mtimes 20:43-20:59);
  snapshot 20:59Z: `postfx.cpp` = **9,007 lines**; remaining plan steps are
  `postfx_radiosity_vcs.cpp` (plan §3 step 11) through step 33 - row 63 annotated,
  remainder is row 78
- `legacyFaithful` gates landed outside `postfx.cpp`: ped/chars
  (`main_ped.cpp:147,284-294`, `chars_contract.cpp:80-562`, `chars_ambient.cpp:232,
  341`, `chars_texture.cpp:87,313`, `chars_render.cpp:168,798-861`), building
  (`buildingPipe.cpp`, 49 hits), vehicle (`vehiclePipe.cpp:1783,2089,2184,3703,
  3790,3872,3915`), windows/state/shield (`zstate.cpp:10-17,49-191`,
  `corona_window.cpp`, `coronaShield.cpp`, `spriteFlushShield.cpp`,
  `shadowContract.cpp`, `interior_shadows.cpp`), water (`waterPipe.cpp:33-40,68,
  365`, `main_hooks.cpp:562-569`, `main_scene.cpp:1338-1340`, `main_lights.cpp:225-229`),
  temporal (`postfx_temporal.cpp`); no `legacyFaithful`/`lf()` gate exists in
  `postfx.cpp` yet (grep 0 hits) - row 70 annotated, F1-F19 gates are row 71
- `fp_upload` stale pairing fix: no republish of new counts against stale indices
  (`fp_upload.cpp:18,141,222`)
- `depthPrepass` `CreateDepthStencilSurface` Discard fix: `Discard=FALSE` on the
  depth-stencil create (`depthPrepass.cpp:225-243`, arg at `:240`) so a
  `Discard=TRUE` DS does not lose accumulated depth mid-frame - row 25 already done
- `state_profiles`/`statecontract` `SC_StencilEnable` phantom-slot fix: index 14 is
  the `SC_BASE_COUNT` hole (`statecontract.cpp:81-101`, `state_profiles.cpp:157-165`);
  `SC_StencilEnable`..`SC_ShadeMode` now sit at their enum indices 15..28 (the
  earlier packing put `D3DRS_STENCILENABLE` at 14 so `SC_StencilEnable` resolved to
  `D3DRS_STENCILFUNC`) - row 68 already done
- `buildingPipe` `bldConstHit` float-count fix: compare uses `count*4*sizeof(float)`
  (`buildingPipe.cpp:183-197`; store/invalidate `:199-214,216-228`)
- `vehiclePipe` 7 null/uninit fixes (`vehiclePipe.cpp`, unchanged from the
  20:05-20:25 log)
- `corona`/`sprite` shields additive re-assert: `coronaShield.cpp:287,415-424` and
  `spriteFlushShield.cpp:388-479,640` both re-assert `SP_AdditiveGlow` through
  `stateProfileValue` / `pipeDeviceStateSet`
- radiosity AO `uvScale`: `radiosityPS.hlsl:47,67` `aoUvScale` on the `s1` fetch -
  **row 61 already done**
- `diagnostics` logging reduction (-66% lines): PERF-scope parse-and-drop when the
  profiler is off + one-shot `[LogVol]` (`diagnostics.cpp:418,430-448,478-509`)
- `ivVignetteRadius` clamp: parse-time range `[0.05, 2.0]` + NaN guard
  (`main_config.cpp:879-907,1810-1817`) and draw-time clamp with one-shot
  `[IvVignette]` receipt (`postfx.cpp:2659-2680`); `ivGradeMask=0` still resolves to
  `IVG_ALL` (`postfx.cpp:2417-2420`) - row 35 stays open
- `dismember`/`ragdoll` addresses: `Fx_c::AddBlood` at `0x49EB00`
  (`dismember.cpp:81-89,857-859`; the old `0x4A9B50` was mid-instruction inside
  `FxManager_c::~FxManager_c` at `0x4A9AE0`); ragdoll hierarchy/pool/timestep
  addresses `0x734A40,0x7C51A0,0x7C5120,0xB74490,0xB7CB5C`
  (`ragdoll_death.cpp:35-39,59,73,1290`)
- state correction: row 69's postfx/vcxproj line citations are stale - caster
  `buildingPipe.cpp:3915-3936`, composite `postfx.cpp:6048`, release
  `postfx.cpp:6641`, vcxproj `:149,:303` today (`docs/reports/
  sunshadow-enable-runsheet.md:12-17`); the run sheet exists (20:34Z) and is the
  procedure for row 72
- open rows appended as ids 71-78 (theme J): 71 `legacyFaithful` F1-F19 postfx
  gates (blocked on slim split), 72 sunShadow enable A/B run, 73 block-grid bisect
  run, 74 magenta/yellow probes after next run, 75 `[CMP2]`/`[ShadowDark]` reading,
  76 FPS verification run, 77 interop MD, 78 postfx slim remaining steps

### Wave log 20:25-20:40 UTC

Completed this wave (rows 23 and 62 marked `[done ...]` above; all other items
are receipts/edits folded into existing rows or the wave-2 docs, no new row
unless named):

- `state_profiles` / `statecontract` `SC_BASE_COUNT` hole owned at index 14
  (`state_profiles.cpp:157-162` sentinel `0` at 14, stencil values at 15..28,
  index 29 `SC_TextureRaster` unowned; `statecontract.cpp:100-101,134-135`
  `FORCE_DWORD`/`rwRENDERSTATENARENDERSTATE` sentinels at 14; 30-column order)
- `bld_material` `[BldIblSamp]` dedupe: one receipt per distinct
  `(stage, tex, levels, min/mag/mip, addrU/V)` tuple capped at 64 seen + 8 per
  stage + 5 s periodic sample (`bld_material.cpp:152-200`)
- `depthPrepass` non-discardable depth-stencil kept (`depthPrepass.cpp:221-244,
  337-358` - already logged 20:05-20:25, unchanged here)
- `chars_contract` ambient-owner span-scoped + release before fault
  (`chars_contract.cpp:466,515`); `dismember` targets/frame/bone tags
  (`dismember.cpp:112,140,249-303`); `ragdoll_death` bone tags
  (`ragdoll_death.cpp:422-424,647-651`) - landed earlier in the wave and
  unchanged here
- `spriteFlushShield` `[SfFlushAdd]` flush-boundary additive re-assert from
  `SP_AdditiveGlow` via `stateProfileValue`, after the consensus repair
  (`spriteFlushShield.cpp:375,430-465,624-629`) plus `spriteflush_consensus`
  stage-0 canonical repair (`spriteflush_consensus.cpp:120,214-255`)
- `corona_window` `SPRITE_WIN_CORONAS` kept open (`corona_window.cpp:482,516`);
  `coronaShield` `[CoronaFlush]` s0 receipt (`coronaShield.cpp:834,901,1097`);
  `corona_draw` `[CoronaDrawPost]`/`[CoronaSrc]`/`[CoronaStage0]` receipts
  (`corona_draw.cpp:121,185,557,638`)
- `radiosityPS` `[RadAOC]` c2 `{strength,floor,power,reserved}` receipt + `c2.zw`
  uv scale, CSO rebuilt (`shaders/ps/radiosityPS.hlsl`, `resources/cso/
  radiosityPS.cso`, `postfx.cpp:2196`) - **row 61 already done**
- `vehiclePipe` / `vehicle_state` / `buildingPipe` audits (unchanged from the
  20:05-20:25 log); `diagnostics` PERF-scope log reduction: profiler-off PERF
  lines are parse-and-dropped, no ring entry / format / write
  (`diagnostics.cpp:430-448`) + one-shot `[LogVol]` (`diagnostics.cpp:418,509`)
- `pipeline_transform` receipts/guards: `[CamInfo]`, `[WVP]` ortho repair +
  driver projection desync, `[CamSwap]`, `[WVPCache]`, `[PipeXf]` WVP sanity
  (`pipeline_transform.cpp:240-263,329-330,354-355,404-419,450-451,459-473`)
- `sunShadow` wiring landed: `sunShadow.h/.cpp` in `build/skygfx.vcxproj:149,302`;
  `sunShadowEnable` INI key parse/clamp/write + `SunShadow_SetEnabled`
  (`main_config.cpp:525-529,2116-2118,2411-2412,2468,3110`); caster call
  (`buildingPipe.cpp:3919-3934`); composite (`postfx.cpp:6556`); release
  (`postfx.cpp:7149`) - **rows 23 and 62 done**
- `postfx` slim step state: `postfx_internal.h` + `postfx_state.cpp` landed and
  in vcxproj (`build/skygfx.vcxproj:142,278`), `postfx.cpp` includes
  `postfx_internal.h` (`postfx.cpp:7`), `postfx.cpp` = 11,753 lines at 20:40Z
  (`postfx_state.cpp` mtime 20:30) - **row 63 stays open, step 3 in flight**
- `shadowContract` `[CMP2]` composite probe landed: bounded full-draw composite
  read of blend/src/dst/zen/zw/zf/stencil/op + 16-draw budget
  (`shadowContract.cpp:1398-1452,1541`; read-only install when contract off
  `:1802`) - **row 24 OPEN-PROBE (read pending)**
- docs refreshed: `docs/reports/corona-square-analysis.md` (20:16Z),
  `docs/reports/pink-yellow-halo-analysis.md`, `docs/reports/blockgrid-receipts.md`,
  `docs/reports/black-mass-owner-map.md` - analysis only, no bisect run
- `postfx slim remaining steps` are tracked by row 63 (no duplicate row added);
  new rows 69 (sunShadow enable A/B, OPEN-PROBE) and 70 (`legacyFaithful`
  steps 1-5) appended in theme J

### Wave log 20:05-20:25 UTC

Completed this wave (no new queue row of their own unless named; rows 61 and 68
are the two marked `[done ...]` above):

- `depthPrepass` 4 fixes: non-discardable depth-stencil (stencil-less formats
  preferred, `D24S8`/`D16` fallback only) (`depthPrepass.cpp:221-244,337-358`)
- `chars_contract` ambient-owner imbalance fix (`chars_contract.cpp:466,515`)
- `dismember` targets/frame/bone tags (`dismember.cpp:112,140,249-303`)
- `ragdoll_death` bone tags (`ragdoll_death.cpp:422-424,647-651`)
- `vehiclePipe` 7 null/uninit fixes (`vehiclePipe.cpp`)
- `vehicle_state` null guards (`vehicle_state.cpp`)
- `buildingPipe` 7 classes incl `bldConstHit` `count*4` cache fix
  (`buildingPipe.cpp:170,216,227`)
- `spriteflush` consensus `rwdrv` + stage0 canonical repair
  (`spriteflush_consensus.cpp:120,214-255`)
- `corona_window` keeps `SPRITE_WIN_CORONAS` open (`corona_window.cpp:482,516`)
- radiosity AO uv scale + `[RadAOC]` receipt - **row 61 done**
  (`radiosityPS.hlsl:1-66`, `postfx.cpp:2303-2318`)
- `main_config` audit fixes: Vanilla preset colorFilter bypass, wrong-slot
  writes, `readfloat` NaN guard, path OOB (`main_config.cpp:242-291,326,648-653`)
- `menu` tooltips/comments (`menu_sections.cpp:303,362,865`)
- `shadowContract` `kSvColumnName` sentinel + ColorWrite ALL comment - **row 68
  done** (`shadowContract.cpp:831-834,1182`)

Left open with the new evidence: row 62 (`sunShadow` still unwired:
0 entries in `build/skygfx.vcxproj`, no `SunShadow_` call in `buildingPipe.cpp`),
row 63 (`postfx.cpp` = 11,881 lines at 20:25Z, steps 2-33 unapplied),
rows 64-67 (`docs/reports/blockgrid-receipts.md` and
`docs/reports/corona-square-analysis.md` landed as analysis only - no bisect
run, no fix applied).

---

Snapshot: 2026-12-23. Tree `C:\Dev\shaisse_hub\skygfx_plus`.
Purpose: one ranked queue of 78 lanes (rows 1-40 cite existing report sections;
rows 41-60 in theme I are the Dec 23 classes A-I and are `[NEW]`; rows 61-78 in
theme J are the wave-2 items + the 20:25-20:40 and 20:40-21:05 follow-ups). It is a queue,
not a plan: a lane that lands a row appends
`[done <date> <report>]` to that row and adds the receipt to the report it cites.

Evidence tags follow the source report (`[V]` source/log/exe verified, `[M]`
measured pixels, `[INF]` inference, `[U]` unverified). `[NEW]` marks a row that
is proposed here and has no owning report section yet.

Current state folded in (as of 2026-12-23):

- `[BldBisect]` in `buildingPipe.cpp` was read in the 16:36 run (all post-startup
  cycles `blackFrac 0.00`) and another lane is turning it off. Do not dispatch a
  harness-editing lane on `buildingPipe.cpp` while that lands.
- `SP_ShadowVolume` in `statecontract.cpp` and `shadows-master.md` §2.2 were
  corrected to the exe truth: blend TRUE `ZERO/ONE`, ColorWrite `ALL`, masks
  `0xFFFFFFFF`, composite `LESSEQUAL` ref 1.
- `Shadows_DecalOpacity` exists (`src/render/shadows.cpp:540`, decl `shadows.h:291`)
  but is **not** wired into `shadowContract.cpp` (§2.2 composite path).
- Shadow module M2 landed at 20:36Z: legacy fix install moved into `shadows.cpp`
  behind `Shadows_InstallLegacyFixes()` (`shadows.cpp:14-17,1125`, called from
  `main_hooks.cpp:528`, decl `shadows.h:183`). M3 contract absorption is still open
  (`shadows-master.md`).
- `src/render/sunShadow.h/.cpp` (M1 sun-shadow map) is **wired** and gated:
  `build/skygfx.vcxproj:149,303`, `Config sunShadowEnable`
  (`main_config.cpp:525-529,2116-2118,2411-2412,2468,3110`), caster
  (`buildingPipe.cpp:3915-3936`), composite (`postfx.cpp:6048`), release
  (`postfx.cpp:6641`; correction: the 20:40Z rows 23/62/69 citations
  `:3919-3934`, `:6556`, `:7149` are stale - see
  `docs/reports/sunshadow-enable-runsheet.md:12-17`), skip receipts
  `SunShadow_LogSkip` (`sunShadow.cpp:91-146,542-553,714-718`), interior gate
  `SunShadow_InInterior` on `CGame::currArea` (`sunShadow.cpp:154-156`); default
  INI stays `0`; the enable A/B run is rows 69/72.
- `legacyFaithful` (row 70): gates landed in ped/chars, buildingPipe, vehiclePipe,
  zstate/coronaShield/spriteFlushShield/shadowContract/interior_shadows, water,
  postfx_temporal; **no** gate exists in `postfx.cpp` yet (F1-F19 unapplied,
  blocked on the slim split, row 71; design doc
  `docs/reports/postfx-legacy-gates-design.md` landed 21:03Z).
- PostFX slim-down: steps 1-15 landed as 16 role TUs - `postfx_receipts.cpp/.h`,
  `postfx_state.cpp`, `postfx_guard.cpp`, `postfx_utils.cpp`, `postfx_colorcycle.cpp`,
  `postfx_frontbuffer.cpp`, `postfx_luminance.cpp`, `postfx_ivgrade.cpp`,
  `postfx_newfx.cpp`, `postfx_fx_helpers.cpp`, `postfx_wfreceipt.cpp`,
  `postfx_radiosity_vcs.cpp`, `postfx_radiosity.cpp`, `postfx_radiosity_body.cpp`,
  `postfx_ivgrade_draw.cpp`, `postfx_colourfilter.cpp`
  (`build/skygfx.vcxproj:141,277-292`); plan doc
  `docs/reports/postfx-slim-plan.md` (33 move steps + `postfx_internal.h`);
  snapshot 21:27Z: `postfx.cpp` = **7,169 lines** (was 9,007 at 20:59Z); remaining
  plan steps are `postfx_colourfilter_modern.cpp` (plan §3 step 16) through step 33
  (row 63 progress, remainder is row 78). `postfx.cpp` stays serialized.
- Glass blend + IBL parity landed 21:30Z (rows 19/20 done): `VehGlassAlphaState`
  restore inside the glass `__finally` (`vehiclePipe.cpp:2405-2406,2529-2534`) and
  s3/c28 read+bound in the glass branch (`vehicle_glass.cpp:330-361,480`).
- Ped-white per-material resync landed 21:30Z (row 21 done):
  `chars_PedStage0Resync` sweep + `chars_PedPostDrawCheck`
  (`chars_texture.cpp:89,448,486`), `[PedWhite]` extended (`chars_texture.cpp:
  69,359,424`); deployed ASI 2,780,160 bytes (21:24Z).
- Paint composite shader audit landed 21:30Z (row 18 done):
  `shaders/ps/VehiclePBR_Modern.hlsl:511-513,523,709,855-857`; main 1038->1036
  slots, other 6 entries byte-identical, 113/0 shaders.
- 2026-12-23 16:36 run (orchestrator receipt): **50x VEH AV READ eip=5B94D41D
  fault=0x23 during gameplay** + **1x eip=0x7F36C2 at shutdown**; 47 dumps present.

Ranking rule: crash/kill blocks a playthrough first, then highest-frequency
visible classes (`issue-ranking.md` §2, §4.2), then structural work.

---

## A. Crash / kill (blocks a playthrough)

| id | area | file(s) | why (cited) | proof required | size |
|---|---|---|---|---|---|
| 1 | VEH AV READ `eip=5B94D41D fault=0x23` (50x) | `vehiclePipe.cpp`, `vehicle_env.cpp`, `vehicle_state.cpp` | 16:36 run receipt: 50x VEH AV during gameplay; `launch-failure-master.md` §4 #5 pins the CAR_GTAIV vehicle draw as the death site and §2.1 lists the `Renewed120` AV family (47 dumps). [done 2026-12-23 external `Renewed120.asi` bug, skygfx not in the call chain: `docs/reports/veh-av-renewed-rootcause.md` (22:02Z) - Renewed reads `CCutsceneObject`-only `+0x17C`/`+0x180` past a plain `CObject`, fault `+0xD41D` on `[entity+0x180]+0x18`; gated by `Renewed120.ini` `CutsceneSkeleton=1`; mitigation `CutsceneSkeleton=0`; verification run is row 79] | Unthrottled `[VehIV]` + `[VehIVpost]` pair and a frame-tail receipt per run; dump parsed with `crash-dump-signatures.md` (module list + faulting EA); A/B `vehiclePipe=CAR_PS2` (`iv-settings-audit.md` §2 K1 test 1) and `Renewed120.asi` renamed (`launch-failure-master.md` §3.2 #21). | M |
| 2 | Shutdown AV `eip=0x7F36C2` (1x) | `src/core/main.cpp` detach path (`crashhandler.cpp`) | 16:36 run receipt: single shutdown AV; `launch-failure-master.md` §1 step 7 records no surviving run writing a detach block, so shutdown is not yet receipted. [done 2026-12-23 root cause `RwTexDictionaryDestroy` (`0x7F36A0`) on `detailTxd` at detach (`docs/reports/shutdown-av-7f36c2.md`, 21:56Z); FIX landed - `releaseDetailResources` skips the destroy and leaks `detailTxd` to the OS (`texdb_detail.cpp:14-15,220-235`, `[TexdbDetail] shutdown skip destroy ...` receipt) + detach-policy comment (`main.cpp:825-836`); expect 0 `VEH[` at `007F36C2` on next clean exit] | `[HANG]`/detach receipt on clean exit; dump with module list; confirm whether it sits in the 0x7F.. RW D3D9 range (`impl` family) or a probe/fail-fast path. | S |
| 3 | G1 NULL window/media globals (`0xC920D8`, `0xC17054`) | `main_guards.cpp`, `src/core/main.cpp` | `launch-failure-master.md` §2.1 (23 dumps `+0x3480DB`, 4 `+0x346929`) and §4 #1 rank this the highest-confidence crash class; guard exists at `main.cpp:5842` but was not installed in the 17:53 run (§3.2 #1). | Log `[0xC920D8]` and `[0xC17054]` on WndProc entry and at the read site; confirm `probe-install` / guard hit line in a run with the guard shipped. | S |
| 4 | FAILFAST probe blind spot (`TERM only`) | `src/core/crashhandler.cpp:443-448` | `launch-failure-master.md` §3.2 #7 and R120 §3: the ntdll stub did not start with `0xB8`, so fail-fast deaths are invisible. | `probe-install TERM+FAILFAST` line in the log; then a run where a kill is distinguishable from a hang. | S |
| 5 | Silent vanish vs `Renewed120` (A/B) | `vehiclePipe.cpp` hook sites, INI only | `launch-failure-master.md` §3.2 #21 and §4 #2: the medium-confidence vanish mode is Renewed-class fail-fast; both hook `0x53DDD6`, `0x53E0BE`, `0x53E9F9`. | Vanish reproduced with `Renewed120.asi` renamed, then one shadow feature at a time (`CarStencilEachFrame`, `SmoothCarShadows`, `StaticShadowFix`, `LightsEveryFrame`). [done 2026-12-23 root cause report `docs/reports/veh-av-renewed-rootcause.md` (22:02Z): the AV family is Renewed's own `CutsceneSkeleton=1` feature (`Renewed120.asi+0xD41D`, `CCutsceneObject` tail read on a non-cutscene object); the 1-key A/B (`CutsceneSkeleton=0` -> 0 `VEH[` at `+0xD41D`) is row 79] | S |
| 6 | IV vehicle pairing K1 (IV PS + PBR VS) | `vehiclePipe.cpp:291-562`, `iv_mode.cpp` | `iv-settings-audit.md` §2 K1: IV PS frozen CSO paired with `vehiclePBRVS`; `[VehIV]` is the last line before every vanish. | `ivVehicle=1` with `vehiclePipe=CAR_PS2` and `ivMode=0` (`iv-settings-audit.md` §2 K1 test 2) and a `[VehIV]` without `[VehIVpost]` under `postfxDumpDebug=1`. | M |
| 7 | `DrawIVGrade` camera End/Begin K2 | `postfx.cpp` (`DrawIVGrade`) | `iv-settings-audit.md` §2 K2: `RwCameraEndUpdate` (:4794) outside SEH, unchecked `RwCameraBeginUpdate`, DEFAULT-pool copy raster; reset window matches the death window. [progress 2026-12-23 22:35Z: `DrawIVGrade` now lives in `postfx_ivgrade_draw.cpp:169-302` with the camera End/Begin inside `__try/__finally` (`:282-300`), `RwCameraBeginUpdate` failure receipt (`:298`) and frame-copy raster failure receipt (`:257`); verification run is row 81] | `ivTone=0` + IV pipes (`iv-settings-audit.md` §2 K2 test 1); alt-tab/resolution change with IV ON; look for `DrawIVGrade: frame-copy raster create failed`. | M |
| 8 | Hang family D4 CV wait / D1 NtReadFile | `postfx.cpp` (PostFX draws), `crashhandler.cpp` | `launch-failure-master.md` §2.2: D4 blocks in `SleepConditionVariableSRW` from `DrawFinalEffects` via the Vulkan wrapper; D1 blocks in `NtReadFile` (`gta_sa+0x42B44A`, handle `0xBC4`). [blocked on postfx.cpp: PostFX draws serialized behind slim] | `skygfx_hang_*.dmp` + `[HANG]` with a matching `skygfx.pdb` (§3.2 #19); for D1 log the file at the read wrapper and check E: volume health. | M |
| 9 | Signature A `0x3F9A3C` post-HEAD recurrence | Reset path (`postfx.cpp` `OnDeviceReset`), no live `hook_Reset` | `launch-failure-master.md` §3.2 #3: one instance fixed by `fix-21`; post-HEAD recurrence open; `[RESET]` instrumentation was in the removed depthhook (`MASTER-TODO.md:80`). [done 2026-12-24 Reset re-instrumented in a non-deferred TU + lifecycle fixes: `postfx_reset.cpp` release-only Reset hook (`:25-77,101-213`), `[RESET] enter gen=`/`[RESET] Reset returned hr=`/`recreate`/`exit` (`:104,191,195,213`) + `[ResetChurn]` (`:113`), early arm from DllMain WM_TIMER (`PostFX_ArmDeviceResetHookEarly` `:294-303`), `StateContract_ReleaseDeviceBlocks` (`:174`), `PipelineState_DropStateBlockCache("device reset")` (`:184`), guard-state reset + `[PostFxLife] reset` (`:350-367`); run read is row 81/next run] | Re-instrument Reset in a non-deferred module; non-zero `post: hr=` or non-NULL `pre-call alive:` plus `grep "\[RESET\]" skygfx_dbg.log \| tail -40`. | M |

## B. Black-mass (highest-frequency visible class)

| id | area | file(s) | why (cited) | proof required | size |
|---|---|---|---|---|---|
| 10 | M1 discriminator run (baseline / `BUILDING_PS2` / `stencilShadows=0`) | INI only, receipts in `buildingPipe.cpp`, `shadowContract.cpp` | **[OPEN-PROBE]** `issue-ranking.md` §2 #1 and §4.3: BLACK-MASS ~64 captures, 4 of 5 newest; `black-mass-consolidation.md` §4 and `shadows-master.md` §4.1 give the one-run matrix. `[BldBisect]` was read in the 16:36 run (`blackFrac 0.00`) and is being removed by another lane. [blocked on shadowContract legacy-sync lane 01:05Z: `[LegacySync]` reconcile in flight in `shadowContract.cpp` (00:52Z, `:1812-2130`); `pipeline_state.cpp` L3-shadow/StateBlock coherence fix landed 00:50Z (`[StateCoh]` `:129-142`, baseline drop `:1434-1435`)] [progress 2026-12-24 01:56Z: run on build 2,837,504 - black wedges/black buildings still dominant; `[CMP2]` 123/150 volume-state re-interpreted via RW3.6 deferred dirty-list semantics (samples the last flushed state before DrawRect; NOT proof of swallowed writes - rows 88/92); `[LegacySync]` fixes 1-4 states at pass entry; `[StateCoh] alpha-exit restore!=pin` vtx/ref/fn drift; `[BldBlack] pipe=sphere verdict=unknown` with clean inputs - black sphere probe is row 91] | One deterministic daylight corner (B10 Las Colinas or `urgshCWK76`) in three runs; read `[BldBlack]`, `[ShadowState] bld_shadow_in/out`, `[SV-SUM]`; mass gone in A vs B vs neither decides (a)/(b)/(d/e). | S |
| 11 | Make `SP_ShadowVolume` actually enter (`entered=0` today) | `shadowContract.cpp:997` (`StencilPass_hook`) | `issue-ranking.md` §2 #2: `[SV-IN] ... cfg=1 active=0 entered=0` [V]; the span is refused before `SP_ShadowVolume` is applied; `shadows-master.md` §2.2 now matches the exe (blend ZERO/ONE, ColorWrite ALL, masks 0xFFFFFFFF). [done 2026-12-23 enter gate fixed: `ShadowContract_SessionEnabled` honours an explicit `shadowContractEnable=1` even when the resolved `shadowMode` stays LEGACY (`shadowContract.cpp:296-312`, gate `:405-420`); runtime proof `[SV-PROF] applied=1` / `[SV-SUM] entered>0` is row 27] | `[SV-PROF] applied=1` and `[SV-SUM] applied=1 entered>0` in a run; then A/B the same corner with the volume on/off. | M |
| 12 | Shadow-decal skipped site A `0x53E0C3` -> hook callee `0x708300` | `shadowContract.cpp` (hook install + `SP_ShadowDecal`) | `issue-ranking.md` §2 #3: site A skipped because `0x53E0C3` is owned by SilentPatch at runtime; `launch-failure-master.md` §1 step 3 shows the skip in every run. [done 2026-12-23 callee hooked: `ShadowContract_InstallStaticPass` hooks `CShadows::RenderStaticShadows` at entry `0x708300` with prologue/chain check (`kStaticPassAddr`, `kStaticHead`, `shadowContract.cpp:1666-1700`, call `:1958`); both static call sites are diagnostic-only (`:1883-1884`); install receipt prints `static callee hooked` (`:1972-1976`)] | `[ShadowContract] install done: 4/4 sites hooked` (callee hook) and a car-skirt A/B frame before/after. | M |
| 13 | Wire `Shadows_DecalOpacity` into the shadow composite | `shadowContract.cpp` (composite path), `shadows.cpp:540-568`, `shadows.h:291` | The helper exists in `shadows.cpp:540` and has **no caller** in `shadowContract.cpp`; `shadows-master.md` §1 ranks class A/C ("too dark / not blending") as one family and §5 #3 asks to pin the composite blend. [done 2026-12-23 wired: `ShadowContract_CompositeDecalColor` calls it (`shadowContract.cpp:1001-1026`, call site `:1152`, `[DecalOpacity]` receipt `:1018`; definition now `shadows.cpp:568`, decl `shadows.h:301`); runtime `[SV-CMP]`/A/B read in rows 27/75] | `SP_ShadowDecal` composite draw uses the opacity function; `[SV-CMP]` shows the same blend/zwrite columns and a decal A/B is softer, not opaque (B10 skirt). | M |
| 14 | NIGHT-CRUSH ambient early-out | `pipelinecommon.cpp:264-274` | `issue-ranking.md` §2 #4: ~25 captures, PBR ambient 0.202 vs game `pAmbient` 0.306 at dawn [V]; `black-mass-consolidation.md` §2.3 (M3 night frames) keeps this separate from M1. [done 2026-12-24 ambient per-frame freeze + early-out removed: `GameAmbientThisFrame` is ONE value per game frame keyed on `CTimer::m_snTimeInMilliseconds` (0xB7CB84), per-channel max of game-owned `pAmbient` (`pipeline_ambient.cpp:222,244-354`), exposed as `PipelineAmbientFrozenGameAmbient` (`:352`); the `skyL >= kNightSkyEnd` early-out is gone (`:583-587`) and the `[PBR-Ambient] raw= final= game= floor=` receipt landed (`:609`); ped side frame-keyed (`chars_ambient.cpp:9-12,30-65`); dawn/night A/B run read still owed (next run / row 76)] | Drop the `SkyLuminance() >= kNightSkyEnd` early-out and max against `GameAmbientThisFrame()`; A/B dawn/night frame, `[PBR-Ambient] raw/final` shows a raise-only change. | S |
| 15 | BLOCK-GRID mosaic bisect (sev 5, out of 30-min batch) | `postfx.cpp` (`Radiosity_VCS`/low-res buffer), `main_config.cpp` | `issue-ranking.md` §3: 2-capture class, ready bisect `grainEnable` -> `radiosityEnable` -> `ssaoEnable` -> `smaaEnable`; `baseline-parity-postfx.md` §1 radiosity rows are the three reimplemented paths. [blocked on postfx_radiosity lane 01:05Z: `postfx_radiosity*.cpp` legacy sync in flight (00:54Z); `[blocked on postfx.cpp]` for step 33 `postfx_finaleffects.cpp`] [progress 2026-12-24 01:56Z: run on build 2,837,504 still shows block-grid black squares with colored dots; radiosity legacy-sync lane and step 33 landed 01:09-01:10Z so the bisect sheet (row 73) is unblocked] | One frame at the S9/S10 corner per lever; the mosaic disappears at one lever and the matching `[Radiosity*]`/`[SMAASum]` receipt changes. | S |

## C. Materials / paint

| id | area | file(s) | why (cited) | proof required | size |
|---|---|---|---|---|---|
| 16 | VEH-PAINT `vehPrelightFallback` clamp (IV branch) | `vehiclePipe.cpp:1746-1748` | `issue-ranking.md` §2 #7 and §4.3: ~33 captures, 3 new frames; deployed INI sets the fallback to 0, disabling the only shade-side lift; `085ndh4Vj8` is a decal-correct control. [done 2026-12-23 clamp + `[VehPrelight]` receipt in `vehiclePipe.cpp:297,2012`] | Clamp to `>= 0.15`; same car/corner before/after; `[VehPrelight]`/receipt shows a non-zero floor. | S |
| 17 | Body-alpha classification not ported (TAC + paint markers + c48.w) | `vehiclePipe.cpp:2827-2829`, `vehicle_state.cpp` | `MASTER-TODO.md` §3 (2026-12-20 fold-in): see-through/dissolving body panels; `vehicle-parity-deltas.md`. [in flight 2026-12-23 21:30Z: `vehBodyAlphaReceipt` (`vehiclePipe.cpp:1799,1811`) and `bodyAlphaClass` classification (`:3230-3290`) on disk; lane not yet reported] [progress 2026-12-24 01:05Z: `vehiclePipe.cpp` unchanged since 22:31Z; adjacent TACveh flood cut landed 22:31Z (`[TACvehSum]` `texalpha.cpp:23-26,84`, set-index hash mix `:42-51`, budgeted `[TACveh]` `vehicle_state.cpp:31-50,78-96`) - row 87 done, row 17 code unchanged] | A body panel with alpha 0 / paint-marker alpha renders correctly; receipt prints the chosen class per material. [progress 2026-12-24 07:15Z: TACveh/PBRConst flood cut v2 landed (`vehicle_state.cpp:31-136,792-808`, `texalpha.cpp:23-94`, 07:13-07:14Z); Q26 still open - `texalpha.cpp:138-143` computes/logs `dxtA` but the building policy only consults format-only `bldTexFormatCarriesAlpha` (`buildingPipe.cpp:4333`), classifier verdict not consumed (`overnight-run-report.md` §3)] | M |
| 18 | Paint composite: additive env with weight + contrast cap | `shaders/ps/VehiclePBR_Modern.hlsl:380-390` | `MASTER-TODO.md` §3 fold-in; env REPLACES paint at grazing instead of additive env with cap. [done 2026-12-23 paint composite shader audit: `main()` `saturate()` guards on c22/c23 loads + c44 weights (`VehiclePBR_Modern.hlsl:511-513,523,709`), ordered positive guards c3.x/c1.y/c1.w/c44.y (`:855-857`), main entry 1038->1036 slots, other 6 entries byte-identical, 113/0 shaders] | Same car at grazing angle A/B; no energy gain above 1 (criterion in `upgrade-ladder.md` §2.2 U2 / §4 U2). | M |
| 19 | Glass draw never forces `ALPHABLENDENABLE` nor restores the alpha-test bundle | `vehiclePipe.cpp:2857-2984` | `MASTER-TODO.md` §3 fold-in: black windows on alpha 255/0 meshes; glass block sets alpha test only at `:2984`. [done 2026-12-23 `VehGlassAlphaState` 3-layer exact restore inside the `__finally` fence (`vehiclePipe.cpp:2405-2406,2529-2534`; `vehicle_glass.h:93,107,114`; `vehicle_glass.cpp:707,759`) + bounded `[Glass]` receipt (`vehicle_glass.cpp:784,823`)] | `[Glass]` receipt shows blend forced TRUE during the glass draw and the full 3-layer bundle restored after; glass A/B frame. | M |
| 20 | Glass IBL sky mix not ported (s3/c28 in glass branch) | `vehiclePipe.cpp:2467-2476` | `backlog-100.md` §J / `MASTER-TODO.md` §5b (L39 note): `Glass_Vehicle.hlsl` reads only s0/s1 plus c0/c1/c22/c23/c25-c27. [done 2026-12-23 s3/c28 read+bound in the glass branch (`vehicle_glass.cpp:330-361,480`; sky-only c28 fallback comment `:253-258`)] | s3 cubemap + c28 bound in the glass branch; glass A/B with sky reflection visible. | M |
| 21 | PED-WHITE: per-material resync + extended `[PedWhite]` receipt | `entities/chars.cpp:924, 1527-1534`, `chars_contract.cpp` | `issue-ranking.md` §2 #5: ~22 captures, 9 P1-P9 patches applied yet peds still white [V]; `pedwhite-master.md` §4 ranks `gpWRas/gpWD3D`, `matD3D`, `postDev` as the cheapest discriminator; U9 partial (`pedwhite-master.md` §2). [done 2026-12-23 `chars_PedStage0Resync` per-material sweep + `chars_PedPostDrawCheck` (`chars_texture.cpp:89,448,486`), `[PedWhite]` extended (`chars_texture.cpp:69,359,424`), callers `chars_render.cpp:732-749`, `main_ped.cpp:404,584`, decls `chars.h:56,61`; deployed ASI 2,780,160 bytes 21:24Z] | Re-run `chars_PedStage0Resync(atomic)` after the per-material bind loop (or latch `m->texture`); one A/B with `pedTexResync=0`; `[PedWhite]` now prints `gpWRas/matD3D/postDev`. | M |

## D. Shadows

| id | area | file(s) | why (cited) | proof required | size |
|---|---|---|---|---|---|
| 22 | Restore `ZFUNC` in the fullscreen-pass save/restore (VP-3) | `postfx.cpp:4375, 3817-3827` | `shadows-master.md` §5 #1: the only L2-only `ZFUNC=ALWAYS` writer is `FxProfileFullscreenPass`; the live drift `0x200/0x400/0x100` is observed at shadow entry (§3). [done 2026-12-23 ZFUNC added to `ZState_Save`/`FxZfuncDriftReceipt` (`postfx.cpp:4409,5021-5051`; moved in slim step 8 - now `postfx_newfx.cpp:232-310`)] | `ZFUNC` added to the save/restore list; `[ShadowState] shadow_state ... drift=0x000` before/after the volume draw. | S |
| 23 | Wire `sunShadow` M1 (Config, caster/composite call sites, vcxproj) | `render/sunShadow.h/.cpp`, `core/main_config.cpp`, `build/skygfx.vcxproj` | Module exists (`sunShadow.cpp:430,596` already gate on `config->sunShadowEnable`), but is not called or built; `shadows-master.md` §5 #12 (PP-11) is the M1-M4 plan. [done 2026-12-23 `sunShadow.h/.cpp` in `build/skygfx.vcxproj:149,302`; `sunShadowEnable` key + `SunShadow_SetEnabled` (`main_config.cpp:525-529,2116-2118,2411-2412,2468,3110`); caster `buildingPipe.cpp:3919-3934`; composite `postfx.cpp:6556`; release `postfx.cpp:7149`; enable A/B run tracked as row 69] | `sunShadow.cpp` in vcxproj, `makePS`/RT receipts on; sun map off = identical frame, on = shadow visible without PCF in the PBR shaders (`upgrade-ladder.md` §4 U4 criterion 1). | L |
| 24 | Pin composite blend + extend probe to SRCBLEND/DESTBLEND/BLENDOP (VP-2) | `shadowContract.cpp` (`DrawRect_hook`, `[SV-CMP]`) | **[OPEN-PROBE]** `shadows-master.md` §5 #3: one line of state + three probe fields turns "black slab" into a measurement; composite row §2.1. Probing landed: `[CMP2]` bounded composite probe reads blend/src/dst/zen/zw/zf/stencil/sref/smask/op (`shadowContract.cpp:1398-1452,1541` at 21:05Z; moved by the 21:30Z edits to `:1587-1760`, receipt `:1724`, install `:1739`, contract-off install `:1997`), read-only install when contract is off; the run read is pending. [blocked on shadowContract legacy-sync lane 01:05Z: `[LegacySync]` landings in `shadowContract.cpp` (00:52Z) - probe install lines (`:1587-1760` etc.) must be re-grepped after that lane lands] [progress 2026-12-24 01:56Z: run on build 2,837,504 read `[CMP2]` 123/150 volume-state; re-interpreted via RW3.6 deferred dirty-list semantics - `[CMP2]` samples the last flushed state before DrawRect, so volume-state is a pre-flush read, NOT proof of swallowed composite writes (rows 88/92); `[LegacySync]` fixes 1-4 states at pass entry] [progress 2026-12-24 07:15Z: Q33 landed - `[CMP2]`/`[CMP2-POST]` paired `rw/drv/dev/pend` read, emitted only while the deferred queue is non-empty (`shadowContract.cpp:1707-1722`, `overnight-run-report.md` §2.5); run read is morning probe MP6 (`morning-probe-checklist.md`)] | `[SV-CMP]` prints `sr/ds/op` at the composite; state matches `SP_ShadowDecal`; same corner before/after. | S |
| 25 | Depth prepass receiver coverage for vehicles (PP-1/PP-9) + VPOS compile test | `depthPrepass.cpp`, `vehiclePipe.cpp`, `shadows-master.md` §4 | `shadows-master.md` §3 and §5 #9: prepass covers building-PBR meshes only; vehicles/peds/props are holes; whether `VPOS` is usable in ps_3_0 is untested. | `VPOS` compile test (5 min) result recorded; `[QuarterDepth]` receipt shows vehicle draws included; retest sun-shadow receiver acne. [done 2026-12-23 c220-c222 fallback + `[PrepassConst] fallback=1 reason=` receipt, `depthPrepass.cpp:402-403`; VPOS compile verdict still in `shadows-master.md` §4] | M |
| 26 | Runtime bias model per shadow span (BI-1 / PR-3) | `shadowContract.cpp`, `statecontract.cpp`, `shadow_constants` upload | `shadows-master.md` §5 #6: 13 static `+0.06` operands and the `2.0` z-hack; replace with runtime `D3DRS_DEPTHBIAS`/`SLOPESCALEDEPTHBIAS`; `baseline-parity-windows.md` row 11 flags `ZFUNC=ALWAYS` decal risk. [progress 2026-12-23 22:35Z: audit report `docs/reports/shadow-bias-model.md` (21:55Z) landed - 16-site bias inventory, exe truth (`0x859934`=0.06f, `0x8CD4F0`=2.0f, `0x8CD4EC`=2^-24, 13 `D8 05 34 99 85 00` sites, z-hack wraps decals only), proposed `shadowBiasModel` gate + `[ShadowBias]` receipt + R1/R2 runsheet; implementation lane in flight (no `shadowBiasModel` in `src/` yet; run is row 82)] [done 2026-12-24 bias model implementation landed 22:33-22:34Z: `shadowBiasModel` key parsed/clamped/INI-written (`main_config.cpp:2348-2359,2530-2531,2681,2867`, `skygfx.h:1014-1019`), `sc.biasModel` copy (`shadows.cpp:759`), default-off gate `Shadows_BiasModelEnabled` + `Shadows_ComputeBias`/`Shadows_BiasReceipt`/`Shadows_BiasAppliedReceipt` (`shadows.cpp:1074,1193,1214,1244,1308-1309`; decls `shadows.h:401-410`), in-span hardware DEPTHBIAS/SLOPESCALEDEPTHBIAS apply/restore + `[ShadowBias]` receipts (`shadowContract.cpp:242-349,735-744`); R1/R2 run is row 82] | `[ShadowFix]` shows runtime bias; V-mark acne frame A/B shows no peter-panning beyond N texels (`upgrade-ladder.md` §4 U4 #2). | M |
| 27 | Shadow-contract runtime proof A/B (contract off vs on) | INI + `shadowContract.cpp`, `main_config.cpp` | `launch-failure-master.md` §3.2 #12: there is zero runtime evidence (`s_mode` stayed `SHADOW_MODE_LEGACY`, `sessOff=1 entered=0` every frame); `shadows-master.md` §5 #7 ranks the §4.2 A/B. [progress 2026-12-23 22:35Z: code side landed - enter gate fix (`shadowContract.cpp:296-312,405-420`), `0x708300` entry hook (`:1666-1700,1958`), install receipt prints `static callee hooked` (`:1972-1976`), `[DecalOpacity]` wired (`:1001-1026,1152`); the contract on/off runtime A/B is still unrun] [progress 2026-12-24 01:05Z: shadow bias model landed (`shadowBiasModel`, `[ShadowBias]`) and the shadowContract legacy state sync (`[LegacySync]` reconcile `shadowContract.cpp:1812-2130`, `shadowContract.h:78-92`) is in flight in `shadowContract.cpp` (00:52Z); `docs/reports/shadow-contract-ab-runsheet.md` (22:35Z) gives arms R0-R3 (R2 needs a rebuild) - `[blocked on shadowContract legacy-sync lane]`, run still unrun] | `[ShadowContract] install done: 4/4 sites hooked`; `[state_apply] producer=CShadows::RenderStaticShadows` present; no fault receipts for 30+ min; A/B screenshots. [progress 2026-12-24 07:15Z: code side unchanged + Q53 moved bias columns onto the override API (`shadowContract.cpp:284,1061-1084`), Q33 paired `[CMP2]` read landed; run still unrun (MP5/MP6; runsheet `shadow-contract-ab-runsheet.md`)] | S |

## E. Effects / corona / water

| id | area | file(s) | why (cited) | proof required | size |
|---|---|---|---|---|---|
| 28 | CORONA-HALO: log bound `s0` raster at the corona flush | `coronaShield.cpp:1048-1219`, `main_lights.cpp` | `issue-ranking.md` §2 #8 and §4.3: ~32 captures, 56 flat quads in one frame [M]; blend-side repairs already proven not the lever (`crashbatch-5`). | Receipt prints the bound `s0` raster pointer/size at the flush; a NULL/1x1 bind is the answer, otherwise bind a soft radial alpha texture. [done 2026-12-23 `[CoronaFlush]` s0 receipt (`coronaShield.cpp:777,844,1039`)] | S |
| 29 | Corona cone bisect A-F (soft vs solid cone) | `coronaShield.cpp`, INI keys only | **[OPEN-PROBE]** `corona-master.md` §4 O1-O9 and §5: the blue/royal cone still appears in captures with no build stamp; the exact five-key variant sheet is written. [progress 2026-12-23 22:35Z: `docs/reports/corona-cone-bisect-runsheet.md` (21:55Z) replaces the old five-key sheet with current keys/receipts/decision table; TFACTOR fields landed in the flush receipts (`spriteFlushShield.cpp:510-560` `[FlushDraw] ... tf=%08X`, `coronaShield.cpp:911-930` `[CoronaFlush] ... cop= aop= tf=%08X body=`); arms still unrun] [progress 2026-12-24 01:05Z: `coronaShield.cpp`/`corona_draw.cpp` touched 00:52Z and `main_lights.cpp` 00:50Z by the corona legacy-sync lane (W4/W5/W6/W8 gates: `coronaShield.cpp:11-17,354,605,704,796,994`; `corona_draw.cpp:4-9,242`; `main_lights.cpp:273-277`) - `[blocked on corona lane]`, arms still unrun] [progress 2026-12-24 01:56Z: run on build 2,837,504 shows `[CoronaFlush]` s0 `tex=cloud1` `tf` garbage (`coronaShield.cpp:567-570,1127`; cloud1 is the authored raster per `:1060`); sprite producer attribution is row 90] | One session per variant (A-E); the first variant where the cone is soft **and** `[FlushDraw]`/`[CoronaDraw]` changes is the verdict (`corona-master.md` §5 decision table). | M |
| 30 | Sun shafts can never run (`kSunShaftsExposure` hard 0) | `postfx.cpp:4163, 4611` | `MASTER-TODO.md` §3 fold-in render-core: `DrawSunShafts` early-returns because `kSunShaftsExposure` is a literal 0; `baseline-parity-postfx.md` §1 row marks sun shafts MISSING in vanilla. [done 2026-12-23 exposure is config-driven: `config->godRaysExposure` with `kSunShaftsExposureDefault = 0.0034f` (`postfx_fx_passes.cpp:276-335`, `postfx_newfx.cpp:197`) replaces the hard-0 `kSunShaftsExposure`; `[FX] SunShafts armed+drawn` receipt (`:334`); confirmation run is row 81] | Make exposure config-driven or delete the toggle; a run shows `[SunShafts]` pass active or the config key gone. | S |
| 31 | WhiteFrame: real tonemap input histogram | `postfx.cpp` (`[WhiteFrame]`, `[BloomInfo]`) | `whiteframe-analysis.md` "The one next probe": both white events have `in p99=-1`; `[BloomInfo]` is never emitted (0 everywhere); `out p99=0.992` needs pre-tonemap input ~2.4. [progress 2026-12-23 22:35Z: real tonemap-input histogram landed - `FxPostWfTonemapInputSample` (`postfx_wfreceipt.cpp:156-165`) called pre-draw (`postfx_colourfilter_modern.cpp:592`), exit receipt prints `in p99/mean/clip` + `inValid=` + `bloomMipsCreated=` + `bloomMipMax=` (`postfx_wfreceipt.cpp:186`), cadence key fixed to the per-call counter (`postfx_receipts.cpp:442-456`); white capture run is row 80] [progress 2026-12-24 01:05Z: `[WfStage]` per-stage whiteout bisect landed - arm + bounded per-stage luma + one-shot `[WfStage] armed`/`stage=` lines (`postfx_wfreceipt.cpp:164-303`, decls `postfx_internal.h:224-231`), sample sites in `postfx_colourfilter_switch.cpp:89,352,371,375,383,431,472,476,495,502,509,514,519,523` and `postfx_colourfilter_modern.cpp:152-154,631-636`; `whiteout-timeline.md` (00:51Z) ranks DrawGodRays > DrawHeightFog > Bloom; white capture run is row 80 (OPEN-PROBE)] [progress 2026-12-24 01:56Z: whiteout ABSENT in the run on build 2,837,504 - `[WhiteFrame]` 0 lines, `[WfStage] armed` (`postfx_wfreceipt.cpp:187-194`) with two non-white `[WfStage]` events; capture run still owed (row 80)] | `[WhiteFrame]` prints `in p99/mean/clip` from the same RT plus a `bloomMipsCreated` flag; one run splits bloom carrier from tonemap origin. | S |
| 32 | SMAA temporal never runs; previous-frame depth is current-frame depth | `postfx.cpp:4957`, `postfx_temporal.cpp:481`, `SSAO` history | `launch-failure-master.md` §3.2 #14 (`velocityTex=00000000`); `baseline-parity-postfx.md` §2 #5 and `MASTER-TODO.md` §3 fold-in postfx-passes. [blocked on postfx.cpp: SMAA TUs now moved out (`postfx_smaa.cpp`, `postfx_smaa_init.cpp`, `postfx_smaa_pass.cpp` - `DrawSMAA` velocity gate `:587-620,694,708,774`; `postfx_temporal.cpp:71` CopyDepthToPrev note), defect still unverified in a run] | `[SMAA]` pass 3 runs with non-NULL `velocityTex`; `CopyDepthToPrev` moved to the last consumer or SMAA gets its own history; A/B frame. | M |
| 33 | WATER: log depth-copy validity before colour/tile changes | `waterPipe.cpp:1723-1727`, `Water_Parallax.hlsl:1387-1402` | `issue-ranking.md` §2 #9: ~14 captures, no sky/sun reflection, hard horizon; first action is to log `clipPlanes.z` and reflection mix in one shoreline frame. | `[Water]` receipt with depth-copy valid/invalid + reflection mix; if invalid fix the upload before colour work. [done 2026-12-23 `[Water] depthValid=/clipZ=/reflMix=` receipt (`waterPipe.cpp:323-339`)] | S |
| 34 | TEXDB-MISS: per-material texdef/raster log + neutral fallback | `buildingPipe.cpp:286-320, 481`, `extras/texdb.cpp:120-152` | `issue-ranking.md` §2 #10: ~13 captures, flat/untextured world material; log texdef name + raster + live sampler tuple once per distinct material. [done 2026-12-23 `[TexDbMiss]` bounded receipt: `bldTexDbMissReceipt` prints `site= tex= ctx= -> fallback=` once per distinct `(site, ctx, name)` (cap 32 + 1/5 s overflow) on the `ps2/xbox/sphere/pbr` paths (`buildingPipe.cpp:382-460`, calls `:1856,2295,2487,3725`); the fallback named is the existing `faketexinfo`/`white`/`skip-draw`, no new neutral texture added] | `[BldTex]` receipt per distinct material at `bldSetTexture`; a miss binds a neutral textured fallback. | S |

## F. IV mode keys

| id | area | file(s) | why (cited) | proof required | size |
|---|---|---|---|---|---|
| 35 | Clamp `ivVignetteRadius` / fix `ivGradeMask=0` semantics | `postfx.cpp:4628, 4850-4857`, `main_config.cpp:1555`, `menu_presets.cpp:1224` | `iv-settings-audit.md` §1a #7, #11 and §4 #1-2: radius 0 -> `rcp(0)` = inf while the vignette stage is off; mask 0 resolves to `IVG_ALL` so the "IV Off" preset turns every stage on. [progress 2026-12-23 21:05Z: radius clamp landed at parse `[0.05, 2.0]` + NaN guard (`main_config.cpp:879-907,1810-1817`) and at draw with one-shot `[IvVignette]` receipt (`postfx.cpp:2659-2680`)] [done 2026-12-23 `ivGradeMask=0` fixed: `ResolveIvGradeMask` returns `raw & IVG_ALL` so 0 clears every bit = no IV grade (`postfx_ivgrade_draw.cpp:54-77`), and `DrawIVGrade` early-outs before `EnsureIVGradePS`/camera copy/state when no live stage bit is set (`:194-201`)] | Parse-time floor `max(radius, 1e-3)`; `ResolveIvGradeMask(0)` is documented/renamed or the preset writes a real zero; menu A/B with `ivVignetteRadius=0`. | S |
| 36 | Wire or delete the four dead `[GTAIV]` keys and two dead grade fields | `iv_mode_modular.cpp`, `menu_settings.cpp:945-1002`, `main_config.cpp` | `iv-settings-audit.md` §1b #15-19 and §4 #3-4: `ivWater/ivShadows/ivPeds/ivWeather` have no render consumer; `ivSaturation/ivCurves` have no shader stage; the menu presents them as working switches. | Either each key reaches a consumer with a receipt, or the row is marked `[dead]` like `ivSaturation`/`ivCurves` and the INI docs match. [done 2026-12-23 `[IVDeadKey]` receipt + `[dead]` tags (`main_config.cpp:882-894,1641-1668`, `menu_settings.cpp`)] | S |

## G. Code splits

| id | area | file(s) | why (cited) | proof required | size |
|---|---|---|---|---|---|
| 37 | Close split proof on `spriteFlushShield` | `render/spriteFlushShield.cpp`, `spriteflush_*.cpp`, `spriteWindow.cpp` | `code-split-map.md` §3-§4: the only row still open on its proof gate (`P` open; TUs registered `build/skygfx.vcxproj:212-215`; M/D pending). | P+M+D+B per `code-split-map.md` §5: partition, line multiset, dumpbin closure, incremental + full build; register/smoke. [done 2026-12-23 proof doc `docs/reports/spriteflush-split-proof.md` (B green, D object-level; P/M blocked on missing pre-split original)] | M |
| 38 | Keep `main` / `debugmenu_ui` / `waterPipe` IN FLIGHT rows and finish shadow module M2/M3 | `core/main_*.cpp`, `menu_*.cpp`, `water_*.cpp`, `shadows.cpp`, `shadowContract.cpp` | `code-split-map.md` §4: their role TUs compile but the dispatch keeps the rows open (M/D then B); the shadow row needs M2 (legacy ownership) and M3 (contract absorption) per `shadows-module-design.md`, then delete the duplicate path. [done 2026-12-23 shadow M2: legacy fix install moved into `shadows.cpp` behind `Shadows_InstallLegacyFixes()` (`shadows.cpp:14-17,1125`, call `main_hooks.cpp:528`, decl `shadows.h:183`)] | Per row: line multiset and dumpbin closure against the pre-split object; green `--rebuild`; one default-settings smoke run. | L |

## H. Docs

| id | area | file(s) | why (cited) | proof required | size |
|---|---|---|---|---|---|
| 39 | Write the PostFX slim-down plan doc | `docs/plans/postfx-slimdown.md` [NEW], `render/postfx.cpp` (11,445 lines), `postfx_receipts.cpp/.h` | 16:36 dispatch state: `postfx_receipts` step 1 is done, `postfx.cpp` is 11,445 lines, and the plan doc was never written; `code-split-map.md` §3 note records only `postfx_temporal.cpp` exists and other postfx systems still map to `postfx.cpp`. | Plan doc with the 8-module target from `.serena/agent-reports/postfx-split-progress.md` checkpoint 4, the receivers already banked in `postfx_receipts`, and the next move order. [done 2026-12-23 `docs/reports/postfx-slim-plan.md` (33 role TUs + `postfx_internal.h`, steps 1-33); steps 2-33 are rows 63+] | S |
| 40 | Fold the queue + corrected state into `MASTER-TODO.md` and reconcile stale entries | `docs/MASTER-TODO.md`, `docs/plans/next-lanes.md` | `MASTER-TODO.md` §2 still lists "Vehicles still visually wrong" without the 16:36 VEH AV receipt; `shadows-master.md` §2.2 was corrected (ColorWrite ALL) but `baseline-parity-windows.md` row 9 still says COLORWRITE=NONE; `[BldBisect]` removal is not logged. | `MASTER-TODO.md` §6 doc-hygiene entry; `baseline-parity-windows.md` row 9 corrected against `shadows-master.md` §2.2; no row in this file cites a stale line. [done 2026-12-23 `MASTER-TODO.md:36-38,263` fold entry + `baseline-parity-windows.md` row 9/10 ColorWrite ALL reconciliation] | S |

## I. Dec 23 classes A-I (rows 41-60)

Source: 2026-12-23 log + screenshots (orchestrator dispatch). No owning report
section exists for these classes yet, so every row is `[NEW]` and its mechanism
column is a hypothesis `[INF]` against the named tree files. The `covered` column
names the in-flight lane(s) from the "State @ 2026-12-23 17:24 UTC" block that
already own the file; `NEW` means no in-flight lane owns it. Do not dispatch a
row whose `covered` lane is live unless that lane reports blocked.

| id | class | area | file(s) | mechanism hypothesis [INF] | proof required | size | covered |
|---|---|---|---|---|---|---|---|
| 41 | A | `[BldBlack] why=probe probe=1` treated as verdict | `src/render/buildingPipe.cpp`, `bld_receipts.cpp/.h`, `bld_material.cpp` | The `why=probe probe=1` line is one sample probe, not a classification; `[BldBlack]` legacy (:3395) and PBR (:4142) receipts emit a sample, so `silhouette` cannot be decided from it. [done 2026-12-23 verdict taxonomy `material-zero/no-texture/ambient-zero/black-tex/unknown` (`bld_receipts.cpp:814-882`), `why=` is the fired test or the verdict (never the literal "probe") and every logged line bumps one per-pipe counter (`:1111-1127`), `[BldBlackSum]` per-pipe summary (`:894-940`), PBR line `buildingPipe.cpp:3896`] | Receipt aggregates per-atomic screen-space bbox + material (requested in `crashbatch-4` D1) and prints `why=` as a verdict (`material-zero` / `volume-opaque` / `ambient`), not `probe=1`; re-run the Dec 23 outdoor corner. | S | partial: `bld_material` + `state_profiles/statecontract` (receipt edit is NEW) |
| 42 | A | A black building silhouettes: material zero-output vs opaque stencil volume | `src/render/buildingPipe.cpp`, `src/render/shadowContract.cpp`, `src/render/statecontract.cpp`, `bld_material.cpp` | Same M1 family as rows 10/11: legacy/PBR building material zero-output (best fit in `black-mass-consolidation.md` §4) or `SP_ShadowVolume` drawn opaque; Dec 23 captures add outdoors daylight. | One deterministic Dec 23 corner in the three-run matrix (baseline / `BUILDING_PS2` / `stencilShadows=0`); `[BldBlack]` + `[ShadowState] bld_shadow_in/out` + `[SV-SUM]` decide the branch. [progress 2026-12-24 01:05Z: `[WallDepth]` at-draw receipt dedupe landed in `buildingPipe.cpp:984-1035,1049,1175` (calls `:2098,2457,4148`, logging-only seen[64] + `[WallDepthSum]`); `pipeline_state.cpp` L3-shadow/StateBlock coherence fix 00:50Z (`[StateCoh]` `:129-142`, baseline drop `:1434-1435`, `[ShadowState]` probe `:1358-1391`) - `[blocked on shadowContract legacy-sync lane]`] [progress 2026-12-24 01:56Z: run on build 2,837,504 - black wedges/black buildings still dominant; `[LegacySync]` fixes 1-4 states at pass entry; `[CMP2]` 123/150 volume-state is a pre-flush read under RW3.6 deferred dirty-list semantics (not swallowed writes); `[BldBlack]` sphere `verdict=unknown` with clean inputs; `[StateCoh] alpha-exit restore!=pin` vtx/ref/fn drift] [progress 2026-12-24 07:15Z: class-G splat gate proof landed (`class-g-splat-gate-code-proof.md`: R1 PASS for `block2_high`/`gen_chrome`/`sjmlaeloda999`/`ws_dudelogo`, CPU `bldSplatTerrainOnly` gate absent = Q24); magenta-wall L3 blend pin landed (`buildingPipe.cpp:948-963`, pins device `ALPHABLENDENABLE` to the cache value, 07:00Z); rerun is morning probe MP3/magenta wall] | S | **covered**: `shadows`, `state_profiles/statecontract`, `bld_material`, `bld_shadow` (also row 10) |
| 43 | A | A silhouette in the GTAIV building pipe (legacy stage-0 / ambient) | `src/render/buildingPipe.cpp`, `src/render/bld_material.cpp`, `src/render/pipeline_ambient.cpp`, `src/render/bld_variants.cpp` | Dec 23 frames are in `PIPELINE_GTAIV` (`buildingPipe=GTAIV`), so the PBR ambient floor does not reach the draw (`crashbatch-1`, `poolbatch-P8` §2); the legacy/material path's stage-0 bind or `bldSanitizeAmbient` may zero the atomic. | `[BldBlack] pipe=iv` line for the silhouette atomic shows bound tex/raster + ambient; A/B with ambient floor and with `bldEnvReflect` off isolates it. [progress 2026-12-24 01:05Z: same `[WallDepth]` at-draw receipt dedupe applies to the ps2/xbox/pbr callbacks (`buildingPipe.cpp:984-1035,2098,2457,4148`); ambient per-frame freeze landed (`pipeline_ambient.cpp:244-354`)] [progress 2026-12-24 01:56Z: run on build 2,837,504 - black wedges / black building silhouettes remain the dominant visible class; `[BldBlack] pipe=sphere verdict=unknown` with clean inputs] [progress 2026-12-24 07:15Z: magenta-wall L3 blend pin landed (`buildingPipe.cpp:948-963`, 07:00Z, class-G residual - L1/L2 `ALPHABLENDENABLE` is applied[]-gated so opaque TAC_OPAQUE meshes could draw blended; device pinned); run proof is MP3] | M | **covered**: `bld_material`, `pipeline_lights` |
| 44 | B | B black ground blobs: shadow composite blend / decal opacity | `src/render/shadowContract.cpp`, `src/render/shadows.cpp`, `src/render/statecontract.cpp` (`SP_ShadowDecal`) | `Shadows_DecalOpacity` (`shadows.cpp:568`, was `:540`) is now wired into the composite (`ShadowContract_CompositeDecalColor` `shadowContract.cpp:1001-1026,1152`, `[DecalOpacity]` `:1018`; row 13 done; runtime read is row 75); a composite that draws opaque produces the hard `(2,2,2)` blob on ground. | `[SV-CMP]` prints `sr/ds/op` at the composite and the same blend as `SP_ShadowDecal`; `[ShadowDark]` receipt present; car-skirt / ground A/B is softer, not opaque. [progress 2026-12-24 01:05Z: shadow black-mass root-cause fix in `pipeline_state.cpp` (00:50Z) - L3 shadow epoch invalidation `[StateCoh] l3 shadow invalidated` (`:129-142`), exported `PipelineState_DropStateBlockCache` (`:357-373`), world-baseline drop `StateBlockInvalidate()`+`PipeL3ShadowInvalidate("world baseline")` (`:1434-1435`), device-readback L3 re-issue + `[PipeState] L3 drift` (`:391-432`), `[ShadowState]` probe (`:1358-1391`); c1 mechanism ref `shadow-black-analysis.md:334`; `[blocked on shadowContract legacy-sync lane]`] [progress 2026-12-24 01:56Z: run on build 2,837,504 - black buildings dominant; `[CMP2]` 123/150 volume-state is the last flushed state read before DrawRect under RW3.6 deferred dirty-list semantics (NOT proof of swallowed writes; rows 88/92); `[LegacySync]` fixes 1-4 states at pass entry] [progress 2026-12-24 07:15Z: ground-shadow analysis landed (`run-0608-shadow-analysis.md`, 06:18Z): black C-arcs are `CSkidmarks` skid ribbons, dark-grey polys are legitimate static shadow geometry, composite state tuple healthy (`[CMP2-POST]` blend=1 src=5 dst=6 zen=0 stencil EQUAL ref=1) in the 06:07:40-06:08:10 window; attribution remains MP6/MP14] | M | **covered**: `shadows`, `state_profiles/statecontract`, `bld_shadow` (also rows 13, 24) |
| 45 | B | B ground blobs under vehicles/props: decal span state + depth bias | `src/render/shadowContract.cpp`, `src/render/bld_shadow.cpp`, `src/render/interior_shadows.cpp`, `src/render/shadows.cpp` | Decal span skips site A `0x53E0C3` -> callee `0x708300` (row 12) and the static `+0.06` / `2.0` z-hack (row 26; audit `docs/reports/shadow-bias-model.md` 21:55Z, implementation row 82) can turn a blurred decal into a solid black blob; interior spans may draw where no light lands. Row 12 callee hook `0x708300` is done (`shadowContract.cpp:1666-1700,1958`). | `[ShadowContract] install done: 4/4 sites hooked`; `bld_shadow_in/out` on one blob span; A/B with `stencilShadows=0` removes the blob without changing the building silhouette. [progress 2026-12-24 01:05Z: bias model landed (rows 26/82: `shadowBiasModel` default off, `[ShadowBias]` receipts `shadows.cpp:1193,1214`, `shadowContract.cpp:242-349,735-744`); `pipeline_state.cpp` L3-shadow/StateBlock coherence fix 00:50Z (see row 44); `[blocked on shadowContract legacy-sync lane]`] [progress 2026-12-24 01:56Z: run on build 2,837,504 - `[LegacySync]` fixes 1-4 states at pass entry; `[StateCoh] alpha-exit restore!=pin` vtx/ref/fn drift; shadow latch/flush + pipeline_state flush ordering are rows 88/89] [progress 2026-12-24 07:15Z: same ground-shadow analysis (`run-0608-shadow-analysis.md`): no decal/composite state failure in the reviewed window, bias columns Q50-Q53 landed (bias via override API), `[CMP2]` pending-paired read Q33 landed; run proof MP5/MP6] | M | **covered**: `bld_shadow`, `interior_shadows`, `shadows` |
| 46 | C | C block-grid mosaic: `Radiosity_VCS` / low-res buffer | `src/render/postfx.cpp` (`Radiosity_VCS` low-res), `src/render/postfx_receipts.cpp`, `src/core/main_config.cpp` | Same class as row 15 (`issue-ranking.md` §3, 2 captures): a low-res radiosity/UpdateFrontBuffer buffer is sampled at full-screen block granularity. [blocked on postfx.cpp: radiosity TU moves are plan steps 11-13, now landed as `postfx_radiosity*.cpp`; edit waits for slim] [blocked on postfx_radiosity lane 01:05Z: legacy sync in flight in `postfx_radiosity.cpp`/`postfx_radiosity_body.cpp`/`postfx_radiosity_vcs.cpp` (00:54Z; F7/F8 gates `postfx_radiosity_body.cpp:48,73-99`); `[blocked on postfx.cpp]` for step 33] [progress 2026-12-24 01:56Z: run on build 2,837,504 still shows block-grid black squares with colored dots; radiosity lane and step 33 landed 01:09-01:10Z - row 73 bisect unblocked] | `[Radiosity*]`/`[SMAASum]` receipt changes at the lever where the mosaic disappears; one frame at the S9/S10 corner per lever. | S | **covered**: `BloomPyramid/TonemapPass` (postfx.cpp), `postfx_temporal` (also row 15) |
| 47 | C | C mosaic recurrence on Dec 23: confirm lever sheet is still live | INI only (`grainEnable`, `radiosityEnable`, `ssaoEnable`, `smaaEnable`), receipt in `src/render/postfx.cpp` | If the mosaic reappears after the postfx edits, the `issue-ranking.md` §3 sheet may be stale (radiosity rows in `baseline-parity-postfx.md` §1 are the three reimplemented paths). [blocked on postfx.cpp: serialized behind slim; run sheet is row 73] [blocked on postfx_radiosity lane 01:05Z: `postfx_radiosity*.cpp` legacy sync in flight (00:54Z); `[blocked on postfx.cpp]` for step 33] [progress 2026-12-24 01:56Z: run on build 2,837,504 confirms the mosaic persists (block-grid black squares with colored dots); the bisect lever sheet is still unrun (row 73)] | One run at the Dec 23 mosaic corner per lever; the receipt and screenshot agree at the first lever that clears it. | S | **covered**: `BloomPyramid/TonemapPass`, `postfx_temporal` |
| 48 | D | D white overexposed: tonemap input / bloom carrier | `src/render/postfx.cpp` (`[WhiteFrame]`, `TonemapPass`, `Tonemap-L1`), `src/render/postfx_receipts.cpp`, `src/core/main_config.cpp` | `[WhiteFrame]` `in p99=-1` (row 31, `whiteframe-analysis.md`): exposure is driven without a real input histogram; a bright HDR frame reaches the tonemap clipped. [progress 2026-12-23 22:35Z: real tonemap-input histogram landed - `FxPostWfTonemapInputSample` (`postfx_wfreceipt.cpp:156-165`) called pre-draw (`postfx_colourfilter_modern.cpp:592`), exit receipt prints `in p99/mean/clip` + `inValid=` + `bloomMipsCreated=` + `bloomMipMax=` (`postfx_wfreceipt.cpp:186`), cadence key fixed (`postfx_receipts.cpp:442-456`); white capture run is row 80] [progress 2026-12-24 01:05Z: `[WfStage]` per-stage whiteout bisect landed (`postfx_wfreceipt.cpp:164-303`, sample sites `postfx_colourfilter_switch.cpp:89,352,371,375,383,431,472,476,495,502,509,514`, `postfx_colourfilter_modern.cpp:152-154,631-636`); GodRays/HeightFog/Tonemap NaN-safe guards landed 00:50-00:54Z (`GodRays.hlsl:31-36,45-49,61-64,100-125`, `HeightFog.hlsl:26-40,71,76-96,98-100`, `TonemapPass.hlsl:113-123`, `TonemapLUT.hlsl:76-84,393-402`, CSOs rebuilt 00:51/00:54Z); `whiteout-timeline.md` (00:51Z) ranks DrawGodRays > DrawHeightFog > Bloom; `[blocked on postfx_colourfilter_modern lane]`; white capture run is row 80] [progress 2026-12-24 01:56Z: whiteout absent in the run on build 2,837,504 - `[WhiteFrame]` 0, `[WfStage] armed` + two non-white events; capture run still owed (row 80)] | `[WhiteFrame]` prints `in p99/mean/clip` from the same RT plus `bloomMipsCreated`; a single run splits bloom carrier from tonemap origin. | S | **covered**: `BloomPyramid/TonemapPass`, `postfx_temporal` (also row 31) |
| 49 | D | D white frame in the colour-filter / IV grade path | `src/render/postfx.cpp` (`ColourFilter_switch`, `PostGrade`, `DrawIVGrade`), `src/render/postfx_receipts.cpp`, `src/core/main_config.cpp` | `TonemapPass` is the only LinearToSRGB encode (postfx.cpp:960); a second exposure/grade stage (IV grade mask, `ivExposure`) can lift a normal frame to white. [blocked on postfx.cpp: `ColourFilter_Modern` now `postfx_colourfilter_modern.cpp`, dispatch `postfx_colourfilter_dispatch.cpp`; `ColourFilter_switch` move is plan step 32, serialized] [progress 2026-12-24 01:05Z: step 32 landed - `ColourFilter_switch` now lives in `postfx_colourfilter_switch.cpp:24` (`build/skygfx.vcxproj:309`, 01:03:49Z), `postfx.cpp` = 520 lines; `[WfStage]` samples added at `postfx_colourfilter_switch.cpp:89,352,371,375,383,431,472,476,495,502,509,514`; `whiteout-timeline.md` (00:51Z) puts `[PostFX] DrawGodRays` (p5) > `DrawHeightFog` > Bloom on the 23:49 whiteout; `[blocked on postfx_colourfilter_modern lane]`, `[blocked on postfx.cpp]`] [progress 2026-12-24 01:56Z: whiteout absent in the run on build 2,837,504 - `WhiteFrame` 0; `[WfStage]` armed + two non-white events; colourfilter_modern legacy-sync lane and step 33 landed 01:09-01:10Z] | `[PostFX-REPORT]`/`CF-SRC` print the grade constants for the white frame; A/B `ivMode=0` and `tonemapAutoExposure=0` keeps exposure below clip. | S | **covered**: `BloomPyramid/TonemapPass` |
| 50 | E | E flat colored squares: corona sprites / point-light quads | `src/render/corona_draw.cpp`, `corona_state.cpp`, `corona_window.cpp`, `coronaShield.cpp`, `src/core/main_lights.cpp` | Row 28 class: bound `s0` raster at the corona flush is NULL/1x1 or the additive pair (`ONE/ONE`, `corona_draw.cpp:33`) draws opaque; the square is the sprite quad with no soft radial alpha. | Receipt prints bound `s0` raster pointer/size + `[CoronaDrawPost]` s0 blend at the flush; NULL/1x1 or wrong alpha proves it. [progress 2026-12-24 01:05Z: sprite consensus device-authority fix landed (`spriteflush_consensus.cpp:13-32,101-160` device is the authority; read-validity leak guard `:37-49,187-196,272`; bounded `[SfConsensus]` `:47,339`; re-applied each flush `spriteFlushShield.cpp:627,643`) - kills the FALSE-consensus blend/zwrite/ztest-OFF solid-square signature; `[blocked on corona lane]`] [progress 2026-12-24 01:56Z: run on build 2,837,504 - `[SpriteQuad] tag=flush70CF20` counts up to 265k quads/5 s, `maxSize=2338px` half-extent (`spriteFlushShield.cpp:388,633`; `main_lights.cpp:260`); `[CoronaFlush]` s0 `tex=cloud1` `tf` garbage (`coronaShield.cpp:1127`)] | S | **covered**: `corona_draw/corona_state/corona_window`, `main_lights`, `spriteFlushShield/spriteWindow` (also row 28) |
| 51 | E | E giant yellow triangles: degenerate sprite/particle geometry or prepass | `src/render/particles_gpu.cpp`, `src/render/spriteflush_*.cpp`, `src/render/spriteWindow.cpp`, `src/render/depthPrepass.cpp`, `src/core/main_scene.cpp` | A sprite/particle quad whose vertex buffer or WVP collapses draws as a giant filled triangle; or a leftover depth-prepass index range draws at the wrong size (`issue-ranking.md` §1 #11 STRAY-FRAG class). [progress 2026-12-24 01:56Z: origin doc `docs/reports/giant-triangle-origin.md` (01:11Z) landed - the 06:18:44.645 flush is a screen-space Im2D batch (`fvf=0x144`, 34 quads) with inherited device state `s0(cop=3 ca1=2 ca2=0)=SELECTARG2(DIFFUSE)` ignoring `cloud1`, not a WVP collapse; current tree adds `spriteFlushConsensusStage0()` (`spriteflush_consensus.cpp:261-330`, gated `:266`); run on build 2,837,504 still shows `flush70CF20` up to 265k quads/5 s `maxSize=2338px` half-extent - still open (row 90 producer attribution)] | Capture one frame with `[FlushDraw]`/particle receipt naming the vertex count + transform for the triangle; A/B `depthPrepassEnable=0` and sprite shield on/off; triangle vanishes at one lever. | M | **partial**: `spriteFlushShield/spriteWindow/main_lights`, `depthPrepass` (triangle origin is NEW) |
| 52 | E | E sprite/corona receipt gap: `[CoronaSrc]` does not name geometry | `src/render/corona_draw.cpp` (`[CoronaSrc]`, `[CoronaDrawPost]`), `src/render/spriteflush_state.cpp`, `src/render/spriteFlushShield.cpp` | The Dec 23 frames cannot be attributed because the receipt records a source but not the final quad bbox/vertex count; squares and triangles look like the same untextured quad path. | One new receipt field (quad bbox, vertex count, source index) emitted per distinct source; a lane reading it can split square vs triangle without a new run. [progress 2026-12-24 01:05Z: `spriteflush_consensus.cpp` device-authority + read-validity leak guard landed (00:50Z; `:13-32,37-49,149-155,187-196,272,339`), `[SfConsensus]` receipt; `[blocked on corona lane]` (`corona_draw.cpp`/`coronaShield.cpp` 00:52Z)] [progress 2026-12-24 01:56Z: run on build 2,837,504 - `flush70CF20` up to 265k quads/5 s `maxSize=2338px` half-extent; `[CoronaFlush]` s0 `cloud1` `tf` garbage; geometry/producer attribution still missing (row 90)] | S | **covered**: `corona_draw/corona_state/corona_window`, `spriteFlushShield/spriteWindow/main_lights` |
| 53 | F | F black point-light cones under streetlamps: additive pair state | `src/render/corona_draw.cpp`, `corona_state.cpp`, `corona_window.cpp`, `src/core/main_lights.cpp`, `src/render/shader_variants.cpp` | `corona-master.md` §4/§5 (row 29): the point-light cone still draws as a solid/black cone; the additive pair and alpha-test bundle at `[CoronaDrawPost]` are the candidates. | The A-F cone variant sheet: first variant where the cone is soft and `[FlushDraw]`/`[CoronaDraw]` changes is the verdict. [progress 2026-12-24 01:05Z: `[blocked on corona lane]` (legacy sync W4/W5/W6/W8 in `coronaShield.cpp`/`corona_draw.cpp` 00:52Z + `main_lights.cpp` 00:50Z)] [progress 2026-12-24 01:56Z: run on build 2,837,504 - `[CoronaFlush]` s0 `tex=cloud1` `tf` garbage (`coronaShield.cpp:567-570,1127`); corona legacy-sync lane landed 00:52Z; cone variants still unrun (row 29)] | M | **covered**: `corona_draw/corona_state/corona_window`, `main_lights` (also row 29) |
| 54 | F | F cone geometry/depth under streetlamps (prepass + zwrite) | `src/render/corona_window.cpp`, `src/render/depthPrepass.cpp`, `src/render/coronaShield.cpp` | A cone quad at the streetlamp origin can be depth-tested against stale prepass depth; `[CoronaDepth]` draw-time read-back (`corona_draw.cpp:20`) already exists to show it. [progress 2026-12-24 01:05Z: `[blocked on corona lane]` (`coronaShield.cpp`/`corona_draw.cpp` 00:52Z); `depthPrepass.cpp`/`depthhook.cpp` touched 00:52Z - re-grep anchors before edit] | `[CoronaDepth]` read-back line on a streetlamp frame plus A/B `depthPrepassEnable=0`; cone gone with prepass off = depth defect, not blend. | M | **covered**: `corona_window`, `depthPrepass` |
| 55 | G | G magenta palms: tree-alpha classification / missing leaf texture | `src/render/buildingPipe.cpp` (`GetTreeAlphaPS`, `:44-46`), `src/render/treeWind.cpp`, `src/render/texalpha.cpp`, `src/render/transparency.cpp`, `src/render/PC_PlantsMgr.cpp` | A palm that fails the texalpha verdict or loses its stage-0 bind renders with the alpha-test bundle wrong; magenta is the classic unbound/missing-texture signal (same family as `issue-ranking.md` §1 #14 FOLIAGE). [progress 2026-12-24 07:15Z: magenta-wall L3 blend pin (`buildingPipe.cpp:948-963`, 07:00Z); `TreeAlpha` bind dedupe + `treeAlphaMipBoost` default 0 (Q13/Q28, `treeWind.cpp:540,597,903-943`, `main_config.cpp:2386-2390`); Q66 excluded R1 for the named materials; rerun MP2-MP4] | `[BldTex]`/texalpha verdict for the palm material names the texture + chosen class; a neutral fallback replaces magenta and the palm silhouette returns. | M | **covered**: `treeWind/TreeAlpha`, `texalpha`, `transparency`, `PC_PlantsMgr` |
| 56 | G | G magenta ground strips: texdb miss / stage-0 bind on terrain strip | `src/render/buildingPipe.cpp` (`bldSetTexture` :481, `:286-320`), `src/extras/texdb.cpp:120-152`, `src/render/bld_material.cpp` | Ground strip atomic hits a texdb miss or a stage-0 bind with no raster, so the strip draws flat/magenta; the receipt sees a distinct material only once. | `[BldTex]` per distinct material at the Dec 23 strip returns texdef name + raster + sampler; a miss binds a neutral textured fallback. [progress 2026-12-24 01:05Z: `[WallDepth]`/`[BldTex]` receipts unchanged since 22:31Z (`buildingPipe.cpp:984-1035,1049,1175`); `bld_material.cpp` unchanged since 20:39Z] | S | **covered**: `texdb`, `bld_material` (also row 34) |
| 57 | H | H flat yellow mission markers: colour-filter / grade path or alpha blend | `src/render/postfx.cpp` (`ColourFilter_switch`, `PostGrade`), `src/render/transparency.cpp`, `src/render/zstate.cpp` | Mission markers are alpha-blended game sprites; a colour filter or grade stage that lifts saturated colours, or a blend/alpha-ref state, flattens the yellow marker to a solid fill. [blocked on postfx.cpp: grade-path side serialized behind slim] [blocked on postfx_colourfilter_modern lane 01:05Z: legacy sync in flight in `postfx_colourfilter_modern.cpp` (00:53Z), `postfx_colourfilter_switch.cpp` landed 01:03:49Z; `[blocked on postfx.cpp]` for step 33 `postfx_finaleffects.cpp`] | Frame with the marker: `[PostFX-REPORT]` constants + state probe at the marker draw; A/B `colorFilter=LEGACY` and blend/zwrite probe; marker regains shading at one lever. | S | **NEW** (no in-flight lane) |
| 58 | H | H mission-marker depth/zwrite: marker drawn through or flattened by depth | `src/render/transparency.cpp`, `src/render/depthPrepass.cpp`, `src/render/spriteWindow.cpp`, `src/render/zstate.cpp` | If the marker sprite is drawn inside a captured transparency/alpha window with the wrong z-func or without zwrite, it reads as a flat yellow quad on top of the scene. | State probe at the marker draw (blend, zwrite, zfunc, aref); A/B `depthPrepassEnable=0`; flat fill changes only when the probe shows a state mismatch. | M | **covered**: `transparency`, `depthPrepass` (partial: no lane owns marker-specific path) |
| 59 | I | I low FPS: find the cost outside the PERF scopes | `src/core/debugmenu_ui.cpp` (`:5544-5558` FPS overlay), `src/core/diagnostics.cpp`, `src/render/postfx.cpp`, `src/core/main_config.cpp` | `perf-ranking.md`: 9-12 FPS cutscene vs 95-140 FPS open world; instrumented postfx averages 0.005 ms, so the cost is outside the PERF scopes (colour filter, tonemap, SMAA, UpdateFrontBuffer copies, skinning or GPU). Dec 23 frame is 3 FPS (`issue-ranking.md` §4.1, `F6b0wktRxK.jpg`). [blocked on postfx.cpp: postfx-side buckets serialized behind slim] [progress 2026-12-24 01:56Z: run on build 2,837,504 - performance much better (30-96 FPS typical, heavy scenes 6-18); postfx slim is COMPLETE (`postfx.cpp` 353 lines) so postfx buckets are unblocked] | Per-frame timing buckets around filter switch / tonemap / SMAA / `UpdateFrontBuffer` (`[PERF]` names) on the 3 FPS frame; one bucket accounts for a majority of frame time. [progress 2026-12-24 07:15Z: log-flood cuts Q12/Q13/Q19/Q22/Q23 and TACveh/PBRConst v2 (07:13-07:14Z) landed; `diagnostics.cpp:88,199-204,691,1240` has the 16 MB cap + `[LogVol]` top-5; probe MP11] | M | **NEW** (no in-flight lane; `postfx_temporal` only covers history) |
| 60 | I | I low FPS: `UpdateFrontBuffer` copy budget and envmap cadence | `src/render/postfx.cpp` (`UpdateFrontBuffer`, `:1246-1320`), `src/render/envmap.cpp`, `src/render/depthPrepass.cpp` | `perf-ranking.md` notes "7 copies, 4 coalesced" per filter switch and unmeasured `UpdateFrontBuffer` cost; `baseline-parity-postfx.md` rows name the envmap cadence. [blocked on postfx.cpp: `UpdateFrontBuffer` copy budget serialized behind slim] [progress 2026-12-24 01:56Z: run on build 2,837,504 - 30-96 FPS typical, heavy scenes 6-18; slim complete so the `UpdateFrontBuffer` copy budget is unblocked] | Copy count per frame and ms per copy printed for the 3 FPS frame; cutting the copies/cadence raises FPS with no visual delta in the same run. | M | **partial**: `postfx_temporal` (new copy-cost lane is NEW) |

## J. Wave-2 rows (ids 61-78)

Opened after the 18:00-20:00 receipts and report wave; 69-70 appended after the
20:25-20:40 wave; 71-78 appended after the 20:40-21:05 wave. Ids continue at 61
because 41-60 are already theme I; rule 3 (stable handles) wins over re-numbering.
Every row cites the report/section or tree file it came from.

| id | area | file(s) | why (cited) | proof required | size |
|---|---|---|---|---|---|
| 61 | Radiosity AO gate: `s1` UV domain + `c2` param upload | `shaders/ps/radiosityPS.hlsl:1-66`, `postfx.cpp:2274-2297,2392` | `radiosityPS.hlsl:5-12` declares `c2 aoParams = {strength, floor, power, reserved}` and samples `aoTex` at `IN.texcoord0.xy` (comment `:39-40` assumes the SSAO raster is screen-sized and aligned to the quad), while the colour fetch is remapped through `xform` (`:42-44`); `postfx.cpp:2297` uploads `{aoStrength,0,0,0}`, so `aoFloor`/`aoPower` are permanently 0 and the expose path is the only AO shape available. Whether the SSAO output raster domain (`RadiositySSAOOutputRaster()`, `:2276,2392`) matches the composite quad's `colorfilterVerts` texcoord range is unverified `[INF]`. | One receipt at the radiosity composite printing the AO raster pointer/size + the quad uv range it is sampled with; A/B `radiosityAO=1` with a non-zero floor/power uploaded; if the domain mismatches, the AO modulation is constant/inverted and the receipt proves it before any shader edit. [done 2026-12-23 `c2.zw` = frontbuffer/screen uv scale uploaded (`postfx.cpp:2303-2306`), `aoUvScale` applied to `IN.texcoord0.xy` for the `s1` fetch (`radiosityPS.hlsl:47,67`), `[RadAOC] c2={...} aoRas=/drawRas=/workRas=/fb=/quadUV=` receipt (`postfx.cpp:2309-2318`)] | S |
| 62 | Wire `sunShadow` M1 (extends row 23 with the wave-2 build fact) | `render/sunShadow.h/.cpp`, `core/main_config.cpp`, `build/skygfx.vcxproj`, `buildingPipe.cpp` caster, `postfx.cpp` composite | `shadows-master.md` §5 #12 (PP-11) is the M1-M4 plan; `sunShadow.cpp:430,596` already gates on `config->sunShadowEnable`; `build/skygfx.vcxproj` has **zero** `sunShadow` entries (grep 0 hits) so the module is not compiled, and there is no caster call in `buildingPipe.cpp` or composite call in `postfx.cpp`. Row 23 is the plan row; this row is the dispatchable build-wiring slice. [done 2026-12-23 wiring landed: `sunShadow.h` at `build/skygfx.vcxproj:149`, `sunShadow.cpp` at `:302`; `sunShadowEnable` parsed/clamped/written + `SunShadow_SetEnabled` (`main_config.cpp:525-529,2116-2118,2411-2412,2468,3110`); caster `buildingPipe.cpp:3919-3934`; composite `postfx.cpp:6556`; release `postfx.cpp:7149`; enable A/B run tracked as row 69] | `sunShadow.cpp` in `build/skygfx.vcxproj`, config key `sunShadowEnable` parsed; `makePS`/RT receipts on; sun map off = identical frame, on = shadow visible without PCF in the PBR shaders (`upgrade-ladder.md` §4 U4 criterion 1). | L |
| 63 | PostFX slim steps 2-33 per `docs/reports/postfx-slim-plan.md` | `src/render/postfx.cpp` (11,753 lines at 20:40Z), `postfx_internal.h` [NEW], 33 role TUs, `build/skygfx.vcxproj` | Plan §2-§3: steps 1-33 (step 1 `postfx_receipts` already landed; step 2 `postfx_state.cpp` landed 20:30Z, in `build/skygfx.vcxproj:278`, `postfx_internal.h` at `:142`, `postfx.cpp:7` includes it); §4 dependency order puts `postfx_state`/`postfx_guard`/`postfx_utils` (steps 1-3) first; §5 is the P/M/D/B proof per step; §6.1 lists the files every move step writes. `postfx.cpp` is serialized (How-to-use rule 2), so one step per wave; row 46/47/49 lanes must not overlap a live move step. Steps 3-33 remain unapplied (step 3 in flight). [progress 2026-12-23 21:05Z: slim steps 1-11 landed as 11 role TUs (`postfx_receipts`, `postfx_state`, `postfx_guard`, `postfx_utils`, `postfx_colorcycle`, `postfx_frontbuffer`, `postfx_luminance`, `postfx_ivgrade`, `postfx_newfx`, `postfx_fx_helpers`, `postfx_wfreceipt`; `build/skygfx.vcxproj:141,277-287`); `postfx.cpp` = 9,007 lines at 20:59Z (was 11,753 at 20:40Z); remaining plan steps are `postfx_radiosity_vcs.cpp` (plan §3 step 11) through step 33 - tracked as row 78] [progress 2026-12-23 21:30Z: steps 11-15 landed - `postfx_radiosity_vcs.cpp` (21:02), `postfx_radiosity.cpp` (21:04), `postfx_radiosity_body.cpp` (21:07), `postfx_ivgrade_draw.cpp` (21:18), `postfx_colourfilter.cpp` (21:27, registered `build/skygfx.vcxproj:292`); 16 TUs at `build/skygfx.vcxproj:277-292`; `postfx.cpp` = 7,169 lines at 21:27Z; next step per plan is 16 `postfx_colourfilter_modern.cpp` (`postfx-slim-plan.md:108`); still blocked on the serialized slim move] [progress 2026-12-23 22:35Z: steps 16-29 landed - `postfx_colourfilter_modern.cpp` (21:29), `postfx_colourfilter_dispatch.cpp` (21:32), `postfx_fx_passes.cpp` (21:34), `postfx_ivgrade_draw.cpp` (21:34), `postfx_fx_post.cpp` (21:36), `postfx_depth.cpp` (21:51), `postfx_ssao.cpp` (21:54), `postfx_ssao_overhaul.cpp` (21:56), `postfx_smaa.cpp` (21:59), `postfx_smaa_init.cpp` (22:03), `postfx_smaa_pass.cpp` (22:05), `postfx_ibl.cpp` (22:07), `postfx_normal.cpp` (22:09), `postfx_pipechain.cpp` (22:27, registered `build/skygfx.vcxproj:305`), `postfx_pipechain_pass.cpp` (22:31, not yet in vcxproj); `postfx.cpp` = 1,778 lines at 22:31Z; remaining steps 30-33 (`postfx-slim-plan.md:117-120`); deployed ASI 2,784,256 bytes (22:28Z)] [progress 2026-12-24 01:05Z: steps 30-32 landed - `postfx_atmos.cpp` (`build/skygfx.vcxproj:307`) and `postfx_reset.cpp` (`:308`) 00:52Z, `postfx_colourfilter_switch.cpp` (548 lines, `ColourFilter_switch` `:24`) 01:03:49Z (`build/skygfx.vcxproj:309`); `postfx.cpp` = **520 lines** at 01:03:44Z (was 1,778 at 22:31Z); 33 postfx role TUs registered `build/skygfx.vcxproj:277-309`; only step 33 `postfx_finaleffects.cpp` remains (`DrawFinalEffects` still `postfx.cpp:148`) - `[blocked on postfx.cpp]`; deployed ASI 2,825,728 bytes 01:01Z, re-deployed 2,827,776 bytes 01:05:07Z] [done 2026-12-24 PostFX slim COMPLETE: `postfx_finaleffects.cpp` landed 01:09:57Z (`DrawFinalEffects` `:34-35`), `postfx.cpp` = 353 lines at 01:08:00Z, 34 role TUs `build/skygfx.vcxproj:277-310`, built + deployed ASI 2,836,992 bytes 01:11:06Z (2,837,504 bytes 01:30Z)] | Per step: §5.1 manifest, §5.2 line multiset, §5.3 dumpbin closure, §5.5 green `--rebuild`, step committed by itself (§5.6). | XL (33 × S) |
| 64 | Class C block-grid: bisect sheet still unrun | INI `grainEnable` -> `radiosityEnable` -> `ssaoEnable` -> `smaaEnable`; `postfx.cpp`; `blockgrid-receipts.md` | **[OPEN-PROBE]** `screenshot-issues-register.md` §C (status **OPEN**, sheet exists, never run); `blockgrid-receipts.md` §4 ranks M1 480x270 IBL probe `s3` magnified at wrong filter/UV scale, M3 bloom half-res mip, M4 radiosity composite/blur scale, M5 SMAA temporal fallback, M6 2048 front buffer vs 1920x1080 copy; §0 notes no `blockgrid` switch exists in INI/config. Overlaps rows 15/46/47 - run the sheet once, do not add a fourth duplicate lane. | One frame at the S9/S10 corner per lever; the matching `[Radiosity*]`/`[SMAASum]`/`[BloomInfo]` receipt changes at the first lever that clears the mosaic; no receipt names the mosaic at baseline `[V]`. [progress 2026-12-24 01:05Z: `[blocked on postfx_radiosity lane]` (`postfx_radiosity*.cpp` legacy sync 00:54Z); `[blocked on postfx.cpp]` for step 33] [progress 2026-12-24 01:56Z: run on build 2,837,504 still shows block-grid black squares with colored dots; both blockers landed 01:09-01:10Z; sheet still unrun] [progress 2026-12-24 07:15Z: Q32 landed - `[GridProbe] ibl_capture ... smp=min/mag/mip/addr` (`postfx_ibl.cpp:271`); sheet still unrun (MP8)] | S |
| 65 | Class G magenta palms/ground strips: R1 harness variant vs R2 alpha class | `buildingPipe.cpp:2351-2370` (`kBlackMassBisect`, variants), `treeWind.cpp:27,141,259,361`, `texalpha.cpp`, `bld_material.cpp:67,140,159` | **[OPEN-PROBE]** `screenshot-issues-register.md` §G status **OPEN**; `pink-yellow-halo-analysis.md` §1.2-§1.4: the magenta capture `otO7hajGd0` maps to the only session running the `[BldBisect]` harness (92 lines, 8,640 `pipe=ps2`, 45 verdict groups), capture 19 s past log end so the variant is unrecorded; R1 variant frame medium-high, R2 `[Tree] newtreeleaves128 hasAlpha=0 ref=100 tac=3` / `[TreeAlpha] profile=0 psBind=0` medium, R3 texdb miss unsupported. §4 P1 probe sheet. [progress 2026-12-24 07:15Z: `kBlackMassBisect` harness still on disk, master switch default false (`buildingPipe.cpp:3073`; removal still owned elsewhere); magenta-wall chroma narrowed by `class-g-splat-gate-code-proof.md` (R1 PASS for `block2_high`/`gen_chrome`/`sjmlaeloda999`/`ws_dudelogo`); L3 blend pin landed `buildingPipe.cpp:948-963`; `bldSplatTerrainOnly` still absent (Q24); probe MP2/MP3/magenta wall] | Rebuild with `kBlackMassBisect=false` (`buildingPipe.cpp:2370`), shoot the magenta view: pink gone = harness variant (R1); if it survives, `[BldTex]`/tree-alpha verdict names the palm texture + chosen class and a neutral fallback replaces magenta (R2). | S |
| 66 | Class H flat yellow mission markers: grade path vs blend/z state | `postfx.cpp` (`ColourFilter_switch`, `PostGrade`), `transparency.cpp`, `zstate.cpp`, `spriteWindow.cpp` | `screenshot-issues-register.md` §H status **OPEN**, ownership ambiguous ("only if markers are corona draws would rows 28/29 apply"); rows 57/58 carry the mechanism hypotheses; no lane owns a marker-specific path. [blocked on postfx.cpp: grade-path side serialized behind slim] [blocked on postfx_colourfilter_modern lane 01:05Z: legacy sync in flight in `postfx_colourfilter_modern.cpp` (00:53Z); `[blocked on postfx.cpp]` for step 33 `postfx_finaleffects.cpp`] | Frame with a marker: `[PostFX-REPORT]` grade constants + state probe at the marker draw (blend, zwrite, zfunc, aref); A/B `colorFilter=LEGACY` and `depthPrepassEnable=0`; marker regains shading at the first lever with a matching receipt. | M |
| 67 | Class I low FPS: cost outside the PERF scopes | `debugmenu_ui.cpp:5544-5558` (FPS overlay), `diagnostics.cpp`, `postfx.cpp`, `main_config.cpp`, `perf-ranking.md` | `screenshot-issues-register.md` §I status **OPEN**, no perf lane exists; `perf-ranking.md`: 9-12 FPS cutscene vs 95-140 FPS open world, instrumented postfx averages 0.005 ms; Dec 23 frame is 3 FPS (`issue-ranking.md` §4.1, `F6b0wktRxK.jpg`); rows 59/60 are the hypotheses (filter/tonemap/SMAA/`UpdateFrontBuffer` copy budget). [progress 2026-12-24 01:56Z: run on build 2,837,504 - performance much better than the 3 FPS baseline (30-96 FPS typical, heavy scenes 6-18); diagnostic buckets still unrun (row 76)] | Per-frame timing buckets around filter switch / tonemap / SMAA / `UpdateFrontBuffer` on the 3 FPS frame; one bucket accounts for a majority of frame time, then the copy budget/cadence lever raises FPS with no visual delta. | M |
| 68 | `shadowContract.cpp` `kSvColumnName` off-by-one + stale COLORWRITE comment | `src/render/shadowContract.cpp:829-831` (names), `:1181-1186` (comment), `src/render/statecontract.h:72-117` (enum) | `ScState` has 14 base columns + 1 `SC_BASE_COUNT` hole + 15 extended = `SC_COUNT` 30 (`statecontract.h:72-117`), but `kSvColumnName[SC_COUNT]` has **29** initializers (`:829-831`), so index 14 (the hole) consumes `"se"` and every extended label from `SC_StencilEnable` (15) to `SC_StencilPassCCW` (28) is shifted by one; element 29 is left NULL. `stateD3D` returns `D3DRS_FORCE_DWORD` for the hole (index 14) and for `SC_TextureRaster` (29) (`statecontract.cpp:101,154-159`), so the `:860` loop skips both and the NULL slot is not printed today - every extended label it does print is still off by one. Separately `:1181-1186` still says `SP_ShadowVolume` pins COLORWRITE to NONE - the profile pins ALL (`shadows-master.md` §2.2, `baseline-parity-windows.md` row 9). | `kSvColumnName` has a `[SC_BASE_COUNT]` placeholder or is indexed by `i - SC_BASE_COUNT` for the tail; `SvFormatColumns` skips the hole; a `[SV-IN]` line shows `se/sf/sr/sm/sw/sfl/szf/sp/2s/cf/cfl/czf/cp/sh/tx` against the right columns and no `?=` for index 29; the `:1181` comment replaced to say ColorWrite ALL. [done 2026-12-23 `kSvColumnName` now has 30 entries with a `"--"` sentinel at index 14, so every extended label sits at its enum index and `"tx"` fills 29 (`shadowContract.cpp:831-834`); `SvFormatColumns` skips both `FORCE_DWORD` slots (`:861-865`); `:1182` now says SP_ShadowVolume pins COLORWRITEENABLE to ALL] | S |
| 69 | `sunShadow` enable A/B run (the proof still owed by rows 23/62) | INI `sunShadowEnable=0/1`; receipts `sunShadow.cpp:430,596`; `build/skygfx.vcxproj:149,302` | **[OPEN-PROBE]** [NEW] Wiring landed at 20:40Z (rows 23 and 62 done): vcxproj entries, `sunShadowEnable` key, `SunShadow_SetEnabled` (`main_config.cpp:525-529,2116-2118`), caster `buildingPipe.cpp:3919-3934`, composite `postfx.cpp:6556`, release `postfx.cpp:7149`. No run has yet shown `sunShadowEnable=1` active. [progress 2026-12-23 21:05Z: skip receipts `SunShadow_LogSkip` with `[SunShadow] skip reason=<name> (n=)` first 4 per reason (`sunShadow.cpp:91-146,542-553,714-718`) + interior gate `SunShadow_InInterior` on `CGame::currArea` (`sunShadow.cpp:154-156`, caster `:542`, composite `:714`) landed; run sheet `docs/reports/sunshadow-enable-runsheet.md` (20:34Z) gives the exact INI/receipt steps; the A/B run itself is tracked as row 72] | One session each with `sunShadowEnable=0` and `=1`: off = identical frame, on = shadow visible without PCF in the PBR shaders (`upgrade-ladder.md` §4 U4 criterion 1); `makePS`/RT receipts on and no new crash; default INI stays `0` (`main_config.cpp:2411-2412`). | S |
| 70 | `legacyFaithful` steps 1-5 (master switch to vanilla SA path) | `src/core/main_config.cpp:2120-2124`, `src/skygfx.h:1009-1011`; gate targets per `docs/reports/legacy-faithful-plan.md` §2 | **[OPEN-PROBE]** [NEW] `docs/reports/legacy-faithful-plan.md` §3 gives a five-step order (1 ped superset, 2 building pipe + state shield, 3 windows/stencil/corona/sprite + interior sun, 4 water + PostFX chain, 5 vehicle) with acceptance per step; only the config key is read (`main_config.cpp:2120-2124`, `[LegacyFaithful] enabled=`), and grep shows **no** consumer gate in `src/` outside `main_config.cpp`/`skygfx.h`, so `legacyFaithful=1` is currently a no-op. [progress 2026-12-23 21:05Z: gates landed outside `postfx.cpp` - ped/chars (`main_ped.cpp:147,284-294`, `chars.h:5-11`, `chars_contract.cpp:80-562`, `chars_ambient.cpp:232,341`, `chars_texture.cpp:87,313`, `chars_render.cpp:168,798-861`), building (`buildingPipe.cpp` 49 hits), vehicle (`vehiclePipe.cpp:1783,2089,2184,3703,3790,3872,3915`), windows/state/shield (`zstate.cpp:10-17,49-191`, `corona_window.cpp`, `coronaShield.cpp`, `spriteFlushShield.cpp`, `shadowContract.cpp`, `interior_shadows.cpp`), water (`waterPipe.cpp:33-40,68,365`, `main_hooks.cpp:562-569`, `main_scene.cpp:1338-1340`, `main_lights.cpp:225-229`), temporal (`postfx_temporal.cpp`, 4 hits); remaining only the `postfx.cpp` F1-F19 gates, blocked on the slim split - tracked as row 71] | One step per wave in the §3 order: the §1 divergence rows that step names are skipped under `legacyFaithful=1` and unchanged under `=0`; parity frame/state receipt per step (§3 acceptance); defaults stay `0` (`main_config.cpp:2421-2422`). | L (5 steps) |
| 71 | `legacyFaithful` F1-F19 postfx.cpp gates (the only remaining row-70 work) | `src/render/postfx.cpp` (9,007 lines at 20:59Z), `docs/reports/legacy-faithful-plan.md` §2.2/§2.3 (gates at rows F1-F19), `postfx_temporal.cpp` F10 | **[NEW]** [blocked on slim split] Row 70's gates outside `postfx.cpp` landed (ped, building, vehicle, windows, water, temporal, w3); grep for `legacyFaithful`/`lf()` in `postfx.cpp` returns **0 hits**, so F1-F19 are unapplied. The plan's §2.2/§2.3 gate rows list the steps: **F1** colour-filter input skip PS2->PC conversion + `rgb1Mult/rgb2Mult` (`legacy-faithful-plan.md:273`); **F2-F6** colour-filter dispatch - skip PS2/Mobile/III/VC/VCS/Modern/GTAIV variants, route to vanilla PC, and `&& !lf()` on the PBR->MODERN force (`:274-275`); **F7-F8** radiosity shader path + VCS trails skip so classic `RadiosityBody` runs (`:276`); **F9-F19** mod-only effect call sites/gates - F9 film grain, F10 motion blur (+ `postfx_temporal.cpp:605` defence `:278`), F11 height fog, F12 god rays/sun shafts, F13 SSAO, F14 SMAA, F15 FXAA3, F16 bloom, F17 DOF, F18 chromatic aberration, F19 normal buffer (`:277`). Blocked: `postfx.cpp` is serialized and under the slim moves (rows 63/78), so the gates land after the slim split (or on the moved TUs). [progress 2026-12-23 21:30Z: design doc `docs/reports/postfx-legacy-gates-design.md` (21:03Z) exists - anchors each gate by function name, lists F1-F19 placement and the TU-local `lf()` convention; `postfx.cpp` still has 0 `legacyFaithful` tests; still blocked on the slim move] [progress 2026-12-23 22:35Z: all `postfx*.cpp` TUs still 0 `legacyFaithful`/`lf(` hits; a F1-F19 placement-map lane is in flight (row 83); the slim move has reached step 29 of 33 (`postfx.cpp` 1,778 lines at 22:31Z)] [progress 2026-12-24 01:05Z: placement map landed (`docs/reports/legacy-faithful-f1-f19-placements.md`, row 83 done); gates are landing TU-by-TU - F7/F8 in `postfx_radiosity_body.cpp:48,73-99`, F10 in `postfx_temporal.cpp:792-799`, F12 in `postfx_atmos.cpp:318-320`, W4/W5/W6/W8 in `coronaShield.cpp:11-17,354,605,704,796,994`, `corona_draw.cpp:4-9,242`, `main_lights.cpp:273-277`, `[LegacySync]` in `shadowContract.cpp:1812-2130`; post-slim `postfx.cpp` still has 0 `legacyFaithful` hits and the colourfilter_modern/radiosity/corona/shadowContract legacy-sync lanes are in flight (00:50-00:54Z) - `[blocked on postfx_colourfilter_modern lane]`, `[blocked on corona lane]`, `[blocked on shadowContract legacy-sync lane]`, `[blocked on postfx.cpp]`] [done 2026-12-24 F1-F19 postfx gates landed: `postfx_lf()` predicate `postfx_internal.h:19-33` with one-shot `[LegacyFaithful] postfx gates active`; gates in 20 postfx TUs (`postfx_colourfilter_dispatch.cpp:42-76` F2-F6, `postfx_colourfilter_modern.cpp:39`, `postfx_colourfilter_switch.cpp:102-521` 18 hits, `postfx_finaleffects.cpp:47,69`, `postfx_radiosity_body.cpp:48-99` F7/F8, `postfx_temporal.cpp:792-801` F10, `postfx_atmos.cpp:318` F12, `postfx_pipechain_pass.cpp:54` F19, `postfx_fx_passes.cpp` 2, `postfx_fx_post.cpp` 4, `postfx_normal.cpp` 1, `postfx_pipechain.cpp` 1, `postfx_smaa_pass.cpp` 1, `postfx_ssao.cpp` 1, `postfx_ssao_overhaul.cpp` 1, `postfx_state.cpp` 1, `postfx_colourfilter.cpp` 3, `postfx_radiosity.cpp` 1, `postfx_radiosity_vcs.cpp` 2, `postfx_wfreceipt.cpp` 1); `postfx.cpp` 0 hits; per-gate parity receipt under `legacyFaithful=1` still unrun] | Per gate: the §1 divergence row it names is skipped under `legacyFaithful=1` and unchanged under `=0`; parity frame/state receipt per step (§2.2/§2.3 acceptance); defaults stay `0` (`main_config.cpp:2421-2422`). | L (19 gates) |
| 72 | `sunShadow` enable A/B run (rows 23/62/69 proof) | INI `sunShadowEnable=0/1` + `depthPrepassEnable=1`; `docs/reports/sunshadow-enable-runsheet.md`; `sunShadow.cpp:91-146,154-156,542-553,714-718` | **[OPEN-PROBE]** [NEW] Run sheet landed (20:34Z); wiring + skip receipts + interior gate landed; no run has shown `sunShadowEnable=1` active. Sheet facts: key absent from shipped INI, depth alias needs `depthPrepassEnable=1` in both arms, composite returns unless `g_ssaoDepthTex != NULL` (`sunShadow.cpp:644`), binaries preflight 20:33Z found `sunShadowEnable` + `[SunShadow] wiring` in the deployed ASI. | One session each arm (`=0` / `=1`): off = identical frame, on = shadow visible without PCF in the PBR shaders (`upgrade-ladder.md` §4 U4 #1); receipts `[SunShadow] wiring: enable=`, `[SunShadow] skip reason=` absent for target/interior, `makePS`/RT receipts on, no new crash, no `[SunShadow] composite skipped (draw faulted)` (`sunShadow.cpp:910`). | S |
| 73 | Block-grid bisect run (classes C, rows 15/46/47/64) | INI `grainEnable` -> `radiosityEnable` -> `ssaoEnable` -> `smaaEnable`; `docs/reports/blockgrid-bisect-runsheet.md`; `blockgrid-receipts.md` §4 | **[OPEN-PROBE]** [NEW] Run sheet exists (`blockgrid-bisect-runsheet.md`, 18:23Z) and `blockgrid-receipts.md` §4 ranks M1 480x270 IBL probe `s3` filter/UV, M3 bloom half-res mip, M4 radiosity composite/blur scale, M5 SMAA temporal fallback, M6 2048 front buffer vs 1920x1080 copy; no bisect run has been recorded and rows 15/46/47/64 remain unrun. [progress 2026-12-24 01:56Z: run on build 2,837,504 still shows block-grid black squares with colored dots; sheet still unrun] | One frame at the S9/S10 corner per lever; the matching `[Radiosity*]`/`[SMAASum]`/`[BloomInfo]` receipt changes at the first lever that clears the mosaic; screenshot + receipt agree. | S |
| 74 | Magenta / yellow probes after the next run (classes G/H, rows 55-58/65/66) | `buildingPipe.cpp` (`kBlackMassBisect` off), `pink-yellow-halo-analysis.md` §4 P1, `mission-marker-yellow-analysis.md`, `[BldTex]`/`[TreeAlpha]` receipts | **[OPEN-PROBE]** [NEW] `pink-yellow-halo-analysis.md` §1.2-§1.4: magenta capture maps to the only `[BldBisect]` session (R1 harness variant vs R2 alpha class); `[BldBisect]` harness removal is in flight in `buildingPipe.cpp`. Yellow marker ownership still ambiguous (`screenshot-issues-register.md` §H). Both need the next run's receipts before any fix is scoped. | Next run after the harness removal: shoot the magenta view and a yellow-marker view; read `[BldTex]`/`[TreeAlpha]` verdict for the palm material, `[RadAOC]`/`[PostFX-REPORT]` grade constants + marker-draw state probe; pink gone = R1 harness variant, survives = R2 alpha class; marker shading decides rows 57/58/66. | S |
| 75 | Read `[CMP2]` + `[ShadowDark]` from the next run (rows 13/24/44/45) | `shadowContract.cpp:760-766,1398-1452,1580,1802`; `shadow-receipts-runbook.md` | **[OPEN-PROBE]** [NEW] `[CMP2]` bounded full-draw composite probe landed at 20:40Z (`shadowContract.cpp:1398-1452,1541,1580`, read-only install when contract off `:1802`; current tree 22:35Z: `:1587-1760`, receipt `:1724`, install `:1739`, contract-off install `:1997`) and `[ShadowDark]` per-frame composite-count/darkening accumulator exists (`shadowContract.cpp:686,760-766`; current tree `:823-910`); no run has been read for either, so rows 13/24/44/45 still lack the composite blend measurement. | A run log with `[CMP2] site=71167F blend= src= dst= zen= zw= zf= stencil= sref= smask= op=` and `[ShadowDark] frame= composites= alphaSum= (est % darkening)`; compare blend columns against `SP_ShadowDecal` and rank darkening against the black ground blobs. [progress 2026-12-24 01:05Z: `[blocked on shadowContract legacy-sync lane]` (`shadowContract.cpp` 00:52Z, `[LegacySync]` at `:1812-2130`); re-grep `[CMP2]`/`[ShadowDark]` anchors after that lane lands] [progress 2026-12-24 01:56Z: run on build 2,837,504 - `[CMP2]` 123/150 volume-state, now re-interpreted via RW3.6 deferred dirty-list semantics: `[CMP2]` samples the last flushed state before DrawRect (`0x71167F`), NOT proof of swallowed writes (rows 88/92); `[LegacySync]` fixes 1-4 states at pass entry; `[StateCoh] alpha-exit restore!=pin` vtx/ref/fn drift] | S |
| 76 | FPS verification run (class I, rows 59/60/67) | `debugmenu_ui.cpp:5544-5558`, `diagnostics.cpp`, `postfx.cpp`, `docs/reports/fps-causes.md`, `perf-ranking.md` | **[OPEN-PROBE]** [NEW] Class I is still OPEN (`screenshot-issues-register.md` §I): 3 FPS frame Dec 23, 9-12 FPS cutscene vs 95-140 open world, instrumented postfx averages 0.005 ms; diagnostics log volume cut (-66% lines, PERF-scope parse-and-drop `diagnostics.cpp:430-448` + `[LogVol]`) so the run is no longer log-bound. No verification run has shown FPS recovery. | Run the 3 FPS scene + a cutscene with the reduced logging: `[LogVol]` linesPerSec/bytesPerSec bounded, FPS overlay (`debugmenu_ui.cpp:5544-5558`) read against the 3 FPS baseline, per-frame timing buckets around filter switch/tonemap/SMAA/`UpdateFrontBuffer`; one bucket accounts for the majority or FPS is unchanged and class I moves to rows 59/60. [progress 2026-12-24 01:56Z: run on build 2,837,504 - performance much better (30-96 FPS typical, heavy scenes 6-18); still below a clean baseline in heavy scenes] [progress 2026-12-24 07:15Z: log-flood cuts landed (Q12/Q13/Q19/Q22/Q23 + TACveh/PBRConst v2 at 07:13-07:14Z) and `run-0608-triage.md` attributes the 11 FPS overview to logging itself (54.6 MB / 405k lines in 9.3 min); volume/FPS not measured on the new build, probe MP11] | M |
| 77 | Interop MD (cross-module contract note) | no owning file on disk (`find -iname '*interop*'` 0 hits; `grep -ri interop docs/` only hits `docs/superpowers/plans/2026-08-07-smaa-crash-fix.md:21`) | **[NEW]** [no owning report yet] The wave asked for an interop MD; no file exists yet. Scope is the shared-surface contracts between our modules and the game: state layers L1/L2/L3 (`statecontract.cpp`), `pipeUploadPBR` c22/c23 ownership (`pipelinecommon.cpp`), `g_iblTex` raw D3D9 pointer (`skygfx.h`), `ZFUNC`/depth-alias handoff (`postfx.cpp` `ZState_*`, `depthPrePass`/`sunShadow` `g_ssaoDepthTex`), and the legacy-shadow/contract split (`shadows.cpp`/`shadowContract.cpp`). [done 2026-12-23 `docs/reports/interop-contracts.md` (21:33Z) - shared-surface single-writer note with source-verified receipts and 3 comment-only drift notes (`statecontract.h:159`, `buildingPipe.cpp:86`, `vehiclePipe.cpp:195`)] | One doc under `docs/reports/` (or `docs/plans/`) naming each shared surface, its owner TU, the single writer rule, and the receipt that proves the contract; reviewed against the current tree (no stale line citations). | S |
| 78 | PostFX slim remaining steps 12-33 (plan §3 steps 11-33) | `src/render/postfx.cpp` (9,007 lines at 20:59Z), `postfx_internal.h`, `build/skygfx.vcxproj`, `docs/reports/postfx-slim-plan.md` §3 table | **[NEW]** Step 1-11 landed as 11 role TUs (row 63 progress); the plan §3 table lists the remainder: **11** `postfx_radiosity_vcs.cpp`, **12** `postfx_radiosity.cpp`, **13** `postfx_radiosity_body.cpp`, **14** `postfx_ivgrade_draw.cpp`, **15** `postfx_colourfilter.cpp`, **16** `postfx_colourfilter_modern.cpp`, **17** `postfx_colourfilter_dispatch.cpp`, **18** `postfx_fx_passes.cpp`, **19** `postfx_fx_post.cpp`, **20** `postfx_depth.cpp`, **21** `postfx_ssao.cpp`, **22** `postfx_ssao_overhaul.cpp`, **23** `postfx_smaa.cpp`, **24** `postfx_smaa_init.cpp`, **25** `postfx_smaa_pass.cpp`, **26** `postfx_ibl.cpp`, **27** `postfx_normal.cpp`, **28** `postfx_pipechain.cpp`, **29** `postfx_pipechain_pass.cpp`, **30** `postfx_atmos.cpp`, **31** `postfx_reset.cpp`, **32** `postfx_colourfilter_switch.cpp`, **33** `postfx_finaleffects.cpp` (`postfx-slim-plan.md:103-125`). [progress 2026-12-23 21:30Z: steps 11-15 landed as `postfx_radiosity_vcs.cpp`, `postfx_radiosity.cpp`, `postfx_radiosity_body.cpp`, `postfx_ivgrade_draw.cpp`, `postfx_colourfilter.cpp` (`build/skygfx.vcxproj:277-292`); remaining steps 16-33 starting at `postfx_colourfilter_modern.cpp`; `postfx.cpp` = 7,169 lines at 21:27Z] `postfx.cpp` is serialized (How-to-use rule 2); one step per wave, and row 71 (`legacyFaithful` F1-F19 gates) waits on this split. [progress 2026-12-23 22:35Z: steps 16-29 landed as `postfx_colourfilter_modern.cpp` ... `postfx_pipechain_pass.cpp` (on disk 22:31Z, not yet registered); `postfx.cpp` = 1,778 lines at 22:31Z, 28 TUs registered `build/skygfx.vcxproj:277-305`; remaining steps 30-33 `postfx_atmos.cpp`, `postfx_reset.cpp`, `postfx_colourfilter_switch.cpp`, `postfx_finaleffects.cpp` (`postfx-slim-plan.md:117-120`)] [progress 2026-12-24 01:05Z: steps 30-32 landed (`postfx_atmos.cpp` :307, `postfx_reset.cpp` :308, `postfx_colourfilter_switch.cpp` :309; 33 TUs at `build/skygfx.vcxproj:277-309`), `postfx.cpp` = 520 lines at 01:03:44Z; only step 33 `postfx_finaleffects.cpp` remains (`postfx-slim-plan.md:121`, `DrawFinalEffects` still `postfx.cpp:148`) - `[blocked on postfx.cpp]`; the four legacy-sync lanes (`postfx_colourfilter_modern`/`postfx_radiosity`/corona/`shadowContract`) are in flight on their TUs] [done 2026-12-24 steps 12-33 all landed; step 33 `postfx_finaleffects.cpp` 01:09:57Z, `postfx.cpp` 353 lines at 01:08:00Z, 34 role TUs `build/skygfx.vcxproj:277-310`, deployed ASI 2,836,992 bytes 01:11:06Z (2,837,504 bytes 01:30Z)] | Per step: §5.1 manifest, §5.2 line multiset, §5.3 dumpbin closure, §5.4 header/vcxproj touch, §5.5 green `--rebuild`, step committed by itself (§5.6). | XL (23 × S) |

## K. Wave-3 rows (ids 79-87)

Opened 2026-12-23 21:30-22:35 UTC from the wave-3 receipts; every row cites the
report or tree file it came from. Rows 79-82 are probe runs, 83-87 are the
in-flight lanes / follow-ons that have no board row yet.

| id | area | file(s) | why (cited) | proof required | size |
|---|---|---|---|---|---|
| 79 | `Renewed120` 1-key gate verification (rows 1/5 proof) | `E:\games\gtasa_skygfx_plus\Renewed120.ini` (`CutsceneSkeleton`), `docs/reports/veh-av-renewed-rootcause.md` §7 | **[OPEN-PROBE]** [NEW] Root cause report (22:02Z): `Renewed120.asi+0xD41D` reads `CCutsceneObject`-only `+0x17C`/`+0x180` past a plain `CObject`; the feature is gated by `Renewed120.ini` `CutsceneSkeleton=1` (wide key `0x1002931C`, live flag `+0x100360C2`). Report §7 gives 3 tests: (1) `CutsceneSkeleton=0`, (2) `Interpolate=0`/`LogicHz=0` bisect, (3) skygfx moved aside + first-chance debugger. | One 10-20 min run with `CutsceneSkeleton=0`: 0 `VEH[` at `Renewed120.asi+0xD41D` in `skygfx_dbg_*.log`, no new `skygfx_veh_*.dmp`; then the `Interpolate=0/LogicHz=0` run for the bisect; skygfx should not be touched. | S |
| 80 | `[WhiteFrame]` white capture run (rows 31/48/49 proof) | `postfx_wfreceipt.cpp:156-190`, `postfx_colourfilter_modern.cpp:592`, `postfx_receipts.cpp:442-456`, `whiteframe-analysis.md` | **[OPEN-PROBE]** [NEW] Real tonemap-input histogram landed in the slim moves (`in p99/mean/clip` + `inValid=` + `bloomMipsCreated=` + `bloomMipMax=` in the `[WhiteFrame]` line, cadence keyed on the per-call counter so `in p99=-1` is gone); no run has read a white frame with the fixed line yet. [progress 2026-12-24 01:05Z: `[WfStage]` per-stage whiteout bisect instrumentation landed - arm + bounded per-stage luma + one-shot `[WfStage] armed`/`stage=` lines (`postfx_wfreceipt.cpp:164-303`, decls `postfx_internal.h:224-231`), sample sites in `postfx_colourfilter_switch.cpp:89,352,371,375,383,431,472,476,495,502,509,514,519,523` and `postfx_colourfilter_modern.cpp:152-154,631-636`; `whiteout-timeline.md` (00:51Z) ranks DrawGodRays > DrawHeightFog > Bloom on the 23:49 session; run still unrun] [progress 2026-12-24 01:56Z: run on build 2,837,504 - whiteout absent: `[WhiteFrame]` 0 lines; `[WfStage] armed` (`postfx_wfreceipt.cpp:187-194`) + two non-white `[WfStage]` events; no white capture yet] | A run that captures a white frame: `[WhiteFrame] src=both|mod ... in p99=... inValid=1 bloomMipsCreated=0|1`; `src=both` = tonemap-input origin, `mod` + bloom mip = bloom carrier; read `passes p1..p5` to split the stage. | S |
| 81 | Next-run probe checklist + confirmation reads (rows 7/30/2/1) | consolidated checklist (in flight), `postfx_ivgrade_draw.cpp:257,298`, `postfx_fx_passes.cpp:334`, `texdb_detail.cpp:229` | **[OPEN-PROBE]** [NEW] Code-side fixes landed this wave that only need a receipt read on the next run: `DrawIVGrade` camera End/Begin fence + failure receipts (row 7), `[FX] SunShafts armed+drawn` (row 30), `[TexdbDetail] shutdown skip destroy` and no `VEH[` at `007F36C2` (row 2), 0 `VEH[` at `Renewed120.asi+0xD41D` (row 79). A consolidated probe checklist doc is in flight. [done 2026-12-24 `docs/reports/next-run-probe-checklist.md` (22:33Z) - class A-I primary receipts + zero-hit gate + emitter file:line anchors read from the 22:30-22:33Z tree] | One clean exit + gameplay run: grep `skygfx_dbg.log` for `DrawIVGrade: frame-copy raster create failed`/`RwCameraBeginUpdate FAILED` (expect 0), `[FX] SunShafts armed+drawn` (if `sunShaftsEnable=1`), `[TexdbDetail] shutdown skip destroy`, `007F36C2` (expect 0), `Renewed120.asi+0xD41D` (expect 0 with row 79 INI). | S |
| 82 | Shadow bias model implementation + R1/R2 run (row 26 follow-on) | `shadows.cpp:1076-1212`, `state_profiles.cpp:88-92,142-168`, `docs/reports/shadow-bias-model.md` §3-§4 | **[OPEN-PROBE]** [NEW] Audit landed 21:55Z: 16 bias sites, exe truth (`0x859934`=0.06f, `0x8CD4F0`=2.0f, `0x8CD4EC`=2^-24), proposed `[Shadows] shadowBiasModel` gate (default off), `[ShadowBias] span=decal|volume ... dbias= sbias=` receipt, R1 model+legacy / R2 model+contract runsheet; implementation lane in flight (no `shadowBiasModel` in `src/` yet). [progress 2026-12-24 01:05Z: implementation landed 22:33-22:34Z - `shadowBiasModel` default 0 parsed/clamped/INI-written (`main_config.cpp:2348-2359,2530-2531,2681,2867`, `skygfx.h:1014-1019`), `sc.biasModel` (`shadows.cpp:759`), `Shadows_BiasModelEnabled`/`Shadows_ComputeBias`/`Shadows_BiasReceipt`/`Shadows_BiasAppliedReceipt` (`shadows.cpp:1074,1193,1214,1244,1308-1309`; `shadows.h:401-410`), apply/restore around decal span (`shadowContract.cpp:242-349,735-744`); runsheet `docs/reports/shadow-contract-ab-runsheet.md` (22:35Z, arms R0-R3, R2 needs rebuild) - row 26 done, R1/R2 arms still unrun; `[blocked on shadowContract legacy-sync lane]` for the contract-arm run] [progress 2026-12-24 01:56Z: shadow-bias default-off re-verified in tree (`main_config.cpp:2348-2350,2530-2531`; forced 0 under `legacyFaithful` `:1013`; `shadows.cpp:1088` gate); R1/R2 arms still unrun] | Gate lands with default off and is behaviour-neutral at reference (`nearMult=2.0`); R1/R2 arms per report §4 print `[ShadowBias]` and `[ShadowFix] ... z-offset <0.060*slope*prec>`; no peter-panning beyond N texels on the acne A/B (`upgrade-ladder.md` §4 U4 #2). | M |
| 83 | `legacyFaithful` F1-F19 placement map (row 71 companion) | `docs/reports/postfx-legacy-gates-design.md`, `postfx*.cpp` TUs, `docs/reports/legacy-faithful-plan.md` §2.2/§2.3 | **[NEW]** (in flight) Placement-map lane in flight per the 22:35Z dispatch; as of 22:35Z no new file on disk and every `postfx*.cpp` TU still has 0 `legacyFaithful`/`lf(` hits. Row 71 owns the gate application; this row owns the per-TU placement map that the slim moves changed (gates now belong in `postfx_colourfilter_modern.cpp`, `postfx_colourfilter_dispatch.cpp`, `postfx_fx_passes.cpp`, `postfx_fx_post.cpp`, `postfx_ssao*.cpp`, `postfx_smaa*.cpp`, `postfx_ibl.cpp`, `postfx_pipechain*.cpp`, `postfx_reset.cpp`, `postfx_colourfilter_switch.cpp`, `postfx_finaleffects.cpp`). | A placement-map doc (TU + function + anchor line per F1-F19) reviewed against the current tree; no gate applied until the slim move finishes. [done 2026-12-24 `docs/reports/legacy-faithful-f1-f19-placements.md` (22:32Z) - per-TU F1-F19 placement map anchored by function name; gates are landing TU-by-TU in the legacy-sync lanes (row 71)] | S |
| 84 | SSAO shader lane (in flight) | `shaders/ps/SSAO.hlsli` (22:31Z), `SSAO.hlsl` (22:44Z), `SSAO_Temporal.hlsl` (22:45Z), `SSAO_VertexDepth.hlsl` (22:48Z) | **[NEW]** (in flight) These four shader files were written 22:31-22:48Z; `resource.rc` / CSO state not re-checked by this docs lane. Also carries the MASTER-TODO §3 fold-in item "`SSAO_Temporal` double-remaps its kernel hash" (`SSAO_Temporal.hlsl:145`) and the SSAO history/validity items. | Lane report with the shader diff and a clean `fast_build.py --shaders` (113/0 or better); verify the `SSAO_Temporal.hlsl` hash remap is fixed and the CSOs are rebuilt before the next run. [done 2026-12-24 `SSAO.hlsli` guards landed: `SSAO_ZERO_EPS`/`SSAO_DENOM_EPS` 1e-7 (`:30-35`), signed-denominator magnitude clamp (`:50-52,80-82`), zero-length tangent guard (`:96`), neighbour-depth validity (`:159,177`); SSAO CSOs rebuilt 22:32Z (`resources/cso/SSAO*.cso`); `SSAO_Temporal.hlsl` hash path is single-remapped (`:64-72,136-151`)] | S |
| 85 | Dead-source inventory | `src/` (caller-less defs), `docs/MASTER-TODO.md` §3 fold-in | **[NEW]** [no owning report yet] Scattered dead API items exist with no single inventory: `Shadows_LegacyDecalAlpha` has no caller (`shadows.cpp:640`, decl `shadows.h:332`, per `docs/reports/shadow-bias-model.md` §1 row 16); `chars_init`/`chars_shutdown` no callers (`chars.h:48-49`); `EDEDPluginAttach` never called (`extendedplg.cpp:45`); `TreeWind_UploadWindExt` never called (`motion_fx.cpp:362`, decl `treeWind.h:96`); `ModeManager_*` inert stubs (`debugmenu_ui.cpp:992`); temporal framework dead (`temporal.cpp:182`). | One table (symbol, def file:line, decl, who should call it or "delete") reviewed against the current tree; each entry either wired or removed with a receipt. [done 2026-12-24 `docs/reports/dead-source-inventory.md` (01:14Z) landed - re-verified every row-85 citation against the tree (167 .cpp, 153 ClCompile; 9 unreachable headers; `EDEDPluginAttach` highest-impact dead symbol; two old items stale: `chars_init`/`chars_shutdown` wired, `TreeWind_UploadWindExt` absent) - inventory closed, per-symbol wiring still to dispatch] | S |
| 86 | Menu comment/UI cleanup (in flight) | `src/core/menu_*.cpp` (newest `menu_sections.cpp` 20:05Z), `docs/MASTER-TODO.md` §3 | **[NEW]** (in flight) Menu cleanup lane in flight per the 22:35Z dispatch; no write since 21:30Z in `src/core/menu_*.cpp`. Carries the legacy-debug-menu table drift item (`vehPipeStr`/`buildPipeStr`/`colFilterStr`, `debugmenu_ui.cpp:221-223,243,256`) and the stale menu text at `menu_settings.cpp:548` (bias comment names only the legacy path). [done 2026-12-24 `menu_settings.cpp`/`menu_presets.cpp` 22:34Z: shadow-mode surface unified with duplicate legacy DebugMenu Ped/Stencil rows removed (`menu_settings.cpp:497-500,512-518`), `[dead]` grade keys labelled (`:943-1008`), stale bias help text replaced (`:545-549`)] | Menu strings/tables match the enums in `skygfx.h`; no `[dead]`/stale comment left; one default-settings smoke run with the menu opened. | S |
| 87 | Carry-over lane receipts: `ragdoll_death`, `texalpha`, `bld_material` (in flight) | `src/extras/ragdoll_death.cpp` (20:16Z), `src/render/texalpha.cpp/.h` (19:17Z), `src/render/bld_material.cpp` (20:39Z) | **[NEW]** (in flight) Three lanes named in the 22:35Z dispatch as in flight; no write since 21:30Z in any of these files. Open items they carry: `applyImpulse` world-point vs COM offset (`ragdoll_death.cpp:815,831`), death-ragdoll raw pointer validation (`:82-83,1170-1228`), `DismemberState` leak (`:431`); texalpha/TAC classification for magenta foliage (rows 55/56/65); `[BldTex]`/`[BldIblSamp]` receipts (`bld_material.cpp:152-200`). [done 2026-12-24 ragdoll placement audit `[RagdollDeath] placement checked ok` (`ragdoll_death.cpp:535-542`), COM-relative `applyImpulse` offset (`:1019-1023`), guarded `dismemberState` release (`:611-617,1155`); TACveh flood cut `[TACvehSum]` 5 s summary + set-index hash mix (`texalpha.cpp:23-26,42-51,84`) and budgeted `[TACveh]` (`vehicle_state.cpp:31-50,78-96`), both 22:31Z; `bld_material.cpp` unchanged since 20:39Z] | Each lane's receipt with file:line evidence against the current tree; row 74 probes read after the next run. | M |

## L. Wave-4 rows (ids 88-92): RW3.6 deferred-state follow-ups

Opened 2026-12-24 02:05 UTC from the 01:52-01:56 run on build 2,837,504. The run
re-read `[CMP2]`, `[LegacySync]`, `[StateCoh]` and `[BldBlack]` against the RW
3.6 deferred state model: `RwD3D9SetRenderState` (`0x7FC2D0`) stages pending[]
plus a dirty list and `_rwD3D9RenderStateFlushCache` (`0x7FC200`) flushes it
before every draw (`pipeline_state.cpp:636-637,1400-1417`). Every row cites the
tree file or the run receipt it came from.

| id | area | file(s) | why (cited) | proof required | size |
|---|---|---|---|---|---|
| 88 | Shadow state latch/flush under RW3.6 deferred state | `src/render/shadowContract.cpp` (`LegacySync_Reconcile` `:2108`, `ShadowLegacySync_hook` `:2172`, `LegacySync_ApplyOne` `:1983`, `LegacySync_ApplyTexture` `:2052`), `src/render/pipeline_state.cpp` (`pipeL3Set` `:376`, `pipeDeviceStateSet` `:594`) | **[NEW]** 01:52-01:56 run (build 2,837,504): `[CMP2]` 123/150 volume-state is NOT proof of swallowed writes - under RW3.6 deferred dirty-list semantics `[CMP2]` at `0x71167F` samples the last flushed state before `DrawRect` (`shadowContract.cpp:1724,1783`); `[LegacySync]` fixes 1-4 states at pass entry (`shadowContract.cpp:2108-2169`, receipt `:2156`). The shadow pass spans write via `RwRenderStateSet` (deferred) and via raw `pipeL3Set` (immediate): the latch (`0xC9A4EC` texture-alpha latch, `shadowContract.cpp:2040-2072`) and the flush boundary decide which leg wins. | One run with a pre-draw flush/latch receipt in the shadow spans: `[CMP2]` read after the `_rwD3D9RenderStateFlushCache` push (or paired with the pending[] value) matches the `SP_ShadowDecal`/`SP_ShadowVolume` columns; 0 `[CMP2]` volume-state mismatches out of 150; `[LegacySync]` repairs drop to 0 after the first pass. [progress 2026-12-24 07:15Z: Q33 paired `rw/drv/dev/pend` `[CMP2]` read landed (`shadowContract.cpp:1707-1722`); Q42 RW3.6 deferred-state doc landed (`rw-deferred-state.md`, row 92 done); Q39 shared `ShadowBias_Save/Apply/Restore` helper in `sunShadow.cpp:525-562`; run proof is MP5/MP6] | M |
| 89 | `pipeline_state` flush ordering vs `[StateCoh] alpha-exit restore!=pin` | `src/render/pipeline_state.cpp:1255-1259,1280-1310` (`pipeExitAlphaMode`), `src/render/statecontract.cpp` (`stateTxnEnd` `:313-327`) | **[NEW]** 01:52-01:56 run: `[StateCoh] alpha-exit restore!=pin` drift on `vtx/ref/fn` (`pipeline_state.cpp:1297-1304`). The exit restores L1/L2, runs ONE `_rwD3D9RenderStateFlushCache()` (`:1259`) then re-pins L3 (`:1285-1293`); the same order question applies to `stateTxnEnd` (one flush per state in the loop, `statecontract.cpp:313-327`). This row owns the ordering audit: which writes are still pending in the RW dirty list when the pins land and whether the flush must run before/after the L1/L2 restore or per span. | Code audit + one run: `[StateCoh] alpha-exit restore!=pin` 0 hits (or the drift explained and receipted as an expected pending[] leg); `stateTxnEnd` flush hoisted out of the per-state loop with a green build and no new `[PipeState]`/`[StateCoh]` drift. [progress 2026-12-24 07:15Z: Q35 flush hoisted out of the per-state loop - single flush now in `state_txn.cpp:401` (`stateTxnEnd`) and `:60` (resync), 0 `_rwD3D9RenderStateFlushCache` calls in `statecontract.cpp`; Q36 `PipeRWFlushAt` + `StateBlockLive` + alphaexit flush-then-pin ordering in `pipeline_state.cpp:107-152,436,560-576`; run proof MP5/MP6] | S |
| 90 | Sprite producer attribution (`flush70CF20` 265k/5 s, `maxSize=2338px`; `CoronaFlush` `cloud1` `tf`) | `src/render/spriteFlushShield.cpp:388,633,661`, `src/core/main_lights.cpp:260`, `src/render/corona_draw.cpp:427-687` (`[CoronaSrc]`), `src/render/coronaShield.cpp:567-570,1127` (`[CoronaFlush]`) | **[NEW]** 01:52-01:56 run: `[SpriteQuad] tag=flush70CF20` counts up to 265k quads/5 s with `maxSize=2338px` half-extent; `[CoronaFlush]` s0 `tex=cloud1` `tf` garbage. `docs/reports/giant-triangle-origin.md` (01:11Z) §0: the 06:18 flush is a screen-space Im2D batch (`fvf=0x144`, 34 quads) with `s0(cop=3)=SELECTARG2(DIFFUSE)` ignoring `cloud1`; stage 0 has no L1/L2 twin so `spriteFlushConsensusStage0()` (`spriteflush_consensus.cpp:261-330`, called `:420`) is the repair. The receipts name the quad count/size but not WHICH producer submits the 2338 px quads or the garbage `tf`. | One bounded receipt per distinct producer (source idx / emit site / transform / vertex count) on the `flush70CF20` and `ptlight` paths; a run names the producer of the oversized quads and of the `tf` garbage; the giant-sprite view then matches a receipt instead of a guess (rows 50/51/52/53/29). [progress 2026-12-24 07:15Z: Q22/Q23 bounded receipts landed - `[CoronaFlushSum]` + first-16/5 s gate (`coronaShield.cpp:1091-1100,1147`), `[SfConsensusSum]` + 8-sample bound (`spriteflush_consensus.cpp:88-89,419,483`); leak-audit-sprite-corona L1 HIGH fixed (`SPRITE_WIN_FLUSH` frame net force-release + `SpriteWindow_FrameClose`); producer attribution still unrun (MP13)] | M |
| 91 | Black sphere probe (`[BldBlack] pipe=sphere verdict=unknown`, clean inputs) | `src/render/bld_receipts.cpp:300-335` (`[BldPS]` 1x1 readback, `postfxDumpDebug` only), `src/render/buildingPipe.cpp` (sphere callback), `src/render/pipeline_state.cpp` | **[NEW]** 01:52-01:56 run: `[BldBlack] pipe=sphere verdict=unknown` with clean inputs (`bld_receipts.cpp:814-894` taxonomy: `unknown` = no provable factor, clean material/texel signature). `[BldPS]` exists (`bld_receipts.cpp:300-335`, 6 readbacks/session, 1/frame, 1x1 `StretchRect+GetRenderTargetData` at the mesh bounding-sphere centre) but the run did not carry a `[BldPS] px=` line to split PS-output-zero from post-draw black. | One run with `postfxDumpDebug=1` at the sphere-pipe black view: `[BldPS] px=(r,g,b,a) ... pipe=sphere` line - `px` black = shader zeroing, `px` non-black = blend/state/overwrite after the draw; verdict moves off `unknown`. [done 2026-12-24 `docs/reports/hardening-building-group.md` Q31: `bldPSProbeSphere` (`bld_receipts.cpp:678`, call `buildingPipe.cpp:2938`) emits the bounded `[BldPS] px=(r,g,b,a) ... pipe=sphere probe=i/3` line on the first 3 sphere-pipe draws per session without `postfxDumpDebug` (own budget, `BLD_PS_READBACK_MAX=6` kept for the old flag-gated probe); the `px=` read on a black view is morning probe MP3] | S |
| 92 | RW state-defer doc (RW3.6 deferred pending[]/dirty-list semantics) | `docs/reports/` (new), `src/render/pipeline_state.cpp:636-637,1400-1417` (`_rwD3D9RenderStateFlushCache`), `docs/reports/interop-contracts.md` | **[NEW]** The 01:52-01:56 run re-interpreted `[CMP2]` 123/150 volume-state through RW3.6 deferred dirty-list semantics (`RwD3D9SetRenderState` `0x7FC2D0` stages pending[state] + dirty list; `_rwD3D9RenderStateFlushCache` `0x7FC200` flushes before every draw). No doc owns this model: interop-contracts.md covers the three-layer doctrine but not the deferred flush; `pipeline_state.cpp:636-637,1400-1417` only comments it. | One report under `docs/reports/` naming: pending[]/dirty-list mechanics + exe addresses, where the flush fires, which receipts (`[CMP2]`, `[StateCoh]`, `[LegacySync]`, `[PipeState]`, `[FlushDraw3L]`) read pre- vs post-flush state, and the single-writer rule for L1/L2/L3 under deferred writes; cross-linked from `interop-contracts.md`; reviewed against the tree. [done 2026-12-24 `docs/reports/rw-deferred-state.md` (06:22Z) - RW3.6 `pending[]`/dirty-list model, `0x7FC2D0`/`0x7FC200`, receipt pre/post-flush table, single-writer rule] | S |

## M. Wave-5 rows (ids 93-99): overnight-queue open items + leak-audit residuals

Opened 2026-12-24 07:15 UTC from `docs/plans/overnight-queue.md` (Q01-Q66),
`docs/reports/overnight-run-report.md` §3-§7 and the follow-up hardening
reports. Every row cites the queue row / report it came from; no game run
happened in the window, so every runtime row is a morning probe
(`docs/reports/morning-probe-checklist.md`).

| id | area | file(s) | why (cited) | proof required | size |
|---|---|---|---|---|---|
| 93 | INI key-audit doc debt (Q11 residual) | `docs/INI Configuration.md`, `docs/Backwards Compatibility.md`, `docs/reports/ini-key-audit.md` | `overnight-run-report.md` §2.1/§7 #8: `ini-key-audit.md` found 153 documented keys / 140 parsed / 186 parsed-but-undocumented / 0 save-without-parse; all 153 `Parsed In` cells name `config.cpp`/`main.cpp` wrongly. Documentation debt only, no code edit. | One doc pass: every `Parsed In` cell names the real parse site (`main_config.cpp`/`config.cpp` current lines), the 186 parsed-but-undocumented keys are either documented or listed as internal, 0 rows "unknown"; grep of old `Parsed In` values 0 hits. | M |
| 94 | RW3.6 epoch wrap - external epoch consumers | `src/render/buildingPipe.cpp`, `src/core/main_scene.cpp` (store the 32-bit epoch; out of the leak-audit write scope) | `leak-audit-pipelinestate.md` / `overnight-run-report.md` §4: F1 reset the 32-bit epoch wrap inside `pipeline_state.cpp`, but external consumers store the same 32-bit epoch - collision after a 2^32-bump wrap still possible. | Audit every external epoch holder; either widen the comparison (64-bit counter) or document the wrap window in `rw-deferred-state.md`; green build + grep table in report. | S |
| 95 | Detach/teardown residual cleanup gaps (leak-audit residuals) | `src/core/main.cpp` (`DLL_PROCESS_DETACH`), `src/rw/normalmap.cpp` (`normalmap_shutdown`), `src/rw/defaultFuncs.cpp` (`DNInstance_default`), shader build skip list | `overnight-run-report.md` §4/§7: `main.cpp` `DLL_PROCESS_DETACH` has no `diag_shutdown()` call (OS reclaims single handle); `normalmap_shutdown` cannot unregister rpnormmap plugins (no teardown API); `DNInstance_default` VB-create-fail decl leak; 15 shaders without IDR entries are a pre-existing build-script skip (`water-const-reuse-fix.md` validation note). | Report per item: wired or documented as intentional (OS reclaim / no API); grep `diag_shutdown` in the detach path; no new leak on the fault paths. | S |
| 96 | Class-G residual levers still absent (Q24/Q25/Q30/Q31 + Q41) | `src/render/bld_variants.cpp/.h`, `src/render/bld_receipts.cpp/.h`, `src/render/buildingPipe.cpp`, `src/core/main_config.cpp` (`applyLegacyFaithfulOverrides` `main_config.cpp:945-954`) | `overnight-run-report.md` §3: `bldSplatTerrainOnly` 0 hits (`bld_variants.cpp` mtime 04:19Z); `bldLogPbrTex` and `bldTacOpaqueAlphaGuard` 0 hits (substance pre-existing: `[BldPbrTex]` `bld_receipts.cpp:1561`, call `buildingPipe.cpp:4084`; alpha-carrying `ALWAYS` guard `bldTexFormatCarriesAlpha` `buildingPipe.cpp:4317,4333`); `[BldPS] px=` still `postfxDumpDebug`-only (`bld_receipts.cpp:305,447`); Q41 zeroes `treeAlphaMipBoost` (`main_config.cpp:945`) and `shadowBiasModel` (`:954`) but the two absent keys cannot be zeroed until they exist. [progress 2026-12-24 09:36Z: Q25 DONE + Q31 DONE (`hardening-building-group.md` 07:41Z: `bldLogPbrTex` `bld_receipts.cpp` with `[BldPbrTex]`/`[BldPbrTexOvf]` call sites incl. `buildingPipe.cpp:4244`; `bldPSProbeSphere` `bld_receipts.cpp:678`); Q27 DONE same report (`bldSamplerGuardS3` `bld_material.cpp:310`, `[BldMatSamp]` bias); still open: Q24 `bldSplatTerrainOnly` 0 hits, Q30 `bldTacOpaqueAlphaGuard` 0 hits (bldLogPbrTex half now exists), Q41 keys absent] | Each key added default 0 with bounded receipt, forced 0 under `legacyFaithful`, grep hits; `[BldPS]` first 3 sphere draws emit without `postfxDumpDebug` (cap 6); MP3 probe reads them. [done 2026-12-24 09:52Z: Q24 DONE (`bldSplatTerrainOnly` key `skygfx.h:906`, `main_config.cpp:953,2401-2405,2681-2682,2749,2992-2993,3468`; terrain-only gate `bld_variants.cpp:170-178` + `[BldSplat] name= detail= tile= reason=` receipt `:44-95,215-217`), Q30 DONE (`bldTacOpaqueAlphaGuard` gates the `TAC_OPAQUE` `ALWAYS` bypass `buildingPipe.cpp:4545-4560`, default **1** everywhere so the F2 guard stays live, `legacyFaithful` forces 0, `q30-building-pbr-guard.md`), Q41 DONE (all three keys zeroed `main_config.cpp:953-955`); Q25/Q27/Q31 already done 07:41Z - row closed] | M |
| 97 | Log-flood remainder (Q14 `bldDedupLog`, Q20 partial `bldConstLog`) | `src/render/bld_receipts.cpp:6-14` (`bldDedupLog`), `src/render/buildingPipe.cpp:2938` (`bldConstLog`, call `:3664`) | `overnight-run-report.md` §3: `bldDedupLog` is still `++calls % 600` (`bld_receipts.cpp:6-14`, mtime 04:44Z); `[WallDepthSum]` landed (`buildingPipe.cpp:986-1016`) but `bldConstLog` is still `% 600` per callback (mtime 05:42Z, no change tonight). Q16/Q21 TACveh/PBRConst v2 landed 07:13-07:14Z. [progress 2026-12-24 09:36Z: **Q20 DONE** (`hardening-building-group.md` 07:41Z: `bldConstLog` moved to a 5 s `GetTickCount` window with `calls=` added, cycle counters unchanged; `[WallDepth]` new-tuple/transition lines gated to 5 s max 8/window, `[WallDepthSum]` gains `win_suppressed=`); **Q14 still open** - `bldDedupLog` still `++calls % 600` (`bld_receipts.cpp:6-14`)] | Both move to a 5 s `GetTickCount`/frame window only when a counter moved; cycle counters and dedupe sets unchanged; grep `% 600` gone in both files; MP11 measures remaining volume. [done 2026-12-24 09:52Z: Q14 DONE - `bldDedupLog` is a 5 s `GetTickCount` wrap-safe window, silent unless a counter moved, counters zeroed on emit (`bld_receipts.cpp:4-29`); `% 600` = 0 in `bld_receipts.cpp`/`buildingPipe.cpp`/`bld_variants.cpp`; Q20 already done 07:41Z - row closed; remaining log volume is MP11] | S |
| 98 | Q26 classifier dxtA not consumed + Q27 s3 sampler re-assert | `src/render/texalpha.cpp:138-143`, `src/render/buildingPipe.cpp:4333`, `src/render/bld_material.cpp:214-258` | `overnight-run-report.md` §3: `texalpha.cpp` classifier returns `dxtA` but the policy never consults it (building policy only calls format-only `bldTexFormatCarriesAlpha`); `bld_material.cpp` untouched since 20:39Z, `[BldMatSamp]` receipt pre-existing (cap 32), s3 tuple re-assertion (R5) not landed. [progress 2026-12-24 09:36Z: **Q27 DONE** (`hardening-building-group.md` 07:41Z: `bldSamplerGuardS3` `bld_material.cpp:310` read-first/write-diff re-assert of s3 LINEAR/LINEAR/LINEAR + CLAMP, called `buildingPipe.cpp:3969`; `BldSamplerState` gains `bias`, `[BldMatSamp]` records `bias=%.2f` + dedupe key includes bias); **Q26 still open** - `texalpha.cpp:138-143` computes/logs `dxtA`, policy still format-only `bldTexFormatCarriesAlpha` (`buildingPipe.cpp:4333`)] | Classifier `CUTOUT` arm for alpha-carrying formats with zero-alpha texel reachable from the policy (grep the new arm); s3 sampler tuple re-asserted before each PBR material bind with `MIPMAPLODBIAS` in `[BldMatSamp]`; MP2/MP4 A/B. [done 2026-12-24 09:52Z: Q26 DONE - `texAlphaVerdict` CUTOUT arm for an alpha-carrying format with ANY zero-alpha texel (`texalpha.cpp:274-283`; all-zero stays OPAQUE; binary 0/255 arm kept first `:271-275`), `TexAlpha_ClassName` `:478`; Q27 already done 07:41Z - row closed; MP2/MP3 read the `[TacClass]`/`[BldTAC]` lines] | M |
| 99 | Q65 final build confirmation + morning probes | repo-wide; `E:/games/gtasa_skygfx_plus/skygfx.asi`; `docs/reports/morning-probe-checklist.md` | `overnight-run-report.md` §7 #11-12: no clean `--fastest` confirmation pass after the last edit; 45 deleted / 462 dirty paths uncommitted; no commit made (queue rule 6). Morning probes MP1-MP14 + visual D slate unrun; deployed ASI stat **2,934,784 bytes, 2026-12-24 09:33:56 UTC** (second leak-audit wave build; was 2,894,336 at 07:14:53Z) - a further stat is owed if the wave lands more edits. | One serial clean `python tools/fast_build.py --fastest` exit 0 with ASI bytes/mtime + `--shaders` 0 failed + `git status --short` count + deleted-file list; then run MP1-MP14 in order and write verdicts into the owning board rows. [partial 2026-12-24 09:52Z: **Q65 DONE** - `python tools/fast_build.py --fastest` exit 0, 96 unique CSOs 0 failed; ASI **2,948,608 bytes, 2026-12-24 09:51:42 UTC**; `git status --short` 465 entries = 154 M / 45 D / 266 ??; `E:` free 3245 MB; 18 key strings verified in the ASI. **Still open: morning probes MP1-MP14 + visual D slate unrun** - `morning-probe-checklist.md`'s 06:55Z tree-state table predates Q24/Q26/Q30/Q43 (keys now present: Q24 default 0, Q30 default 1); `ededWindEnable` stays default 0 until toggled] | S |

## N. Wave-6 rows (ids 100-111): native-menu Part C residuals + verification

Opened 2026-12-25 17:02 UTC by A20 from `docs/reports/native-menu-execution-report.md` §4/§9/§11
(19 lane reports `native-menu-a{1..19}-*.md`). Plan row: **native-menu perfection plan
(Part C, `docs/plans/native-menu-perfection-plan.md` ch 71-100) — DONE (static/build)
2026-12-25: A1–A20 landed, deployed ASI 3,045,888 bytes @16:59:12 UTC; in-game verification
still open (row 100)**. No game run happened in the window.

| id | area | file(s) | why (cited) | proof required | size |
|---|---|---|---|---|---|
| 100 | Native-menu user test run + receipt grep | `E:/games/gtasa_skygfx_plus/skygfx.asi` (3,045,888 B @16:59:12Z), `skygfx.ini` (backup `skygfx.ini.pre-partc.bak`), `skygfx_dbg.log` | `native-menu-execution-report.md` §5-§6: 29 sections / 57 section pages / 361 rows (static parse; plan said 363/318, §4 #1) are wired and build-green, but nothing was launched in any lane; all receipts (`section check wave=1\|2\|3`, `page open`, `set key=`, `reset row/section`, `[Preset] applied=`, `slot4 backup/restore`, `stale reset`, `art pass`, `core init/adopt`, `info page`, `diag page`, `config list/load/save`, `reload ok`, `input repeat`, `row flags`, `sync`, `edit`, `page rebuild`, `changed page`, `search open`) and the ch 100 script are unrun. Confirm runtime `NativeBridge_RowCount()` == 361 and unique keys == 316 (or resolve vs 363/318). | `[NativeMenu]` grep set from §5 + full screenshot walk from §6 + INI persistence after restart + no receipt tag >8 lines/2 s | M |
| 101 | Native-menu screenshots + ImGui regression sign-off | orchestrator + MiMo; `docs/reports/native-menu-art-direction.md` §7 | `native-menu-execution-report.md` §11: A16 static audit PASS, runtime UNVERIFIED (root, 8 categories, sample per wave, Tools sub-pages, Shields, row options, screen 27, pause-after-close; CFont restore / arrow gating seen in-game; ImGui overlay/search/changed/presets/reset/named configs/Shields once, no missing/dup rows). | Signed screenshot index + ImGui regression pass/fail list | M |
| 102 | Step diffs vs chapter prose on shared `MenuCore_StepFor` | `src/core/menu_core.cpp` (`MenuCore_StepFor`, step tables frozen at 14 overrides) | A17/A18/A19 reports: `dofBokehRadius` 0.1 vs ch 36 prose 0.05; `heightFogStartHeight` FLOAT gets auto step 1.0 (dead 5.0 int entry never applies; ch 41 expects 600 steps); `tonemapMaxExposure` 0.05 vs ch 0.01; `tonemapCurveLows/Highs` 0.01 vs ch 0.05; `ivGamma` 0.05 vs ch 0.01; `waterSpecularPower` 1..1024 step 1 (A14 ×4 repeat mitigates); `vehPBRLayers`/`zwriteThreshold*` step 5 vs parity gap 15 `[S]` step 1. | Core key overrides added (or plan prose corrected) with `MENUCORE_STEP_OVERRIDE_COUNT` / `core init` receipt updated + golden harness rerun (0 fail) | S |
| 103 | `kKeyDefaults` gaps | `src/core/menu_core.cpp` (`kKeyDefaults`, moved verbatim from `menu_settings.cpp`) | A17/A9: `gta5Mode`, `cutsceneGlareFix`, `pointLightSpriteFix`, `interiorAmbientFix` have parser defaults in prose but no `kKeyDefaults` entry → no Row-options default reset and Changed-only always lists them (`RowIsChanged` no-default rule); `vanillaMode` intentionally default-less (ch 33). | Defaults added (values checked against `main_config.cpp` parser) + golden harness / ImGui parity check | S |
| 104 | `RowNeedsRestart` 3 keys missing | `src/core/menu_rows.cpp:268-283` (frozen), mirror in `src/core/menu_native_bridge.cpp` (`BridgeRowNeedsRestart`) | A9/A19: ch 10 design adds `shadowMode` (only when Off), `shadowContractEnable`, `legacyFaithful`; neither the shared list nor the bridge mirror marks them → no `(restart)` label, no preset restart warning, `row flags restart=0`. | Both lists updated in one lane + receipt check | S |
| 105 | `Forward+` `+` glyph wording pass | `src/core/menu_settings.cpp` labels/desc, `src/core/menu_sections.cpp` desc, `src/core/menu_native.cpp` `Forward+ stats` / `Diag Forward+` | A16 §Residual findings: `+` in FONT_GOTHIC/FONT_MENU renders glyph id 11 (hook mark), proven from `fonts.dat`/`fonts.txd`; title was fixed to `SKYGFX PLUS` (ch 87 step 2 fallback) but `Forward+` strings still draw the artifact. | Reword ("Forward PLUS" / "Fwd+") in shared strings with ImGui parity (golden strings refreshed) or accept as vanilla-font artifact | S |
| 106 | Vegetation section desc stale | `src/core/menu_sections.cpp` (`s_menuSections["Vegetation"].desc`) | A19: desc still says "instancing" although the instancing row was removed from the registry; cosmetic shared text (ImGui + native desc row). | Desc trimmed to live rows in a shared-text lane | S |
| 107 | `native-menu-page-map.md` rewrite (ch 99 item 4) | `docs/reports/native-menu-page-map.md` | Still 28 sections / under-counted GTA IV (15; runtime 22) / pre-A12 page estimates (49 pages / 45 section pages) / Shields inside Advanced; actual: 29 sections, 57 section pages, Tools & Config tree (11 rows + Back), 361 rows, group/desc slot accounting, changed/info/diag/configs/row-options pages. | Page map updated + cross-checked against A17–A19 tables | S |
| 108 | `native-menu-history-map.md` update (ch 99 item 5) | `docs/reports/native-menu-history-map.md` | No A1–A20 timeline entries; module map lacks `menu_core.*`; final native sizes (menu_native.cpp grew ~1,238 → ~4k lines across A2–A16) not recorded; `menu_sections.cpp:75-177` 28-entry citation stale (29 entries now). | Timeline/module-map append without erasing older snapshots | S |
| 109 | Parity closure addendum + polish/conventions/art-dir + plan Part C text (ch 99 items 6, ch 92/97) | `docs/reports/native-menu-feature-parity.md`, `native-menu-polish.md`, `native-menu-vanilla-conventions.md`, `native-menu-art-direction.md`, `docs/plans/native-menu-perfection-plan.md` (and assembled `part-c-ch71-100.md`) | A11 noted ch 92/97 still say 28 sections / `SkyGFX+` row 7; A16 changed the visible title to `SKYGFX PLUS`; parity doc lacks gaps 1–22 closure map (`native-menu-execution-report.md` §7); page counts in ch 53/58/59 differ from A12-adjusted reality. | Addenda appended (do not erase old evidence) + plan text reconciled | S |
| 110 | `a1_golden` harness/snapshot outside repo | `C:/Users/aaaaaaaaa/AppData/Local/Temp/opencode/a1_golden/` (`before/`, `sha256.txt`, `golden_result.txt`, build logs) | `native-menu-execution-report.md` §4 #7: A1's golden proof and byte-exact pre-A1 snapshot are only in temp; lost on cleanup | Copied into `docs/plans/native-menu-perfection-plan/baseline/` (or explicitly retired) | S |
| 111 | Commit authorisation + hash record (ch 91 step 9) | repo working tree (branch `expIV-work`, uncommitted) | Worktree carries the whole Part C change set plus pre-existing dirty paths; A20 is docs-only and did not commit. | Orchestrator-authorised commit hash recorded in the execution report / board | S |

---

## How to use

1. **At each compression**, read this file top-down. The ranked order is the
   dispatch order: do not skip a crash/kill row to start a visual row unless the
   crash row is blocked on a missing receipt or another lane owns its file.
2. **Dispatch the top 10-12 file-disjoint rows.** Rows share files freely inside
   a theme (`postfx.cpp` is the common bottleneck: rows 8, 32, 46, 47, 49, 57,
   59, 60, 63, 66, 71 and 78 are flagged `[blocked on postfx.cpp]`; row 78 is
   serialized behind the last slim step 33 `postfx_finaleffects.cpp`). At 01:05Z
   four legacy-sync lanes are live on `postfx_colourfilter_modern.cpp`
   (rows 48/49/57/66/71), `postfx_radiosity*.cpp` (rows 15/46/47/64), the corona
   TUs (rows 29/50/52/53/54) and `shadowContract.cpp` (rows 10/24/27/42/44/45/75);
   do not dispatch a row whose file one of those owns. Pick at most one row per
   file per wave; `postfx.cpp`, `vehiclePipe.cpp`, `buildingPipe.cpp`,
   `shadowContract.cpp`, `main.cpp` are serialized (`upgrade-ladder.md` §3.2).
3. **Mark a row done** by appending `[done <date> <report>]` to its `why` cell
   (e.g. `[done 2026-12-23 docs/reports/<lane>.md]`). Do not delete rows and do
   not re-number; the id is a stable handle.
4. **Every dispatch carries the proof column.** A lane that cannot produce the
   proof named in its row reports back as blocked with the receipt it did get,
   not as done.
5. **New rows** are appended at the end of their theme with a `[NEW]` tag and a
   real report citation or an explicit "no owning report yet" note.
6. **State corrections** (like the SP_ShadowVolume one) go into the "Current
   state" list at the top and into the report that owns the claim, in the same
   pass, so no two docs disagree.

---

objective | Build the standing ranked lane queue the orchestrator reads at each compression | findings: 40 rows in 8 themes (crash/kill 9, black-mass 6, materials/paint 6, shadows 6, effects/corona/water 7, IV 2, splits 2, docs 2), every row cited to a real report section, 16:36 state and unwired modules folded in | file:line evidence: `src/render/shadows.cpp:540` (`Shadows_DecalOpacity` wired only in `shadows.cpp:568`, not in `shadowContract.cpp`), `src/render/sunShadow.cpp:430,596`, `src/render/postfx.cpp` 11,445 lines, `src/render/postfx_receipts.cpp/.h` present, `src/render/buildingPipe.cpp:2307-2388` (`[BldBisect]`) | status: docs written, no code changed

Fix type: docs | Duration: 16:52-16:56 UTC | Files: docs/plans/next-lanes.md

objective | Append rows 41-60 for the Dec 23 classes A-I and a 17:24 UTC state block to the standing queue | findings: 20 rows added across 9 classes (A 3, B 2, C 2, D 2, E 3, F 2, G 2, H 2, I 2); 15 rows already covered by in-flight lanes, 3 partial, 2 NEW (57 marker grade, 59 FPS cost); state block lists 21 in-flight lane scopes, 4 other running lanes, 0 done rows | file:line evidence: `src/render/postfx.cpp:960,1246-1320,2880`, `src/render/corona_draw.cpp:20,33,180`, `src/render/shadows.cpp:540`, `src/render/buildingPipe.cpp:44-46,481,3395,4142`, `src/extras/texdb.cpp:120-152`, `src/render/shadowContract.cpp:997`, `docs/reports/perf-ranking.md:4,18,81`, `docs/reports/issue-ranking.md:59-74,158` | status: docs written, no code changed

Fix type: docs | Duration: 17:08-17:26 UTC | Files: docs/plans/next-lanes.md

objective | Update the standing lane queue after the 20:00 wave (mark landed rows, append wave-2 rows) | findings: 9 rows marked `[done 2026-12-23 ...]` (16 vehPrelightFallback clamp, 22 ZFUNC/FxState receipt, 25 depthPrepass c220-c222 `[PrepassConst]`, 28 `[CoronaFlush]` s0 receipt, 33 `[Water]` depth receipt, 36 `[IVDeadKey]`/`[dead]` keys, 37 spriteflush split proof doc, 39 postfx-slim-plan doc, 40 MASTER-TODO fold + baseline-parity-windows row 9/10); 8 new rows appended as theme J, ids 61-68 (41-60 already taken by theme I, stable handles kept): 61 radiosity AO uv/c2 upload, 62 sunShadow M1 build wiring, 63 postfx slim steps 2-33, 64 class C block-grid bisect unrun, 65 class G magenta R1/R2, 66 class H yellow markers, 67 class I low FPS, 68 shadowContract `kSvColumnName` off-by-one + stale COLORWRITE comment; state block re-dated 20:05 UTC and How-to-use kept | file:line evidence: `src/render/vehiclePipe.cpp:297,2012`; `src/render/postfx.cpp:4409,5021-5051,2274-2297,2392`; `src/render/depthPrepass.cpp:402-403`; `src/render/coronaShield.cpp:777,844,1039`; `src/render/waterPipe.cpp:323-339`; `src/core/main_config.cpp:882-894,1641-1668`; `docs/MASTER-TODO.md:36-38,263`; `docs/reports/spriteflush-split-proof.md`; `docs/reports/postfx-slim-plan.md:58-132`; `shaders/ps/radiosityPS.hlsl:1-66`; `src/render/shadowContract.cpp:829-831,860,1181-1186`; `src/render/statecontract.h:72-117`; `src/render/statecontract.cpp:101,154-159`; `build/skygfx.vcxproj` (0 `sunShadow` entries) | status: docs written, no code changed

Fix type: docs | Duration: 20:03-20:08 UTC | Files: docs/plans/next-lanes.md

objective | Update the standing lane queue after the 20:05-20:25 UTC wave (mark landed wave-2 rows, append wave log) | findings: 2 rows marked `[done 2026-12-23 ...]` (61 radiosity AO `s1` uv `c2.zw` + `[RadAOC]` receipt; 68 `kSvColumnName` sentinel + ColorWrite ALL comment); rows 62 (sunShadow still unwired: 0 `sunShadow` entries in `build/skygfx.vcxproj`, no `SunShadow_` call in `buildingPipe.cpp`), 63 (`postfx.cpp` = 11,881 lines at 20:25Z), 64-67 (`blockgrid-receipts.md`, `corona-square-analysis.md` are analysis only) left open; `### Wave log 20:05-20:25 UTC` added with 13 bullets - 12 completed items (depthPrepass non-discardable DS, chars_contract ambient-owner imbalance, dismember targets/frame/bone tags, ragdoll_death bone tags, vehiclePipe 7 null/uninit fixes, vehicle_state null guards, buildingPipe 7 classes incl `bldConstHit` `count*4` cache fix, spriteflush consensus rwdrv + stage0 canonical repair, corona_window `SPRITE_WIN_CORONAS` open, radiosity AO uv, main_config audit fixes, menu tooltips/comments) - plus the row 68 shadowContract item; state block re-dated 20:25 UTC | file:line evidence: `shaders/ps/radiosityPS.hlsl:1-66` (uv at :47, fetch at :67); `src/render/postfx.cpp:2303-2318`; `src/render/shadowContract.cpp:831-834,861-865,1182`; `src/render/depthPrepass.cpp:221-244,337-358`; `src/entities/chars_contract.cpp:466,515`; `src/extras/dismember.cpp:112,140,249-303`; `src/extras/ragdoll_death.cpp:422-424,647-651`; `src/render/buildingPipe.cpp:170,216,227`; `src/render/spriteflush_consensus.cpp:120,214-255`; `src/render/corona_window.cpp:482,516`; `src/core/main_config.cpp:242-291,326,648-653`; `src/core/menu_sections.cpp:303,362,865`; `build/skygfx.vcxproj` (0 `sunShadow` entries) | status: docs written, no code changed

Fix type: docs | Duration: 20:22-20:26 UTC | Files: docs/plans/next-lanes.md

objective | Update the standing lane queue after the 20:25-20:40 UTC wave | findings: 2 rows marked `[done 2026-12-23 ...]` (23 and 62 sunShadow M1 wiring: vcxproj `sunShadow.h:149` / `sunShadow.cpp:302`, `sunShadowEnable` key + `SunShadow_SetEnabled`, caster, composite, release); 2 new rows appended (69 sunShadow enable A/B, 70 legacyFaithful steps 1-5); 7 rows marked `[OPEN-PROBE]` (10, 24, 29, 64, 65, 69, 70); row 24 annotated probe landed (`[CMP2]` composite probe), read pending; row 63 annotated step 2 `postfx_state.cpp` landed, steps 3-33 unapplied, `postfx.cpp` = 11,753 lines at 20:40Z; `### Wave log 20:25-20:40 UTC` added with 16 bullets (state_profiles/statecontract SC_BASE_COUNT hole, bld_material `[BldIblSamp]` dedupe, depthPrepass, chars_contract/dismember/ragdoll_death, spriteFlushShield `[SfFlushAdd]` additive re-assert + consensus, corona_window/Shield/Draw receipts, radiosityPS `[RadAOC]`, vehiclePipe/vehicle_state/buildingPipe audits, diagnostics PERF-scope log reduction + `[LogVol]`, pipeline_transform receipts/guards, sunShadow wiring, postfx slim step state, `[CMP2]` probe, docs refreshed, new rows 69-70); state block re-dated 20:40 UTC; total 70 rows, 13 done, 57 open; `lemon` not added (no repo evidence) | file:line evidence: `build/skygfx.vcxproj:142,149,278,302`; `src/core/main_config.cpp:525-529,2116-2118,2411-2412,2468,3110`; `src/render/buildingPipe.cpp:3919-3934`; `src/render/postfx.cpp:7,2196,6556,7149`; `src/render/state_profiles.cpp:157-162`; `src/render/statecontract.cpp:100-101,134-135`; `src/render/bld_material.cpp:152-200`; `src/render/spriteFlushShield.cpp:375,430-465,624-629`; `src/render/coronaShield.cpp:834,901,1097`; `src/render/shadowContract.cpp:1398-1452,1541,1802`; `src/core/diagnostics.cpp:418,430-448,509`; `src/render/pipeline_transform.cpp:240-263,329-330,354-355,404-419,450-451,459-473`; `src/render/postfx_state.cpp` (20:30Z); `src/render/postfx_internal.h`; `docs/reports/legacy-faithful-plan.md` §2-§3; `docs/reports/corona-square-analysis.md` (20:16Z) | status: docs written, no code changed

Fix type: docs | Duration: 20:31-20:33 UTC | Files: docs/plans/next-lanes.md (dispatch named docs/reports/next-lanes.md; the board lives at docs/plans/next-lanes.md, same board prior waves edited)

objective | Refresh the standing lane queue to 21:05 UTC after the 20:40-21:05 wave | findings: 1 newly marked `[done 2026-12-23 ...]` row (38 shadow M2 migration to `shadows.cpp` behind `Shadows_InstallLegacyFixes`); rows 35, 63, 69, 70 annotated with progress (`ivVignetteRadius` clamp landed but `ivGradeMask=0` still all-on; postfx slim steps 1-11 landed as 11 role TUs, `postfx.cpp` 9,007 lines at 20:59Z; sunShadow skip receipts + interior gate; `legacyFaithful` gates outside postfx landed); 8 new rows appended as ids 71-78 (71 legacyFaithful F1-F19 postfx gates blocked on slim split, 72 sunShadow enable A/B run, 73 block-grid bisect run, 74 magenta/yellow probes, 75 `[CMP2]`/`[ShadowDark]` read, 76 FPS verification run, 77 interop MD, 78 postfx slim remaining steps 12-33); `### Wave log 20:40-21:05 UTC` added (18 bullets); state block re-dated 21:05 UTC; How-to-use kept; totals 78 rows, 14 done, 64 open | file:line evidence: `src/render/shadows.cpp:14-17,1125`; `src/core/main_hooks.cpp:528`; `src/render/sunShadow.cpp:91-146,154-156,542-553,714-718`; `build/skygfx.vcxproj:141,149,277-287,303`; `src/render/postfx.cpp` (9,007 lines, 20:59Z; 2417-2420, 2659-2680); `src/core/main_config.cpp:879-907,1810-1817`; `src/render/fp_upload.cpp:18,141,222`; `src/render/depthPrepass.cpp:225-243`; `src/render/statecontract.cpp:81-101`; `src/render/state_profiles.cpp:157-165`; `src/render/buildingPipe.cpp:183-228`; `src/render/coronaShield.cpp:287,415-424`; `src/render/spriteFlushShield.cpp:388-479,640`; `src/core/diagnostics.cpp:418,430-448,478-509`; `src/extras/dismember.cpp:81-89,857-859`; `src/extras/ragdoll_death.cpp:35-39,59,73,1290`; `docs/reports/sunshadow-enable-runsheet.md:12-17`; `docs/reports/legacy-faithful-plan.md:273-278`; `docs/reports/postfx-slim-plan.md:103-125`; `docs/reports/blockgrid-bisect-runsheet.md` | status: docs written, no code changed

Fix type: docs | Duration: 21:01-21:03 UTC | Files: docs/plans/next-lanes.md

---

## State @ 2026-12-23 21:30 UTC (refresh receipt)

- **Queue totals:** 78 rows, **18 done, 60 open** (was 14 done / 64 open at 21:05Z).
- **Newly marked `[done 2026-12-23 ...]` this wave (4):** 18 (paint composite shader
  audit: `VehiclePBR_Modern.hlsl:511-513,523,709,855-857`, main 1038->1036 slots,
  other 6 entries byte-identical, 113/0 shaders), 19 (glass blend: `VehGlassAlphaState`
  3-layer restore in the glass `__finally`, `vehiclePipe.cpp:2405-2406,2529-2534`,
  `vehicle_glass.cpp:707,759,784,823`), 20 (glass IBL parity: s3/c28 in the glass
  branch, `vehicle_glass.cpp:330-361,480`), 21 (ped-white per-material resync:
  `chars_texture.cpp:89,448,486`, `[PedWhite]` `:69,359,424`, `chars_render.cpp:
  732-749`, `main_ped.cpp:404,584`, `chars.h:56,61`, ASI 2,780,160 bytes).
- **Annotated, not done:** 17 (body-alpha in flight, partial code `vehiclePipe.cpp:
  1799,1811,3230-3290`), 35 (`ResolveIvGradeMask` now `postfx_ivgrade_draw.cpp:
  69,73-76`, 0 still `IVG_ALL`), 63/78 (slim steps 11-15 landed as
  `postfx_radiosity_vcs.cpp`, `postfx_radiosity.cpp`, `postfx_radiosity_body.cpp`,
  `postfx_ivgrade_draw.cpp`, `postfx_colourfilter.cpp`; `build/skygfx.vcxproj:
  277-292`; `postfx.cpp` = **7,169 lines** at 21:27Z; next step 16
  `postfx_colourfilter_modern.cpp`), 70/71 (`docs/reports/postfx-legacy-gates-design.md`
  landed 21:03Z; `postfx.cpp` still 0 `legacyFaithful` tests).
- **Rows flagged `[blocked on postfx.cpp]` (17):** 7, 8, 30, 31, 32, 35, 46, 47,
  48, 49, 57, 59, 60, 63, 66, 71, 78.
- **Live lanes at 21:30Z:** postfx slim colourfilter step (`src/render/{postfx.cpp,
  postfx_colourfilter.cpp,postfx_internal.h}`, `build/skygfx.vcxproj:292`);
  body-alpha classification (row 17, `vehiclePipe.cpp`); `[BldBisect]` harness
  removal (`buildingPipe.cpp`, harness still on disk, comment `:2544` default OFF).
- **Open-probe rows (need a game run, not a lane):** 10, 24, 29, 64, 65, 69, 70,
  72, 73, 74, 75, 76.
- **Wave log:** `### Wave log 21:05-21:30 UTC` added above (11 bullets).
- **Next 10 dispatchable rows (ranked, file-disjoint, not postfx-blocked):**
  1. row 3 - G1 NULL window/media globals guard + `[0xC920D8]`/`[0xC17054]` receipts
     (`main_guards.cpp`, `main.cpp`) - S, crash class
  2. row 4 - FAILFAST probe blind spot `probe-install TERM+FAILFAST` (`crashhandler.cpp`) - S
  3. row 1 - VEH AV READ `eip=5B94D41D` `[VehIV]`/`[VehIVpost]` pair + CAR_PS2 A/B
     (`vehiclePipe.cpp`, `vehicle_env.cpp`, `vehicle_state.cpp`) - M (after the
     body-alpha lane clears `vehiclePipe.cpp`)
  4. row 2 - shutdown AV `eip=0x7F36C2` detach receipt (`main.cpp`, `crashhandler.cpp`) -
     S (serialize behind row 3 on `main.cpp`)
  5. row 5 - `Renewed120` rename A/B (INI only, no file edits) - S
  6. row 14 - NIGHT-CRUSH ambient early-out (`pipelinecommon.cpp:264-274`) - S
  7. row 11 - make `SP_ShadowVolume` enter (`shadowContract.cpp`) - M (after the
     `[ShadowDark]` lane clears `shadowContract.cpp`)
  8. row 13 - wire `Shadows_DecalOpacity` into the composite (`shadowContract.cpp`,
     `shadows.cpp:540-568`) - M (same file as row 11, pick one)
  9. row 34 - TEXDB-MISS `[BldTex]` per-material log + neutral fallback (`texdb.cpp:120-152`,
     `buildingPipe.cpp:286-320,481`) - S (after `[BldBisect]` removal clears `buildingPipe.cpp`)
  10. row 77 - interop MD under `docs/reports/` (no code file conflict) - S

objective | Refresh the standing lane queue to 2026-12-23 21:30 UTC after the 21:05-21:30 wave | findings: 4 rows newly marked `[done 2026-12-23 ...]` (18 paint composite shader audit, 19 glass blend 3-layer restore + bounded `[Glass]` receipt, 20 glass IBL s3/c28 parity, 21 ped-white per-material resync + extended `[PedWhite]`); annotated in progress (17 body-alpha in flight, 35 `ResolveIvGradeMask` moved to `postfx_ivgrade_draw.cpp` still all-on, 63/78 slim steps 11-15 landed as 5 new TUs, `postfx.cpp` 7,169 lines at 21:27Z, next step 16 `postfx_colourfilter_modern.cpp`, 70/71 F1-F19 design doc landed 21:03Z); 17 rows flagged `[blocked on postfx.cpp]` (7, 8, 30, 31, 32, 35, 46, 47, 48, 49, 57, 59, 60, 63, 66, 71, 78); state block re-dated 21:30 UTC; `### Wave log 21:05-21:30 UTC` added (11 bullets); totals 78 rows, 18 done, 60 open; next 10 dispatchable rows ranked (3, 4, 1, 2, 5, 14, 11, 13, 34, 77) | file:line evidence: `shaders/ps/VehiclePBR_Modern.hlsl:511-513,523,709,855-857`; `src/render/vehiclePipe.cpp:1799,1811,2405-2406,2529-2534,3230-3290`; `src/render/vehicle_glass.h:93,107,114`; `src/render/vehicle_glass.cpp:330-361,480,707,759,784,823`; `src/entities/chars_texture.cpp:69,89,359,424,448,486`; `src/entities/chars_render.cpp:732-749`; `src/entities/chars.h:56,61`; `src/core/main_ped.cpp:404,584`; `src/render/postfx_ivgrade_draw.cpp:69,73-76`; `build/skygfx.vcxproj:277-292`; `docs/reports/postfx-slim-plan.md:103-125`; `docs/reports/postfx-legacy-gates-design.md`; `docs/MASTER-TODO.md` (21:05Z); `E:/dev(dave)/projects/sa_tuning_overhaul/SKYGFX_CAPABILITIES.md` (21:04Z) | status: docs written, no code changed

Fix type: docs | Duration: 21:27-21:29 UTC | Files: docs/plans/next-lanes.md

---

## State @ 2026-12-23 22:35 UTC (refresh receipt)

- **Queue totals:** 87 rows, **29 done, 58 open** (was 78 rows, 18 done, 60 open
  at 21:30Z).
- **Newly marked `[done 2026-12-23 ...]` this wave (11):**
  1 (VEH AV root cause = external `Renewed120.asi` bug, `CutsceneSkeleton=1`,
  `docs/reports/veh-av-renewed-rootcause.md`), 2 (shutdown AV root cause +
  fix: `texdb_detail.cpp:14-15,220-235`, `main.cpp:825-836`,
  `docs/reports/shutdown-av-7f36c2.md`), 5 (`Renewed120` A/B root cause,
  same report), 11 (`ShadowContract_SessionEnabled` explicit-key gate,
  `shadowContract.cpp:296-312`), 12 (`0x708300` entry hook,
  `shadowContract.cpp:1666-1700,1958`), 13 (`Shadows_DecalOpacity` wired,
  `shadowContract.cpp:1001-1026,1152`, `shadows.cpp:568`), 30 (sun shafts
  exposure config-driven, `postfx_fx_passes.cpp:296-307`,
  `postfx_newfx.cpp:197`), 34 (`[TexDbMiss]`, `buildingPipe.cpp:382-460`),
  35 (`ivGradeMask=0` clears all bits, `postfx_ivgrade_draw.cpp:54-77,194-201`),
  41 (`[BldBlack]` verdict + `[BldBlackSum]`, `bld_receipts.cpp:814-940,1111-1127`),
  77 (`docs/reports/interop-contracts.md`, 21:33Z).
- **Annotated, not done:** 7 (`DrawIVGrade` camera fence
  `postfx_ivgrade_draw.cpp:282-300`), 17 (unchanged), 22/44/45 (stale line
  citations corrected: `postfx_newfx.cpp:232-310`, `shadows.cpp:568`), 26
  (`shadow-bias-model.md` 21:55Z, implementation in flight), 27 (gate + hook
  landed, run owed), 29 (cone runsheet 21:55Z, TFACTOR receipt fields landed),
  31/48 (`[WhiteFrame]` input histogram landed, capture run row 80), 32 (SMAA
  TUs moved), 49 (colourfilter TUs moved), 63/78 (slim steps 16-29 landed,
  `postfx.cpp` = **1,778 lines** at 22:31Z, `postfx_pipechain_pass.cpp` not yet
  registered, steps 30-33 remain), 71 (`postfx*.cpp` still 0 `legacyFaithful`
  hits, placement-map lane in flight = row 83).
- **Rows flagged `[blocked on postfx.cpp]` (12):** 8, 32, 46, 47, 49, 57, 59,
  60, 63, 66, 71, 78 (7, 30, 35 dropped after their fixes landed).
- **Open-probe rows (need a game run, not a lane):** 10, 24, 27, 29, 64, 65, 69,
  70, 72, 73, 74, 75, 76, 79, 80, 81, 82.
- **Live lanes at 22:35Z:** postfx slim `postfx_pipechain_pass.cpp`
  (`src/render/postfx*.{cpp,h}`, `build/skygfx.vcxproj`), SSAO shader lane
  (`shaders/ps/SSAO*.hlsl*`), `legacyFaithful` F1-F19 placement map (doc),
  next-run probe checklist (doc), shadow bias runtime model implementation
  (`shadows.cpp`, `statecontract.*`, `state_profiles.cpp`), body-alpha
  classification (row 17, `vehiclePipe.cpp`), `ragdoll_death`, `texalpha`,
  `bld_material`, menu cleanup (`src/core/menu_*.cpp`), `[BldBisect]` harness
  removal (`buildingPipe.cpp`).
- **Wave log:** `### Wave log 21:30-22:35 UTC` added above (17 bullets).
- **Next 10 dispatchable rows (ranked, file-disjoint, not postfx-blocked):**
  1. row 79 - `Renewed120` `CutsceneSkeleton=0` verification (INI only) - S
  2. row 81 - next-run probe checklist / receipt reads (docs + log) - S
  3. row 3 - G1 NULL window/media globals guard + `[0xC920D8]`/`[0xC17054]`
     receipts (`main_guards.cpp`, `main.cpp`) - S, crash class
  4. row 4 - FAILFAST probe blind spot `probe-install TERM+FAILFAST`
     (`crashhandler.cpp`) - S
  5. row 82 - shadow bias model implementation + R1/R2 (`shadows.cpp`,
     `state_profiles.cpp`, `statecontract.*`) - M
  6. row 14 - NIGHT-CRUSH ambient early-out (`pipelinecommon.cpp:264-274`) - S
  7. row 85 - dead-source inventory (docs + `src/` audit, no serialized file) - S
  8. row 86 - menu comment/UI cleanup (`src/core/menu_*.cpp`) - S
  9. row 34 follow-on / row 74 magenta/yellow probes need a run - skip until
     next run; instead row 26 cites `docs/reports/shadow-bias-model.md` for the
     `Shadows_LegacyDecalAlpha` dead caller (`shadows.cpp:640`) - feed row 85
  10. row 27 - shadow contract on/off A/B (`shadowContract.cpp` free after the
      `[ShadowDark]` lane) - M

objective | Refresh the standing lane queue to 2026-12-23 22:35 UTC after the 21:30-22:35 wave | findings: 11 rows newly marked `[done 2026-12-23 ...]` (1 Renewed120 external root cause, 2 shutdown AV fix `texdb_detail.cpp:220-235`, 5 Renewed120 A/B root cause, 11 shadow contract enter-gate fix, 12 `0x708300` static callee hook, 13 `Shadows_DecalOpacity` wiring, 30 sun shafts config-driven exposure, 34 `[TexDbMiss]` receipt, 35 `ivGradeMask=0` clears all bits, 41 `[BldBlack]` verdict + `[BldBlackSum]`, 77 `interop-contracts.md`); annotated 7, 22, 26, 27, 29, 31, 32, 44, 45, 48, 49, 63, 71, 78; 9 new rows appended as theme K ids 79-87 (79 Renewed120 gate run, 80 whiteframe capture run, 81 next-run probe checklist, 82 bias model implementation + R1/R2, 83 F1-F19 placement map, 84 SSAO shader lane, 85 dead-source inventory, 86 menu cleanup, 87 ragdoll_death/texalpha/bld_material receipts); state block re-dated 22:35 UTC and refresh receipt appended; totals 87 rows, 29 done, 58 open; contradictions fixed: row 13 stale "no caller", rows 44/45 `shadows.cpp:540` -> `568`, row 22 `postfx.cpp` -> `postfx_newfx.cpp:232-310`, slim state 7,169 -> 1,778 lines and steps 16-29 landed | file:line evidence: `docs/reports/veh-av-renewed-rootcause.md` (22:02Z); `docs/reports/shutdown-av-7f36c2.md` (21:56Z); `docs/reports/corona-cone-bisect-runsheet.md` (21:55Z); `docs/reports/shadow-bias-model.md` (21:55Z); `docs/reports/interop-contracts.md` (21:33Z); `src/extras/texdb_detail.cpp:14-15,220-235`; `src/core/main.cpp:825-836`; `src/render/shadowContract.cpp:296-312,405-420,1001-1026,1152,1666-1700,1883-1884,1958,1972-1976`; `src/render/shadows.cpp:568`; `src/render/shadows.h:301`; `src/render/postfx_ivgrade_draw.cpp:54-77,194-201,257,282-300`; `src/render/postfx_fx_passes.cpp:276-335`; `src/render/postfx_newfx.cpp:197,232-310`; `src/render/buildingPipe.cpp:382-460,1856,2295,2487,3725,3896`; `src/render/bld_receipts.cpp:814-940,1111-1127`; `src/render/postfx_wfreceipt.cpp:156-190`; `src/render/postfx_colourfilter_modern.cpp:592`; `src/render/postfx_receipts.cpp:442-456`; `src/render/spriteFlushShield.cpp:510-560`; `src/render/coronaShield.cpp:911-930`; `build/skygfx.vcxproj:277-305`; `src/render/postfx.cpp` (1,778 lines, 22:31Z); `src/render/postfx_pipechain_pass.cpp` (22:31Z, not registered); `shaders/ps/SSAO.hlsli` (22:31Z), `SSAO.hlsl` (22:44Z), `SSAO_Temporal.hlsl` (22:45Z), `SSAO_VertexDepth.hlsl` (22:48Z); `E:/games/gtasa_skygfx_plus/skygfx.asi` (2,784,256 bytes, 22:28Z) | status: docs written, no code changed

Fix type: docs | Duration: 22:29-22:52 UTC | Files: docs/plans/next-lanes.md

---

## State @ 2026-12-24 01:05 UTC (refresh receipt)

- **Queue totals:** 87 rows, **37 done, 50 open** (was 87 rows, 29 done, 58 open
  at 22:35Z).
- **Newly marked `[done 2026-12-23/24 ...]` this wave (8):**
  9 (Reset re-instrumented + lifecycle fixes, `postfx_reset.cpp:25-77,101-213,174,184,294-303,350-367`),
  14 (ambient per-frame freeze + night early-out gone, `pipeline_ambient.cpp:222,244-354,583-587,609`;
  ped side `chars_ambient.cpp:9-12,30-65`),
  26 (shadow bias model gate + `[ShadowBias]` receipts, `shadows.cpp:759,1074,1193,1214,1244,1308-1309`,
  `shadowContract.cpp:242-349,735-744`, `main_config.cpp:2348-2359,2530-2531`),
  81 (`docs/reports/next-run-probe-checklist.md`, 22:33Z),
  83 (`docs/reports/legacy-faithful-f1-f19-placements.md`, 22:32Z),
  84 (`SSAO.hlsli:30-35,50-52,80-82,96,159,177`, SSAO CSOs 22:32Z),
  86 (`menu_settings.cpp:497-500,512-518,545-549,943-1008`, `menu_presets.cpp`, 22:34Z),
  87 (ragdoll placement `ragdoll_death.cpp:535-542,1019-1023,611-617,1155`; TACveh flood cut
  `texalpha.cpp:23-26,42-51,84`, `vehicle_state.cpp:31-50,78-96`).
- **Annotated, not done:** 10/42/43/44/45/24/27/75 (`pipeline_state.cpp` L3-shadow/StateBlock
  coherence fix 00:50Z, `[WallDepth]` dedupe `buildingPipe.cpp:984-1035,1049,1175`,
  shadowContract legacy-sync lane in flight), 17 (unchanged; TACveh flood cut landed),
  29/50/52/53/54 (corona legacy-sync lane), 15/46/47/64 (postfx_radiosity lane),
  31/48/49/57/66/80 (WfStage + GodRays/HeightFog/Tonemap guards; `whiteout-timeline.md` 00:51Z;
  colourfilter_modern lane), 63/78 (slim steps 30-32 landed; `postfx.cpp` = **520 lines**
  at 01:03:44Z; 33 TUs `build/skygfx.vcxproj:277-309`; remaining step 33
  `postfx_finaleffects.cpp`; `DrawFinalEffects` `postfx.cpp:148`), 71 (legacy gates landing
  TU-by-TU; postfx.cpp 0 `legacyFaithful` hits), 82 (implementation landed; R1/R2 run
  owed; `docs/reports/shadow-contract-ab-runsheet.md` 22:35Z), 56 (WallDepth/BldTex
  unchanged).
- **Rows flagged blocked by running lanes (01:05Z):**
  - `[blocked on postfx.cpp]`: 8, 32, 46, 47, 49, 57, 59, 60, 63, 66, 71, 78
  - `[blocked on postfx_colourfilter_modern lane]`: 48, 49, 57, 66, 71
  - `[blocked on postfx_radiosity lane]`: 15, 46, 47, 64
  - `[blocked on corona lane]`: 29, 50, 52, 53, 54
  - `[blocked on shadowContract legacy-sync lane]`: 10, 24, 27, 42, 44, 45, 75
- **Open-probe rows (need a game run, not a lane):** 10, 24, 27, 29, 64, 65, 69, 70, 72,
  73, 74, 75, 76, 79, 80, 82.
- **Live lanes at 01:05Z:** `postfx_colourfilter_modern.cpp` legacy sync (00:53Z),
  `postfx_radiosity.cpp/.h` + `postfx_radiosity_body.cpp` + `postfx_radiosity_vcs.cpp`
  (00:54Z), corona legacy sync (`coronaShield.cpp`/`corona_draw.cpp` 00:52Z,
  `main_lights.cpp` 00:50Z), `shadowContract.cpp/.h` legacy sync (`[LegacySync]`
  `shadowContract.cpp:1812-2130`, `shadowContract.h:78-92`, 00:52Z); slim last step
  33 (`postfx_finaleffects.cpp` not on disk; `postfx.cpp` 01:03:44Z,
  `postfx_internal.h` 01:04:01Z, `build/skygfx.vcxproj` 01:04:24Z); `postfx_temporal.cpp`
  (00:53Z) and `depthhook.cpp`/`depthPrepass.cpp` (00:52Z) also touched.
- **Deployed ASI:** 2,825,728 bytes at 01:01Z; re-deployed **2,827,776 bytes at
  01:05:07Z** (`E:/games/gtasa_skygfx_plus/skygfx.asi`).
- **Wave log:** `### Wave log 2026-12-24 00:30-01:05 UTC (20-lane Go wave)` added
  above (15 bullets).
- **Next 10 dispatchable rows (ranked, file-disjoint from the live lanes above):**
  1. row 3 - G1 NULL window/media globals guard + `[0xC920D8]`/`[0xC17054]` receipts
     (`main_guards.cpp`, `main.cpp`) - S, crash class
  2. row 4 - FAILFAST probe blind spot `probe-install TERM+FAILFAST` (`crashhandler.cpp:443-448`) - S
  3. row 6 - IV vehicle pairing K1 (`vehiclePipe.cpp:291-562`, `iv_mode.cpp`) - M, crash family
     (row 17 body-alpha queues next wave after this clears `vehiclePipe.cpp`)
  4. row 55 - class G magenta palms tree-alpha path (`buildingPipe.cpp`, `treeWind.cpp`,
     `texalpha.cpp`, `transparency.cpp`, `PC_PlantsMgr.cpp`) - M (row 58 queues after this
     clears `transparency.cpp`)
  5. row 51 - class E giant yellow triangles: degenerate sprite/particle geometry or prepass
     (`particles_gpu.cpp`, `spriteflush_*.cpp`, `spriteWindow.cpp`, `depthPrePass.cpp`,
     `main_scene.cpp`) - M
  6. row 85 - dead-source inventory (docs + `src/` audit, no serialized file; no doc on disk
     at 01:05Z) - S
  7. row 7 - `DrawIVGrade` camera fence confirmation run read (`postfx_ivgrade_draw.cpp:257,282-300`;
     row 81 checklist) - S, run read
  8. row 73 - block-grid bisect run (INI `grainEnable`/`radiosityEnable`/`ssaoEnable`/
     `smaaEnable` only) - S, OPEN-PROBE
  9. row 79 - `Renewed120` `CutsceneSkeleton=0` verification run (INI only) - S, OPEN-PROBE
  10. row 80 - `[WhiteFrame]` + `[WfStage]` white capture run (receipt read;
      `postfx_wfreceipt.cpp:164-303`, `postfx_colourfilter_switch.cpp:352-523`) - S, OPEN-PROBE

objective | Refresh the standing lane queue to 2026-12-24 01:05 UTC from tree evidence after the 20-lane Go wave | findings: 8 rows newly marked `[done 2026-12-23/24 ...]` (9 reset hook + instrumentation + lifecycle, 14 ambient per-frame freeze + night early-out gone, 26 shadow bias model gate + `[ShadowBias]`, 81 next-run probe checklist doc, 83 F1-F19 placement map doc, 84 SSAO hlsli guards, 86 menu cleanup, 87 ragdoll placement + TACveh flood cut); annotated 10/15/17/24/27/29/31/42/43/44/45/46/47/48/49/50/52/53/54/56/57/63/64/66/71/75/78/80/82; blocked-by-running-lane flags added for `postfx.cpp` (12 rows), `postfx_colourfilter_modern` (5), `postfx_radiosity` (4), corona (5), `shadowContract` legacy sync (7); slim re-verified to `postfx.cpp` 520 lines at 01:03:44Z, 33 TUs `build/skygfx.vcxproj:277-309`, steps 30-32 landed, step 33 `postfx_finaleffects.cpp` only remainder; ASI 2,825,728 bytes 01:01Z re-deployed 2,827,776 bytes 01:05:07Z; wave log 2026-12-24 00:30-01:05 UTC added; next 10 dispatchable rows appended (3, 4, 6, 55, 51, 85, 7, 73, 79, 80); totals 87 rows, 37 done, 50 open | file:line evidence: `src/render/postfx.cpp:148,305,477,484,520` (520 lines, 01:03:44Z); `src/render/postfx_colourfilter_switch.cpp:24,30,89,352-523` (548 lines, 01:03:49Z); `src/render/postfx_atmos.cpp:38,315,318-320`; `src/render/postfx_reset.cpp:25-77,101-213,174,184,191-213,294-303,350-367`; `src/render/postfx_wfreceipt.cpp:164-303`; `src/render/postfx_internal.h:224-231`; `build/skygfx.vcxproj:277-309`; `src/render/pipeline_state.cpp:129-142,357-373,391-432,594-628,1358-1391,1434-1435`; `src/render/pipeline_ambient.cpp:222,244-354,352,583-587,609`; `src/entities/chars_ambient.cpp:9-12,30-65`; `src/entities/chars_contract.cpp:482-561`; `src/entities/chars_render.cpp:168-189`; `src/render/shadows.cpp:759,1074,1193,1214,1244,1308-1309`; `src/render/shadows.h:401-410`; `src/render/shadowContract.cpp:242-349,735-744,1812-2130`; `src/render/shadowContract.h:78-92`; `src/core/main_config.cpp:2348-2359,2530-2531,2681,2867`; `src/skygfx.h:1014-1019`; `src/render/spriteflush_consensus.cpp:13-32,37-49,101-160,187-196,272,339`; `src/render/spriteFlushShield.cpp:627,643`; `src/render/buildingPipe.cpp:984-1035,1049,1120-1175,2098,2457,4148`; `src/render/texalpha.cpp:23-26,42-51,84`; `src/render/vehicle_state.cpp:31-50,78-96`; `src/extras/ragdoll_death.cpp:535-542,611-617,1019-1023,1155`; `src/core/menu_settings.cpp:497-500,512-518,545-549,943-1008`; `shaders/ps/SSAO.hlsli:30-35,50-52,80-82,96,159,177`; `shaders/ps/SSAO_Temporal.hlsl:64-72,136-151`; `shaders/ps/GodRays.hlsl:31-36,45-49,61-64,100-125`; `shaders/ps/HeightFog.hlsl:26-40,71,76-96,98-100`; `shaders/ps/TonemapPass.hlsl:113-123`; `shaders/ps/TonemapLUT.hlsl:76-84,393-402`; `resources/cso/GodRays.cso` (00:51Z), `HeightFog.cso` (00:51Z), `TonemapPass.cso` (00:54Z), `SSAO*.cso` (22:32Z); `docs/reports/next-run-probe-checklist.md` (22:33Z); `docs/reports/legacy-faithful-f1-f19-placements.md` (22:32Z); `docs/reports/shadow-contract-ab-runsheet.md` (22:35Z); `docs/reports/ped-interior-flicker-analysis.md` (23:52Z); `docs/reports/whiteout-timeline.md` (00:51Z); `E:/games/gtasa_skygfx_plus/skygfx.asi` (2,825,728 bytes 01:01Z; 2,827,776 bytes 01:05:07Z) | status: docs written, no code changed

Fix type: docs | Duration: 01:02-01:08 UTC | Files: docs/plans/next-lanes.md

---

## State @ 2026-12-24 02:05 UTC (refresh receipt)

- **Queue totals:** 92 rows, **41 done, 51 open** (was 87 rows, 37 done, 50 open
  at 01:05Z; 5 new rows appended as theme L, ids 88-92).
- **Newly marked `[done 2026-12-24 ...]` this wave (4):**
  63 + 78 (PostFX slim COMPLETE: `postfx_finaleffects.cpp` 01:09:57Z,
  `DrawFinalEffects` `:34-35`, registered `build/skygfx.vcxproj:310`;
  `postfx.cpp` = **353 lines** at 01:08:00Z; 34 role TUs
  `build/skygfx.vcxproj:277-310` + `postfx.cpp:275` + `postfx_temporal.cpp:276`
  (36 postfx `.cpp`); deployed ASI 2,836,992 bytes 01:11:06Z, re-deployed
  **2,837,504 bytes at 01:30Z** after `postfx_wfreceipt.cpp` 01:29:09Z),
  71 (`legacyFaithful` F1-F19 postfx gates: `postfx_lf()` predicate
  `postfx_internal.h:19-33` with one-shot `[LegacyFaithful] postfx gates active`;
  gates in 20 postfx TUs - `postfx_colourfilter_dispatch.cpp:42-76`,
  `postfx_colourfilter_modern.cpp:39`, `postfx_colourfilter_switch.cpp:102-521`
  (18), `postfx_finaleffects.cpp:47,69`, `postfx_radiosity_body.cpp:48-99`
  (F7/F8), `postfx_temporal.cpp:792-801` (F10), `postfx_atmos.cpp:318` (F12),
  `postfx_pipechain_pass.cpp:54` (F19), plus `postfx_fx_passes.cpp`,
  `postfx_fx_post.cpp`, `postfx_normal.cpp`, `postfx_pipechain.cpp`,
  `postfx_smaa_pass.cpp`, `postfx_ssao.cpp`, `postfx_ssao_overhaul.cpp`,
  `postfx_state.cpp`, `postfx_colourfilter.cpp`, `postfx_radiosity.cpp`,
  `postfx_radiosity_vcs.cpp`, `postfx_wfreceipt.cpp`; `postfx.cpp` 0 hits;
  per-gate parity receipt under `legacyFaithful=1` still unrun),
  85 (`docs/reports/dead-source-inventory.md` 01:14Z - 167 `.cpp` / 153
  ClCompile, 9 unreachable headers, `EDEDPluginAttach` highest-impact dead
  symbol, `chars_init`/`chars_shutdown` wired, `TreeWind_UploadWindExt` absent).
- **Run 2026-12-24 01:52-01:56 on build 2,837,504 (results folded into rows):**
  - Whiteout absent: `[WhiteFrame]` 0; `[WfStage] armed` (`postfx_wfreceipt.cpp:187-194`)
    with two non-white events -> rows 31/48/49/80 annotated.
  - Performance much better: 30-96 FPS typical, heavy scenes 6-18 -> rows
    59/60/67/76 annotated.
  - Black wedges/black buildings still dominant -> rows 10/42/43/44/45.
  - Block-grid black squares with colored dots still present -> rows
    15/46/47/64/73 annotated (bisect sheet now unblocked).
  - `[SpriteQuad] tag=flush70CF20` up to 265k quads/5 s, `maxSize=2338px`
    half-extent; `[CoronaFlush]` s0 `tex=cloud1` `tf` garbage -> rows
    29/50/51/52/53 annotated; producer attribution is row 90.
  - `[CMP2]` 123/150 volume-state re-interpreted via RW3.6 deferred dirty-list
    semantics (`RwD3D9SetRenderState` `0x7FC2D0` pending[] + dirty list,
    `_rwD3D9RenderStateFlushCache` `0x7FC200` before every draw;
    `pipeline_state.cpp:636-637,1400-1417`): `[CMP2]` at `0x71167F` samples the
    last flushed state before `DrawRect` - NOT proof of swallowed writes ->
    rows 10/24/44/75 annotated; follow-ups rows 88/92.
  - `[LegacySync]` fixes 1-4 states at pass entry (`shadowContract.cpp:2108-2169`,
    receipt `:2156`) -> rows 42/44/45/75; shadow latch/flush is row 88.
  - `[StateCoh] alpha-exit restore!=pin` `vtx/ref/fn` drift
    (`pipeline_state.cpp:1280-1310`, receipt `:1297-1304`) -> rows 10/42/45/75;
    flush ordering is row 89.
  - `[BldBlack] pipe=sphere verdict=unknown` with clean inputs
    (`bld_receipts.cpp:814-894`) -> rows 10/42/43; black sphere probe is row 91.
  - Shadow bias model default-off re-verified (`main_config.cpp:2348-2350,2530-2531`,
    forced 0 under `legacyFaithful` `:1013`, `shadows.cpp:1088`) -> row 82; R1/R2
    arms still unrun.
- **New rows appended (theme L, ids 88-92):** 88 shadow state latch/flush under
  RW3.6 deferred state; 89 `pipeline_state` flush ordering vs `[StateCoh]
  alpha-exit restore!=pin`; 90 sprite producer attribution (`flush70CF20`
  265k/5 s, `maxSize=2338px`; `CoronaFlush` `cloud1` `tf`); 91 black sphere probe
  (`[BldPS]` 1x1 readback); 92 RW state-defer doc.
- **Blocked-by-lane flags:** all 01:05Z flags cleared (four legacy-sync lanes +
  slim step 33 landed 01:09-01:11Z); `postfx.cpp` is no longer serialized (353
  lines).
- **Open-probe rows (need a game run, not a lane):** 10, 24, 27, 29, 64, 65, 69,
  70, 72, 73, 74, 75, 76, 79, 80, 82.
- **Deployed ASI:** **2,837,504 bytes at 01:30Z**
  (`E:/games/gtasa_skygfx_plus/skygfx.asi`); link artifacts 01:30:20Z.
- **Docs landed since the 01:05Z refresh:** `docs/reports/whiteout-2346-rootcause.md`
  (01:11Z), `giant-triangle-origin.md` (01:11Z), `dead-source-inventory.md`
  (01:14Z), `next-run-probe-checklist.md` (01:08Z),
  `ped-interior-flicker-analysis.md` (01:04Z), `black-foliage-2346-log-analysis.md`
  (01:08Z), `statecontract-bias-columns-design.md` (01:05Z).
- **Wave log:** `### Wave log 2026-12-24 01:52-01:56 UTC (run refresh on build
  2,837,504)` appended below.
- **Next 10 dispatchable rows (ranked, file-disjoint):**
  1. row 89 - `pipeline_state` flush ordering vs `[StateCoh] alpha-exit restore!=pin`
     (`pipeline_state.cpp`, `statecontract.cpp`) - S
  2. row 88 - shadow state latch/flush under RW3.6 deferred state
     (`shadowContract.cpp`, `pipeline_state.cpp`; serialize after row 89 on
     `pipeline_state.cpp`) - M
  3. row 90 - sprite producer attribution (`spriteFlushShield.cpp`,
     `main_lights.cpp`, `corona_draw.cpp`, `coronaShield.cpp`) - M
  4. row 91 - black sphere probe (`bld_receipts.cpp`, `buildingPipe.cpp`) - S
  5. row 92 - RW state-defer doc (`docs/reports/`) - S
  6. row 3 - G1 NULL window/media globals guard + receipts (`main_guards.cpp`,
     `main.cpp`) - S, crash class
  7. row 4 - FAILFAST probe blind spot (`crashhandler.cpp:443-448`) - S
  8. row 6 - IV vehicle pairing K1 (`vehiclePipe.cpp:291-562`, `iv_mode.cpp`) - M
  9. row 55 - class G magenta palms tree-alpha path (`buildingPipe.cpp`,
     `treeWind.cpp`, `texalpha.cpp`, `transparency.cpp`, `PC_PlantsMgr.cpp`) - M
  10. row 17 - body-alpha classification (`vehiclePipe.cpp:2827-2829`,
      `vehicle_state.cpp`; partial code on disk) - M

### Wave log 2026-12-24 ~05:30-05:45 UTC (IV rework Waves 1-6 + fix batch, build 2,860,544)

Completed this wave (no queue row ids changed; new receipts/state folded here
and in `MASTER-TODO.md` §3 fold-in 2026-12-24 05:45 UTC):

- **IV rework Waves 1-6 DONE** (`docs/reports/iv-mode-rework-plan.md`, executed;
  `docs/plans/iv-mode-modular.md` marked SUPERSEDED 2026-12-24): GTA IV is an
  ordinary preset row (`IV Xbox 360` / `IV PC` in `presets_table.cpp`:
  `buildingPipe=GTAIV`, `vehiclePipe=GTAIV`, `colorFilter=GTAIV`,
  `ivGradeEnable=1` + the old `IVMode_ApplyDefaults` columns, SMAA `-1`
  sentinel); `ivMode` Config/PresetConfig field and INI key renamed
  `ivGradeEnable`; `[GTAIV]` live aliases `ivBuilding/ivVehicle/ivColorFilter/
  ivTone` parsed at load, mapped onto `buildingPipe`/`vehiclePipe`/`colorFilter`/
  `ivGradeEnable`, normalised to `-1` (`[IVMigrate]` receipt); `[GTAIV]`
  `ivWater/ivShadows/ivPeds/ivWeather` are dead stored keys (`[IVDeadKey]`);
  `src/render/iv_mode.cpp` and `src/render/iv_mode_modular.h/.cpp` deleted;
  `pipeline=GTAIV` also sets `colorFilter=COLORFILTER_GTAIV`; legacy
  `[SkyGfx] ivMode` still read as a migration alias only
  (`src/core/main_config.cpp:1719-1726`), new key wins, save writes
  `ivGradeEnable` and stops writing `ivMode`. Build green, ASI deployed
  **2,860,544 bytes** (`E:/games/gtasa_skygfx_plus/skygfx.asi`, 05:44Z);
  working tree is **uncommitted** (branch expIV-work). Docs updated:
  `docs/INI Configuration.md`, `docs/Backwards Compatibility.md`.
- Tree edge speckle / foliage bind: done (`docs/reports/tree-edge-speckle-analysis.md`,
  05:18Z).
- Motion blur: fixed.
- Cyan trim (COP): demoted (`docs/reports/cop-cyan-trim-analysis.md`, 05:11Z).
- Night cloud band (night glow band): fixed (`docs/reports/night-glow-band-analysis.md`,
  05:11Z).
- IV crash (vehicle, stack overflow): fixed (`docs/reports/iv-vehicle-crash-analysis.md`,
  05:08Z).
- **Still to verify on the next user run:**
  - IV preset activation: `[Preset] applied=IV PC` (or `IV Xbox 360`),
    `[IVGrade] enable=1 mask=0x..`, `[IVBld]` present, `[VehIV]`+`[VehIVpost]`
    pairs with no crash, `[IVFallback]` 0 lines.
  - Legacy `ivMode` INI migration: old `[SkyGfx] ivMode=1` config loads with
    `[IVMigrate] key=ivMode value=1 -> ivGradeEnable`, new key wins when both
    are set, saved INI carries `ivGradeEnable` and no `ivMode`; `[GTAIV]`
    `ivBuilding/ivVehicle/ivColorFilter/ivTone` produce `[IVMigrate]` lines and
    normalise to `-1`; `[IVDeadKey]` for `ivWater/ivShadows/ivPeds/ivWeather/
    ivSaturation/ivCurves`; `[IVMode]`/`[IVModeSrc]` receipts absent.
  - Visual: night cloud band, cyan trim, tree speckle, motion blur.

### Wave log 2026-12-24 01:52-01:56 UTC (run refresh on build 2,837,504)

Completed this wave (4 rows newly marked `[done 2026-12-24 ...]`: 63, 71, 78,
85; all other items are receipts/annotations folded into existing rows or new
open rows 88-92):

- run 2026-12-24 01:52-01:56 on build 2,837,504 (deployed ASI 2,837,504 bytes
  01:30Z): whiteout ABSENT (`[WhiteFrame]` 0, `[WfStage] armed` + two non-white
  events); performance much better (30-96 FPS typical, heavy scenes 6-18);
  remaining: black wedges/black buildings dominant, block-grid black squares
  with colored dots, `flush70CF20` up to 265k quads/5 s `maxSize=2338px`
  half-extent, `[CoronaFlush]` s0 `cloud1` `tf` garbage, `[CMP2]` 123/150
  volume-state (pre-flush read under RW3.6 deferred dirty-list semantics),
  `[LegacySync]` fixes 1-4 states at pass entry, `[StateCoh] alpha-exit
  restore!=pin` vtx/ref/fn drift, `[BldBlack]` sphere `verdict=unknown` with
  clean inputs - rows 10/15/24/29/31/42/43/44/45/46/47/48/49/50/51/52/53/59/60/
  64/67/73/75/76/80/82 annotated
- PostFX slim COMPLETE (rows 63/78 done): step 33 `postfx_finaleffects.cpp`
  landed 01:09:57Z (`DrawFinalEffects` `:34-35`, SMAA `:47`, FXAA `:69`, YCbCr
  `:84`, overlay `:170`, `UFB_EndWindow` `:180`), registered
  `build/skygfx.vcxproj:310`; `postfx.cpp` = **353 lines** at 01:08:00Z
  (`Grain_PS2` `:62`, `ReleaseDefaultPoolResources` `:138`, `Initialise` `:310`,
  `Initialise_skygfx` `:317`); 34 role TUs `build/skygfx.vcxproj:277-310` +
  `postfx.cpp:275` + `postfx_temporal.cpp:276`; link artifacts 01:30:20Z after
  `postfx_wfreceipt.cpp` 01:29:09Z; deployed ASI 2,836,992 bytes 01:11:06Z then
  **2,837,504 bytes 01:30Z**
- `legacyFaithful` F1-F19 postfx gates landed (row 71 done): `postfx_lf()`
  predicate `postfx_internal.h:19-33` (one-shot `[LegacyFaithful] postfx gates
  active`); gates in 20 postfx TUs: `postfx_colourfilter_dispatch.cpp:42-76`
  (F2-F6 vanilla PC route), `postfx_colourfilter_modern.cpp:39`,
  `postfx_colourfilter_switch.cpp:102-521` (18 hits), `postfx_finaleffects.cpp:47,69`,
  `postfx_radiosity_body.cpp:48-99` (F7/F8), `postfx_temporal.cpp:792-801` (F10),
  `postfx_atmos.cpp:318` (F12), `postfx_pipechain_pass.cpp:54` (F19),
  `postfx_fx_passes.cpp` (2), `postfx_fx_post.cpp` (4), `postfx_normal.cpp`,
  `postfx_pipechain.cpp`, `postfx_smaa_pass.cpp`, `postfx_ssao.cpp`,
  `postfx_ssao_overhaul.cpp`, `postfx_state.cpp`, `postfx_colourfilter.cpp`
  (3), `postfx_radiosity.cpp`, `postfx_radiosity_vcs.cpp` (2),
  `postfx_wfreceipt.cpp`; `postfx.cpp` 0 hits; per-gate parity receipt under
  `legacyFaithful=1` still unrun
- docs: `docs/reports/dead-source-inventory.md` (01:14Z, row 85 done;
  167 `.cpp` / 153 ClCompile, 9 unreachable headers, `EDEDPluginAttach`
  highest-impact dead symbol), `whiteout-2346-rootcause.md` (01:11Z, white
  injected at/after the tonemap draw, CA/Grain stage-0 > UFB > state leak >
  bloom ranking), `giant-triangle-origin.md` (01:11Z, 06:18 flush is a
  screen-space Im2D batch `fvf=0x144` 34 quads with `s0(cop=3)=SELECTARG2(DIFFUSE)`
  ignoring `cloud1`; current tree adds `spriteFlushConsensusStage0()`
  `spriteflush_consensus.cpp:261-330`, called `:420`), `next-run-probe-checklist.md`
  (01:08Z), `ped-interior-flicker-analysis.md` (01:04Z),
  `black-foliage-2346-log-analysis.md` (01:08Z),
  `statecontract-bias-columns-design.md` (01:05Z)
- shadow bias default-off re-verified: `main_config.cpp:2348-2350,2530-2531`,
  forced 0 under `legacyFaithful` `:1013`, `shadows.cpp:1088` gate, `[ShadowBias]`
  receipts `shadows.cpp:1193,1214`; R1/R2 arms still open (row 82)
- RW3.6 deferred-state follow-ups opened as rows 88-92 (shadow latch/flush,
  pipeline_state flush ordering, sprite producer attribution, black sphere
  probe, RW state-defer doc)

objective | Refresh the standing lane queue to 2026-12-24 02:05 UTC from tree evidence + the 01:52-01:56 run on build 2,837,504 | findings: 4 rows newly marked `[done 2026-12-24 ...]` (63+78 PostFX slim COMPLETE `postfx_finaleffects.cpp` 01:09:57Z / `postfx.cpp` 353 lines / 34 TUs `:277-310`, 71 legacyFaithful F1-F19 postfx gates `postfx_lf()` `postfx_internal.h:19-33` in 20 postfx TUs, 85 `dead-source-inventory.md`); annotated 10/15/24/29/31/42/43/44/45/46/47/48/49/50/51/52/53/59/60/64/67/73/75/76/80/82 with the 01:52-01:56 run (whiteout absent `WhiteFrame` 0 + WfStage armed/two non-white; 30-96 FPS typical heavy 6-18; black buildings dominant; block-grid black squares w/ colored dots; flush70CF20 265k/5s maxSize 2338px; CoronaFlush s0 cloud1 tf garbage; CMP2 123/150 volume-state = pre-flush read under RW3.6 deferred dirty-list semantics; LegacySync fixes 1-4 at pass entry; StateCoh alpha-exit restore!=pin vtx/ref/fn; BldBlack sphere verdict=unknown clean inputs); 5 new rows appended as theme L ids 88-92 (shadow latch/flush, pipeline_state flush ordering, sprite producer attribution, black sphere probe, RW state-defer doc); 01:05Z blocked-by-lane flags cleared; wave log 01:52-01:56 UTC added; totals 92 rows, 41 done, 51 open | file:line evidence: `src/render/postfx.cpp` (353 lines, 01:08:00Z; `:62,138,310,317`); `src/render/postfx_finaleffects.cpp:34-35,47,69,84,170,180`; `build/skygfx.vcxproj:275-276,277-310`; `src/render/postfx_internal.h:19-33`; `src/render/postfx_colourfilter_dispatch.cpp:42-76`; `src/render/postfx_colourfilter_modern.cpp:39`; `src/render/postfx_colourfilter_switch.cpp:102-521`; `src/render/postfx_radiosity_body.cpp:48-99`; `src/render/postfx_temporal.cpp:792-801`; `src/render/postfx_atmos.cpp:318`; `src/render/postfx_pipechain_pass.cpp:54`; `src/render/pipeline_state.cpp:636-637,1255-1259,1280-1310,1400-1417`; `src/render/shadowContract.cpp:1724,1783,1983,2040-2072,2108-2169,2172,2455`; `src/render/spriteFlushShield.cpp:388,633,661`; `src/core/main_lights.cpp:260`; `src/render/coronaShield.cpp:567-570,1060,1127`; `src/render/corona_draw.cpp:427-687`; `src/render/spriteflush_consensus.cpp:149-150,261-330,339,342,414,420`; `src/render/bld_receipts.cpp:300-335,814-894`; `src/core/main_config.cpp:1013,2348-2350,2530-2531`; `src/render/shadows.cpp:1088,1193,1214`; `src/render/postfx_wfreceipt.cpp:187-194,199`; `docs/reports/whiteout-2346-rootcause.md` (01:11Z); `docs/reports/giant-triangle-origin.md` (01:11Z); `docs/reports/dead-source-inventory.md` (01:14Z); `docs/reports/next-run-probe-checklist.md` (01:08Z); `docs/reports/ped-interior-flicker-analysis.md` (01:04Z); `E:/games/gtasa_skygfx_plus/skygfx.asi` (2,837,504 bytes 01:30Z) | status: docs written, no code changed

Fix type: docs | Duration: 02:03-02:06 UTC | Files: docs/plans/next-lanes.md

### Wave log 2026-12-25 16:59-17:02 UTC (native-menu Part C: A1–A20 executed, build 3,045,888 B)

Completed this wave (plan row marked done in the top state block; no pre-existing
native-menu rows existed on the board; 12 new rows 100–111 appended in section N):

- A1 `core` (P0): `src/core/menu_core.h` 138 L + `menu_core.cpp` 637 L, kinds=12
  gates=24 step_overrides=14, golden harness 62,364 cases 0 fail (temp
  `...\opencode\a1_golden\`); ASI 2,971,648 @16:23:25Z
- A2 `adopt`: native uses core, `NREK_*` deleted; ASI 2,972,672 @16:24:35Z
- A3 `nav`: 8th category Tools & Config, breadcrumbs, cursor memory, 12-slot
  geometry; ASI 2,973,696 @16:26:03Z
- A9 `gates`: `[OVR]`/`[GATED]`/`(restart)` + hard-override guard + bridge
  reason accessors + `row flags`; ASI 2,975,744 @16:27:25Z
- A10 `sync`: PresetChoice sync (4 rows), MASK/noise/enum shims, 19 onEdit
  audit, `sync`/`edit` receipts; ASI 2,979,328 @16:28:57Z
- A11 `shields`: `MenuSection` Shields (idx 28, 7 rows), removed ImGui
  Advanced duplicate, `section check`, `sections=29`; ASI 2,979,840 @16:30:20Z
- A4 `presets`: Tools Presets 17-row browser + details + press-twice;
  ASI 2,988,032 @16:32:10Z
- A5 `reset`: row options page (all setting rows) + Reset defaults (29 sections);
  ASI 3,002,880 @16:35:50Z
- A6 `search`: Changed only + Search (overlay); ASI 3,005,952 @16:37:00Z
- A7 `info`: Info hub (Effective summary, INI Keys 318/32p, All Settings
  318/32p); ASI 3,014,656 @16:39:06Z
- A8 `diag`: Diagnostics hub + noise regenerate; ASI 3,026,944 @16:41:20Z
- A13 `configs`: Named configs + Reload INI + hex `0x%X` + shared name
  validator; ASI 3,035,136 @16:44:02Z
- A14 `input`: L/R repeat acceleration (×4 after 6), cancel/accept precedence,
  `input repeat`; ASI 3,037,696 @16:46:01Z
- A15 `staleness`: page token rebuild + slot-4 sanity/backup/restore + stale
  reset; ASI 3,041,280 @16:47:37Z
- A12 `groups`: desc + group header rows, `(OFF)` hints, section receipt;
  ASI 3,043,328 @16:49:50Z
- A17 `wave1`: 10 sections, `CountSectionPages` fix (General 4→3), wave=1
  receipt; ASI 3,043,840 @16:52:10Z
- A18 `wave2`: 10 sections, ClampMenuRanges before persist, IvGradeMaskSet,
  `Grain FX pass`, Water `[lock]`; ASI 3,044,864 @16:53:46Z
- A19 `wave3`: 9 sections incl. Shields, Vehicle reflection `[lock]`;
  ASI 3,044,864 @16:55:21Z (size unchanged — alignment padding, obj recompiled)
- A16 `art`: `SKYGFX PLUS` brand title, CFont snapshot/restore, arrow
  SafeReadableSpan, `art pass` receipt; ASI **3,045,888 @16:59:12Z**
- A20 `docs`: execution report + MASTER-TODO fold + this board update; A20
  re-stat/sha/grep of the deployed ASI at 17:01Z. Registry re-parse:
  361 rows / 316 unique keys / 40 dup keys (plan 363/318, row 100).
- **Open after this wave**: rows 100–111 (runtime test/screenshots, step diffs,
  `kKeyDefaults`, `RowNeedsRestart`, `Forward+` glyph, Vegetation desc, page
  map/history map/parity+polish+part-c docs, `a1_golden` in temp, commit).
  Nothing was launched; no commit made.

objective | Refresh the native-menu rows on the standing board after A1–A20 landed: mark the native-menu perfection plan row done (static/build), append state block 2026-12-25 17:02 UTC + section N rows 100–111, wave log | findings: 29 sections / 57 section pages / 361 rows (parse) — GTA IV 22; ASI 3,045,888 B @16:59:12Z sha256 `331448be…66c113`; 12 new rows = 1 manual probe (user test), 1 sign-off (screenshots/ImGui), 8 residuals (steps, kKeyDefaults, RowNeedsRestart, Forward+ glyph, Vegetation desc, page map, history map, parity/polish/part-c docs), 2 hygiene (a1_golden, commit); totals 111 numbered rows / 46 done / 65 open + unnumbered native-menu plan row (done) | file:line evidence: `docs/reports/native-menu-execution-report.md` §1–§11; `docs/reports/native-menu-a{1..19}-*.md`; `src/core/menu_settings.cpp:51-1358` (re-parse 361 rows, 316 unique keys, 29 tabs); `src/core/menu_native.cpp:2359-2402` (Tools 11 rows + Back); `E:/games/gtasa_skygfx_plus/skygfx.asi` (3,045,888 B, 16:59:12 UTC); `docs/plans/native-menu-perfection-plan/baseline/baseline-2026-12-25.txt:403-405`; `docs/MASTER-TODO.md` §1 row + §3 fold-in 2026-12-25 + §6 + §8 D48 | status: docs written, no code changed

Fix type: docs | Duration: 2026-12-25 16:59:45–17:02 UTC | Files: docs/reports/native-menu-execution-report.md, docs/MASTER-TODO.md, docs/plans/next-lanes.md

### Wave log 2026-12-25 17:37–19:20 UTC (native-menu V-wave V1–V12 + race/world P0/P1/P2 landings, build 3,193,344 B)

Completed this wave (state block 2026-12-25 ~19:25 UTC; no numbered board rows
added or closed — V-wave tracked in `docs/reports/native-menu-v12-closeout.md` §2):

- V1 P0 style tokens/helpers/clocks — ASI 3,047,424 @17:38:42Z
- V2 P1 rows/bar/rail/truncation — 3,056,128 @17:43:12Z; V3 check PASS
  (D1 low)
- V4 P2 shell chrome + D1 fix — 3,061,248 @17:47:19Z
- V5 P2 markers/armed/copy — 3,069,952 @18:04Z; V6 check PASS (D2)
- U-wave skin selector landed concurrently (same binary as V7)
- V7 P3 motion clocks/easing — 3,132,416 @19:12:10Z
- V8 P3 backdrop bands/wash/keyline — 3,188,736 @19:14:01Z
- V9 check PASS (D1–D5); V9-fix D1/D2/D5 fixed, D3 accepted, D4 skipped —
  3,193,344 @19:17:33Z
- V10 P4 icons/font **deferred by decision**; V11 acceptance docs; V12 closeout
  docs (this fold)
- Race/world: R01, R02, R02b, R03, R04 (build 3,188,736 @19:14:04Z), R06
  (3,193,344 @19:17:03Z, harness fail=0, link anchor), R18 (5 series), R28
  (24 route packs), W01–W08, W10 (zones), W09/W11 checks PASS with conditions
- **Open after this wave**: R07 markers, R08 route line, R09 HUD, R10
  integration, R11 check, W12 polish tracker, ISO/MCLA listing wait, user
  runtime test (V11 §2–§3 + W11 §4), detach release wiring, pack deploy
  decision. Nothing was launched; no commit made.

objective | Record native-menu V-wave V1–V12 closeout + race/world P0/P1/P2 landings on the standing board: append state block 2026-12-25 ~19:25 UTC, wave log; link closeout report | findings: ASI 3,193,344 B @19:17:33.784Z sha256 `2d6a5b29…e41e0d`, `gta_sa` not running, style + race/world receipt templates in binary; V1–V12 ledger + V3/V6/V9/V11 checks + frozen contracts + rollback + residuals in `native-menu-v12-closeout.md`; W09/W11 PASS static with 3 conditions; remaining lanes R07–R11, W12, ISO/MCLA listing wait, user runtime test | file:line evidence: `docs/reports/native-menu-v12-closeout.md` §1–§7; `docs/reports/native-menu-v11-acceptance.md:7-23,107-135`; `docs/reports/native-menu-v3-check.md:24-40`; `docs/reports/native-menu-v6-check.md:30-31,39-40`; `docs/reports/native-menu-v9-check.md:39-45`; `docs/reports/native-menu-v9-fix.md:29-54`; `docs/reports/world-W09-wave-check.md:9-15`; `docs/reports/world-W11-wave-check.md:8-15,22,42`; `docs/reports/race-R04-core-hooks.md:20`; `docs/reports/race-R06-checkpoints.md:22-23,66,82-83`; `E:/games/gtasa_skygfx_plus/skygfx.asi` (3,193,344 B, 19:17:33 UTC); `docs/plans/gta6-look-menu-rearrangement-plan.md:399,479` | status: docs written, no code changed

Fix type: docs | Duration: 2026-12-25 19:19–19:21 UTC | Files: docs/reports/native-menu-v12-closeout.md, docs/MASTER-TODO.md, docs/plans/next-lanes.md
