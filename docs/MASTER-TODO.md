# MASTER-TODO — skygfx_plus_expIV

> **⚠️ Append-log, not a current-state index (note added 2026-12-31, docs-correlation lane B).**
> Sections below were folded in at different times and are kept for history; later blocks
> supersede earlier ones. Known internal contradictions — read the *newest* fold or the
> per-subsystem report, not this file:
> - **R19 report**: this file says both "R19 wired" (§landing tables) and "no R19 report on disk"
>   (stale-items paragraph). The report now exists: `docs/reports/race-R19-rewards.md` (written
>   2026-12-31 to close the dead citation in `src/race/race_rewards.cpp:2`).
> - **Race/world "landed and wired"** (checkbox item) vs "Remaining lanes: R07 markers, R08 route
>   line, R09 HUD, R10 integration" (later bullet) — R07–R10 shipped afterwards; see
>   `docs/reports/race-R07..R10` and `docs/reports/spec-docs-correlation.md` §Core half.
> - **Native menu section count**: "29→30" is stale — `MENUNAV_SECTION_COUNT = 31`
>   (`src/core/menu_core.h:179`, section 30 = UI Settings).
> - **Preset count**: 17 (`NUM_PRESETS`), not 16.
> - Current state of record: `docs/reports/source-coverage-map.md`,
>   `docs/reports/spec-match-audit.md`, `docs/reports/spec-docs-correlation.md`.

Consolidated 2026-12-20 from every plan/design doc in the repo. This is the
single index of what's left to do; the detailed programs live in the linked
files. Update the program doc first, then this index.

**Refreshed 2026-12-26 00:10 UTC** (late wave 2026-12-25 23:00 – 2026-12-26 00:10
UTC; see §3 fold-in 2026-12-26 00:10 UTC): the 23:00-23:40 items already folded
in the 23:40 block stayed landed (ragdoll/Bullet removal with 0 hits in `src/`,
Maximum (Default) preset row 14, IV vehicle modern PBR, HeightFog analytic,
night-floor skip, cutscene light dirty flag, shadow decal min-state, menu
parity, radar indoor map, water high-altitude). **New in this slice**: preset
row 14 `doglare` 1 → **0** after the foliage-chroma-sparkle fix (additive
`CVehicle::DoSunGlare` sprite with `zen=0` was the pink/yellow blob source);
**foliage chroma/speckle** fixed by restoring `TAC_FADED` for soft-alpha
textures (`texAlphaVerdict`) and a per-material `TreeAlphaBind` gate
(`[TreeAlphaBind] … psBind=1`); **CAR_GTAIV** dispatch confirmed on the modern
EnvPBR path; **water art pass** (`[Water] depthValid=1 src=prepass`,
`[WaterDraw] vp/dsrc`) with the prepass-alias partial-coverage caveat;
**shadow art pass** (`[DecalFix]`/`[DecalState]` three-layer decal desync); **R17/R19/R20
wired into build + `Race_InstallHooks`/`RaceCore_FinishRace`** (`[Race] progress
record`, `[Race] gate blocked`); **MCLA R27 remap tool** (`tools/race/remap_routes.py`,
103 races → `race_pack_sa`, blockers: `class_mask_empty=103`, no district placement,
64 caps); **leak-audit-state-core** (`state_txn`/`pipeline_state`), **sprite flush
residual**, **log-flood residual pass**, **main.cpp hardening H1-H6** (`diag_shutdown`
on detach, RW-teardown skip on `lpReserved`, safe log path/reads, detach latch),
and **cutscene light residuals** (SEH + `ambOverridden` before Enter).
Deployed ASI **`E:/games/gtasa_skygfx_plus/skygfx.asi` = 2,756,608 bytes, mtime
2026-12-26 00:02:30 UTC** (stat by this lane; final reconcile pending the
native-menu U6/U8 lane). **Runtime UNVERIFIED** (no boot this slice). Still open:
native menu U6/U8 in flight, MCLA R27 blockers, docs sync, cutscene/whiteout
verification pending a user run.

**Previous refresh 2026-12-25 23:40 UTC** (late wave: cleanup + IV/vehicle/atmosphere
fixes + menu parity + radar; see §3 fold-in 2026-12-25 23:40 UTC): **ped
ragdoll + Bullet removed** (`src/entities/ragdoll.*`, `src/extras/ragdoll_death.*`,
`src/extras/dismember.*` deleted; Bullet include dirs/TUs dropped from
`build/skygfx.vcxproj`; `ragdollEnable` config/menu/preset rows gone; 0
`ragdoll`/`bullet` hits in `src/` and the vcxproj), **Maximum (Default) preset
row 14** (`presets_table.cpp:98`; bp=PBR vp=Modern cf=Modern grade=1,
vcsTrails=0, detailMaps=1/stochastic=1, doglare=0/neoWaterDrops=0; default when
`gamePreset` absent `main_config.cpp:1508-1525`; IV PC row 12 kept), **IV
vehicle routed to modern PBR** (`vehiclePipe.cpp:4830`), vehicle reflection
polish (`[VehRefl]` capture-artifact fix, `Glass_Vehicle`/clearcoat/window/sun
glint, `[VehGlassRefl]`, `[VehAmbient]`), **HeightFog analytic rewrite**
depth-independent `maxFog` 15 % (`HeightFog.hlsl:108`, `postfx_atmos.cpp:67,107`),
`[Tonemap] night floor SKIP` + interior fog skip, **cutscene whiteout/light
dirty-flag fix** (`chars_ambient.cpp:22,403` `RpLightSetColor` wrapper, `rw=1`),
`[DecalFix]` (`shadowContract.cpp:2813`), **menu parity audit** (30 sections /
7 tabs / 7 tools dynamic counts, skin gate; `docs/reports/menu-parity-audit.md`),
**radar indoor map hook** (`radar_hooks.cpp:166,356`), water high-altitude
fallback + `[WaterDraw]`, fog depth prepass gate
(`depthPrepass.cpp:458-460`), **R23 Race & World** section (`menu_sections.cpp:187`,
index 29 = 30 sections), race R13/R14/R15/R26/R28 + X0 + W13 landings.
Deployed ASI **2,739,712 bytes, mtime 2026-12-25 23:37:32 UTC**. **Runtime
UNVERIFIED** (no boot this wave). Pending: foliage chroma speckle, MiMo water
art pass, MiMo shadow art pass, 8 paid lanes + 2 angels in flight, R17/R19/R20
wiring, expansion X1+, ped gray / vehicle-reflection visual verify.

**Previous refresh 2026-12-25 ~19:25 UTC** (native-menu V-wave complete through V12
static/build + P0/P1/P2 race/world landings; see §3 fold-in 2026-12-25 ~19:25
UTC and `docs/reports/native-menu-v12-closeout.md`): V1–V9-fix style/restyle
laid the GTA VI-look Style Spec v1 skin (tokens/rows/chrome/markers/motion/
backdrop + V9 collision/slide fix), V10 deferred by decision, V11 acceptance and
V12 closeout docs done. Race/world R01–R04, R06, R18, R28, W01–W08, W10 landed
with W09/W11 static checks (PASS with conditions) and R02b wiring. Deployed ASI
**3,193,344 bytes, mtime 2026-12-25 19:17:33 UTC**, sha256 `2d6a5b29…e41e0d`.
**Runtime UNVERIFIED** (no post-build boot; user test checklist V11 §2–§3).
Remaining lanes: R07 markers, R08 route line, R09 HUD, R10 integration, R11
check, W12 polish tracker, ISO/MCLA listing wait, user runtime test.

**Previous refresh 2026-12-25 ~17:02 UTC** (native-menu perfection plan Part C
executed; see §3 fold-in 2026-12-25 ~17:02 UTC and
`docs/reports/native-menu-execution-report.md`): agents A1–A20 landed —
shared `menu_core.h/.cpp` (12 kinds/24 gates/14 step overrides), native
adopts core, Tools & Config page (Presets, Named configs, Reset defaults,
Changed only, Info, Diagnostics, Search (overlay), Save INI, Reload INI,
Open overlay), row options/reset, group/desc rows, input acceleration,
page staleness + slot-4 guards, art pass (`SKYGFX PLUS` title, CFont
restore), all 29 sections wired (28 original + Shields), 57 section pages,
361 registry rows by A20 parse (plan said 363). Deployed ASI **3,045,888
bytes, mtime 2026-12-25 16:59:12 UTC**. **Runtime in-game verification is
UNVERIFIED** (user test script + receipt grep list in the execution report
§5–§6; screenshots pending orchestrator/MiMo). Residuals and rollback are
listed in the §3 fold-in block; §1 row "Native settings menu perfection
plan (Part C)" carries the state.

**Previous refresh 2026-12-24 09:52 UTC** (final-session reconciliation; see §3
fold-in 2026-12-24 09:52 UTC): the last overnight queue rows landed after the
09:36Z snapshots - **Q14 DONE** (`bldDedupLog` 5 s `GetTickCount` window,
`src/render/bld_receipts.cpp:4-29`), **Q26 DONE** (`texAlphaVerdict` CUTOUT arm
for alpha-carrying formats with any zero texel, `src/render/texalpha.cpp:274-283`),
**Q24 DONE** (`bldSplatTerrainOnly` gate + `[BldSplat] name= detail= tile=
reason=` receipt, `bld_variants.cpp:170-178,44-95,215-217`), **Q41 DONE**
(`applyLegacyFaithfulOverrides` zeroes the three new keys,
`main_config.cpp:953-955`), **Q30 DONE** (`bldTacOpaqueAlphaGuard` gates the
`TAC_OPAQUE` `ALWAYS` bypass, polarity 1 = gate active and default 1 everywhere
so the live F2 guard stays, `buildingPipe.cpp:4545-4560`, `main_config.cpp:454-455,954,2406-2412,2683-2684,2750,2994-2995,3469`), **Q43 DONE**
(`myPluginAttach` chains `EDEDPluginAttach()` + `[EDED] attached=1`,
`main_hooks.cpp:133-145`; WIND consumers gated on `ededWindEnable` default 0,
`motion_fx.cpp:213-222`, `buildingPipe.cpp:1951-1956,2351,3796`), **Q65 DONE**
(`--fastest` exit 0, 96 unique CSOs 0 failed). Deployed ASI **2,948,608 bytes,
mtime 2026-12-24 09:51:42 UTC** (was 2,934,784 at 09:33:56Z); `E:` free
3245 MB; `git status --short` 465 entries = 154 M / 45 D / 266 ?? (branch
`expIV-work`, HEAD `24d911a`, uncommitted). Hardening suite final count:
22 `leak-audit-*.md` + 3 `hardening-*.md` + `water-const-reuse-fix.md` = 26
reports. Board `docs/plans/next-lanes.md`: **99 rows, 46 done, 53 open**
(rows 96/97/98 done; row 99 partial - Q65 done, probes unrun). **No code row
is open; remaining = morning probes MP1-MP14 + non-code rows 93-95** (INI docs
debt, epoch-wrap external pins, teardown residuals). Full evidence:
`docs/reports/overnight-run-report.md` §8.

**Refreshed 2026-12-24 09:36 UTC** (second leak-audit wave fold; see §3
fold-in 2026-12-24 09:36 UTC): 11 more audit/hardening reports landed
07:37-09:34Z (`leak-audit-{forwardplus,pipeline-shaders-lights,core-hooks,
postfx-colour-iv,postfx-smaa-luma-ibl,extras-entities,postfx-pipe-atmos-temporal,
postfx-rad-ssao,postfx-receipts,vehicle-render,neo}.md` +
`hardening-building-group.md`), closing queue rows **Q20, Q25, Q27, Q31**
(`bldConstLog` 5 s window; `bldLogPbrTex` helper + call sites;
`bldSamplerGuardS3` + `[BldMatSamp]` bias; `bldPSProbeSphere` without
`postfxDumpDebug`). Still open: Q14, Q24, Q26, Q30, Q41, Q43, Q65 + morning
probes. Deployed ASI re-stat: `E:/games/gtasa_skygfx_plus/skygfx.asi` =
**2,934,784 bytes, mtime 2026-12-24 09:33:56 UTC** (was 2,894,336 at
07:14:53Z); the wave was still writing at 09:34Z - re-stat and re-fold if more
edits land. Board `docs/plans/next-lanes.md`: **99 rows, 43 done, 56 open**
(row 91 done via Q31).

**Refreshed 2026-12-24 07:15 UTC** (overnight queue wave; see §3 fold-in
2026-12-24 07:15 UTC): autonomous overnight queue
`docs/plans/overnight-queue.md` (Q01-Q66) ran 06:10-07:14Z - **Q01-Q23 and
Q28-Q66 minus the open rows landed**, including the IV rework audit fixes
(Q01-Q10), PedAmbient/TreeAlpha log budgets (Q12/Q13/Q28), statecontract bias
columns **Q50-Q53**, build-tool CSO collision fix (Q59,
`docs/reports/q59-cso-collision.md`), reports
`docs/reports/overnight-run-report.md` (Q61) and
`docs/reports/morning-probe-checklist.md` (Q62), all **10 leak audits**
(`leak-audit-*.md`, 06:45-06:54Z) and the follow-up hardening lanes
(`leak-audit-chars.md`, `water-const-reuse-fix.md`,
`hardening-particles-gpu.md`, `hardening-postfx-fx-passes.md`). Post-07:00Z
fixes: magenta-wall L3 blend pin (`src/render/buildingPipe.cpp:948-963`,
07:00Z) and TACveh/PBRConst flood cut v2
(`src/render/vehicle_state.cpp:31-136,792-808`, `src/render/texalpha.cpp:23-94`,
07:13-07:14Z); ground-shadow analysis
`docs/reports/run-0608-shadow-analysis.md` (06:18Z). Deployed ASI:
`E:/games/gtasa_skygfx_plus/skygfx.asi` = **2,894,336 bytes, mtime
2026-12-24 07:14:53 UTC** (stat), working tree uncommitted. Board
`docs/plans/next-lanes.md` at 07:15Z: **99 rows, 42 done, 57 open** (row 92 done
via Q42, rows 93-99 appended as theme M). **No game run happened in the
window**: every visual/probe/runtime receipt is in the morning probe checklist
(MP1-MP14 + visual D slate). Open queue rows: Q14, Q20 partial, Q24, Q25, Q26,
Q27, Q30, Q31, Q41, Q43, Q65. Residual leak-audit risks still open: epoch-wrap
external consumers, detach/normalmap cleanup gaps, INI key-audit doc debt,
class-G absent keys, log-flood remainder, Q26/Q27, Q65 final build
(`next-lanes.md` rows 93-99). `WaterConstReuse`, `particles_gpu` O1,
`postfx_fx_passes` and `chars_*` hardening are FIXED. Full evidence:
`docs/reports/overnight-run-report.md` §2-§7 and `next-lanes.md` wave log
`2026-12-24 06:10-07:15 UTC`.

**Previous refresh 2026-12-24 05:45 UTC** (fold-in only; see §3 fold-in 2026-12-24
05:45 UTC): IV rework Waves 1-6 landed (GTA IV is an ordinary preset row,
`iv_mode.cpp`/`iv_mode_modular.h/.cpp` deleted, `ivMode` -> `ivGradeEnable`,
`[GTAIV]` keys are load-time aliases / dead stored keys), build green ASI
**2,860,544 bytes** (05:44Z), source tree uncommitted; tree edge
speckle/foliage bind done, motion blur fixed, cyan trim demoted, night cloud
band fixed, IV crash (stack overflow) fixed. Next user run must verify: IV
preset activation (`[Preset]` applied, `[IVGrade] enable=1`, `[IVBld]`,
`[VehIV]`+`[VehIVpost]` pair no crash, `[IVFallback]` 0), legacy `ivMode` INI
migration, and night band / cyan trim / speckle / motion blur visually. Full
detail: `docs/reports/iv-mode-rework-plan.md` (Waves 1-6, executed) and
`docs/plans/next-lanes.md` wave log 05:30-05:45 UTC.

**Previous refresh 2026-12-24 02:05 UTC** from tree evidence. Standing board
`docs/plans/next-lanes.md` read at 02:05 UTC (92 rows, 41 done, 51 open; was
87 rows, 37 done, 50 open at 01:05Z); tree re-grepped 01:58-02:04 UTC. Latest
run: **2026-12-24 01:52-01:56 on build 2,837,504** (deployed ASI 2,837,504
bytes at 01:30Z; link artifacts 01:30:20Z; `postfx_wfreceipt.cpp` 01:29:09Z;
`build/skygfx.vcxproj` 01:08:17Z, `postfx_finaleffects.cpp` 01:09:57Z). Board
rows 63/71/78/85 newly done; rows 88-92 appended (theme L, RW3.6 deferred-state
follow-ups).

Working repo: `C:\Dev\shaisse_hub\skygfx_plus` (branch expIV-work, HEAD 24d911a,
large uncommitted working tree).
Reference lineage for backports: `E:/dev(dave)/skygfx_plus_expIV` (branch
very-experimental + local commits, no shared git history with us).

---

## 1. Active fix programs (execution docs)

| Program | Doc | State | What's left |
|---|---|---|---|
| 30-lane regression/fix | `docs/plans/30-lane-fix-program.md` | Wave A recon essentially complete (A1-A11 except A4 probe), fixes landing | Wave B fix lanes for the findings below; Wave C hardening |
| Native settings menu perfection plan (Part C) | `docs/plans/native-menu-perfection-plan.md` (parts `docs/plans/native-menu-perfection-plan/part-{a,b,c}-*.md`); **report `docs/reports/native-menu-execution-report.md`** | **DONE (static/build) 2026-12-25 ~17:02 UTC** — A1–A20 landed: shared `menu_core.h/.cpp`; native adopts core; Tools & Config (11 rows + Back: Presets, Named configs, Reset defaults, Changed only, Info, Diagnostics, Search (overlay), Save INI, Reload INI, Open overlay); row options/reset/presets/changed/info/diag/configs/hex/input acceleration/page staleness+slot-4 guards/group+desc rows/art pass (`SKYGFX PLUS`); all 29 sections wired (28 original + Shields), 57 section pages, 361 registry rows by A20 parse (plan said 363); deployed ASI **3,045,888 bytes @ 2026-12-25 16:59:12 UTC** | **UNVERIFIED in-game**: user test script + receipt grep list (`native-menu-execution-report.md` §5–§6), screenshots orchestrator/MiMo sign-off, residuals §9 (step diffs vs prose, `kKeyDefaults` gaps, `RowNeedsRestart` 3 keys, `Forward+` `+` glyph, Vegetation desc, page-map/history-map/parity/polish rewrites, commit) |
| GTA VI-look menu restyle (Style Spec v1, V-wave) | `docs/plans/gta6-look-menu-rearrangement-plan.md`; **closeout `docs/reports/native-menu-v12-closeout.md`**; acceptance `docs/reports/native-menu-v11-acceptance.md` | **DONE (static/build) 2026-12-25 ~19:25 UTC** — V1–V9-fix landed (tokens, rows/bar/rail, shell chrome, markers/armed, motion clocks, backdrop; V9 D1/D2/D5 fixed, D3 accepted, D4 skipped), V10 deferred by decision, V11 acceptance + V12 closeout docs; deployed ASI **3,193,344 bytes @ 2026-12-25 19:17:33 UTC** (sha256 `2d6a5b29…`) | **UNVERIFIED in-game**: V11 §2 receipt checklist + §3 14-item screenshots; residuals: V10 deferred, footer left note omitted, tooltip/footer polish, row counts 361/316 vs 363/318, V9 D3/D4 notes, doc drift (`SKYGFX PLUS` in execution report), commit pending |
| MCLA-SA Definitive Edition (race/world lanes) | `docs/plans/mcla-sa-definitive-edition-plan.md`; reports `docs/reports/race-*.md`, `docs/reports/world-*.md` | P0/P1/P2 landed 2026-12-25 ~19:17 UTC: R01, R02, R02b, R03, R04, R06, R18, R28, W01–W08, W10 + W09/W11 static checks PASS with conditions; build-wired into deployed ASI 3,193,344 B @19:17:33Z | R07 markers, R08 route line, R09 HUD, R10 integration (byte-verified frame-tick hook + `RaceCheckpoints_Update` wiring + remove link anchor), R11 check, W12 HUD/UI polish tracker, ISO/MCLA listing wait (user-supplied BYO copy), default-off/enabled boot check + user runtime test (`world-W11-wave-check.md` §4), detach release wiring, pack deploy decision `[OPEN]` |
| ImGui full recovery | `docs/plans/imgui-full-recovery.md` | Wave 0 interface merge DONE (debugmenu_ui.cpp 5161 lines, 58 fields wired, green build) | Wave 1 state-integrity pack, Wave 2 PostFX pack, remaining waves |
| Feature backport | `docs/plans/feature-backport-program.md` | W2 PostFX passes DONE, W3 Water DONE, W4 Peds DONE | W1 State integrity, W5 Clouds/timecyc, W6 Diagnostics, W7 Misc render, W8 Ambient |
| Backlog-100 | `docs/plans/backlog-100.md` | Most items DONE or QUEUED | 19 `[S][NEXT]` mechanical items (see §5) |
| Vehicle parity (ours vs very-experimental) | `docs/plans/vehicle-parity-deltas.md` | 12 ranked deltas; #3 glass parity DONE (L39), #5 env sky capture DONE (L40) | Deltas #1, #2, #4, #6-#12; in-game discriminators listed in the doc |
| Visual corruption | `docs/plans/visual-corruption-20-lane.md` | historical | reconcile against current tree |
| Reflections/glass | `docs/plans/reflections-glass-30-lane.md` | historical | reconcile against current tree |
| Effects menu overhaul | `docs/plans/effects-menu-overhaul.md` | merged into ImGui program | superseded by imgui-full-recovery |
| PostFX slim | `docs/reports/postfx-slim-plan.md` | **COMPLETE**: `src/render/postfx.cpp` = **353 lines** (01:08:00Z) holding only the residue (`Grain_PS2` `:62`, `ReleaseDefaultPoolResources` `:138`, `Initialise` `:310`, `Initialise_skygfx` `:317`); 34 role TUs registered `build/skygfx.vcxproj:277-310` through `postfx_finaleffects.cpp` (`:310`, 01:09:57Z; `DrawFinalEffects` at `postfx_finaleffects.cpp:34-35`), plus `postfx.cpp` `:275` and `postfx_temporal.cpp` `:276` (36 postfx `.cpp` in the vcxproj); moved 01:09:57Z, built + deployed ASI 2,836,992 bytes at 01:11:06Z | board rows 63/78 marked done 2026-12-24 02:05Z; runtime verification of the finaleffects move (pure move, no behaviour change) still a read on a run; deployed ASI **2,948,608 bytes at 2026-12-24 09:51:42 UTC** (Q65 final build; was 2,934,784 at 09:33:56Z, 2,894,336 at 07:14:53Z, 2,837,504 at 01:30Z) |
| `legacyFaithful` master mode | `docs/reports/legacy-faithful-plan.md`; postfx gates `docs/reports/postfx-legacy-gates-design.md`; placements `docs/reports/legacy-faithful-f1-f19-placements.md` | gates landed outside `postfx.cpp` (ped, building, vehicle, windows/shadows, water, temporal F10) and **all F1-F19 postfx gates landed** (board row 71 done 02:05Z): `postfx_lf()` predicate `postfx_internal.h:19-33` with one-shot `[LegacyFaithful] postfx gates active`; gates in **20 postfx TUs** (`postfx.cpp` 0 hits) - dispatch F2-F6 `postfx_colourfilter_dispatch.cpp:42-76`; modern `postfx_colourfilter_modern.cpp:39`; switch 18 hits `postfx_colourfilter_switch.cpp:102-521`; F10 `postfx_temporal.cpp:792-801`; F12 `postfx_atmos.cpp:318`; F19 `postfx_pipechain_pass.cpp:54`; finaleffects SMAA/FXAA `postfx_finaleffects.cpp:47,69`; radiosity body F7/F8 `postfx_radiosity_body.cpp:48-99`; default stays 0 | per-gate parity receipt under `legacyFaithful=1` (runtime); F1-F19 re-verified resolving, 0 missing gates (`docs/reports/legacy-faithful-reverify.md`, 06:23Z, Q40); `treeAlphaMipBoost` and `shadowBiasModel` zeroed in `applyLegacyFaithfulOverrides` (`main_config.cpp:945,954`); **Q41 DONE 2026-12-24 09:52Z** - `bldSplatTerrainOnly`, `bldTacOpaqueAlphaGuard`, `ededWindEnable` now exist and are zeroed too (`main_config.cpp:953-955`); board rows 71/83 |
| `sunShadow` M1 | `docs/reports/sunshadow-enable-runsheet.md` | M1 wired: module built, `sunShadowEnable` key, caster/composite/release, skip receipts, interior gate; shared `ShadowBias_Save/Apply/Restore` helper (`sunShadow.cpp:525-562`, Q39) | enable A/B run (board rows 69/72); M2-M4 per `shadows-master.md` |
| Statecontract bias columns (W9) | `docs/reports/statecontract-bias-columns-design.md` | **DONE 2026-12-24 overnight window 06:10-07:14Z (Q50-Q53)**: `SC_DepthBias`=30/`SC_SlopeBias`=31/`SC_COUNT`=32 (`statecontract.h:125-128`); `kScProfile[SP_COUNT][SC_COUNT]` 448 DWORDs (`state_profiles.cpp:7-13`); masked extended capture (`state_txn.cpp:96-235`, base arrays stay `SC_BASE_COUNT` 14); bias columns via override API (`shadowContract.cpp:284,1061-1084`), no raw `SetRenderState(D3DRS_DEPTHBIAS)` outside the table | runtime read of `[state_override]` `dbi`/`sbi` and `[SV-OUT] extDrift` bits 16/17 is morning probe MP5 (`docs/reports/morning-probe-checklist.md`); state-sync extended-sync plan is `state-sync-extended-audit.md` (Q38) |

- 2026-12-20 fold-in: W5 cloud hygiene parity DONE; statecontract/coronaShield
  modules landed; mirrorPass + spriteFlushShield phase 1; treeWind/motion_fx
  landed. Details in §5b.
- 2026-12-23 21:10 fold-in: standing board `docs/plans/next-lanes.md` read
  (78 rows, 14 done, 64 open at 21:05Z); shadow M2, `sunShadow` M1 wiring,
  PostFX slim steps 1-12, `legacyFaithful` outside-postfx gates, log-volume
  reduction, `[CMP2]` probe and the `SC_StencilEnable` phantom-slot fix folded
  into this table, §2, §3 and §6.
- 2026-12-23 22:35 fold-in: standing board `docs/plans/next-lanes.md` read
  (87 rows, 29 done, 58 open at 22:35Z); the wave-3 landings (shutdown AV fix,
  `Renewed120` root cause, `[BldBlack]` verdict, `[TexDbMiss]`, `ivGradeMask=0`,
  sun shafts exposure, `0x708300` hook, contract gate, `Shadows_DecalOpacity`,
  PostFX slim steps 16-29) folded into this table, §2, §3, §5b, §6 and §8.
- 2026-12-24 01:15 refresh: standing board read at 01:05Z (87 rows, 37 done,
  50 open) and the tree re-grepped after the post-finaleffects build; the
  shadow black-mass root-cause fix (`[StateCoh]`), the shadow legacy-sync entry
  hook at `0x7113B0` (`[LegacySync]`), sprite consensus device-authority, the
  whiteout carrier fixes, ped ambient freeze + interior flicker + ped owner
  order, PostFX slim completion (`postfx_finaleffects.cpp`), the in-flight
  F1-F19 postfx gates, ModernColorFilter dead-shader guards, TACveh/WallDepth
  logging cuts, Renewed120/shutdown AV, the shadow bias model and the interop
  docs are folded into this table, §2, §2b, §3, §6 and §8. Remaining open
  items are listed in the 01:15 fold-in block in §3.

## 2. Open regressions / stability (evidence-backed)

- **Normal-map + experimental-postfx regression family** (2026-12-18): ~7.7 fps vs 23.8, blank launch, corrupted meshes near CJ's house. Mitigated via INI restore; **root cause not found**. Bisect order from A11: `enableNormalMaps` alone (pipeChain off) → `normalBufferEnable` → radiosity toggles. Key coupling: normal buffer silently disables when `g_ssaoDepthTex` is NULL (`g_ssaoDepthTex` now in `src/render/postfx_depth.cpp`, `InitSSAOResources` now in `src/render/postfx_ssao.cpp:30` after the slim moves).
- **0x7F9A3C READ@0 crash** (RW D3D9 Im2D/raster family, post-HEAD builds 2026-12-18): open, owner hypothesis postfx.cpp. Same family as SMAA-Im2D classes; no skygfx frame in fault stack.
- **0x465F3F WRITE@0** (mixed CLEO/skygfx chain, 2026-12-18): open, shared ownership.
- Recon for both signatures (evidence chain, ranked hypotheses, next commands): `docs/plans/crash-recon-2026-12-20.md`.
- **Vehicles still visually wrong** (user verdict, memory-bank): needs in-game verification after the 24d911a parity work + A2 findings. **2026-12-23 16:36 run receipt** (orchestrator): 50x VEH AV READ `eip=5B94D41D fault=0x23` during gameplay + 1x shutdown AV `eip=0x7F36C2`; 47 dumps present. Queue rows 1 (VEH AV) and 2 (shutdown AV) in `docs/plans/next-lanes.md` §A own the next receipts. **Update 2026-12-23 22:35 UTC**: both are root-caused and closed on the board - (a) `eip=5B94D41D` is an external `Renewed120.asi` bug (`Renewed120.asi+0xD41D` reads `CCutsceneObject`-only `+0x17C`/`+0x180` past a plain `CObject`; gated by `Renewed120.ini` `CutsceneSkeleton=1`; skygfx is not in the call chain), source `docs/reports/veh-av-renewed-rootcause.md` (22:02Z), verification run is board row 79; (b) `eip=0x7F36C2` is `RwTexDictionaryDestroy(0x7F36A0)` on `detailTxd` at detach, source `docs/reports/shutdown-av-7f36c2.md` (21:56Z), FIX landed (`texdb_detail.cpp:14-15,220-235` skips the destroy and leaks `detailTxd` to the OS with the `[TexdbDetail] shutdown skip destroy` receipt; detach-policy comment `main.cpp:825-836`).
- **`[BldBisect]` read-out (16:36 run)**: all post-startup cycles `blackFrac 0.00`; removal from `buildingPipe.cpp` is owned by another lane - do not dispatch a harness-editing lane on `buildingPipe.cpp` while that lands (board rows 65/74; tree 01:15Z still has `kBlackMassBisect` on disk, `buildingPipe.cpp:2781` default `false` - the earlier `:2634` citation was stale).
- **SP_ShadowVolume exe-truth correction (2026-12-23)**: `shadows-master.md` §2.2 and `statecontract.cpp` now match the shipping exe - blend TRUE `ZERO/ONE`, ColorWrite `ALL` (was NONE), mask/writemask `0xFFFFFFFF`, composite `LESSEQUAL` ref 1. `baseline-parity-windows.md` row 9 reconciled to the same truth (the exe never writes COLORWRITEENABLE; `CSprite2d::DrawRect` `0x727B60` inherits the entry colour write). The profile is corrected but the span still does not enter: `[SV-IN] ... cfg=1 active=0 entered=0` (`next-lanes.md` row 11). **Update 2026-12-23 21:10 UTC**: the span-entering open item stays; the stale tail is replaced - `sunShadow` M1 is wired (see §3 fold-in 2026-12-23 21:10), `Shadows_DecalOpacity` now lives at `src/render/shadows.cpp:571` (decl `shadows.h:322`; re-grepped 01:15Z - the earlier `:568`/`:301` citations were stale) and is called from the contract composite `ShadowContract_CompositeDecalColor` (`src/render/shadowContract.cpp:1126-1145`, call site `:1277`, `[DecalOpacity]` receipt `:1143`), `postfx.cpp` is 353 lines at 01:08Z (PostFX slim complete, see §1), and the slim plan is `docs/reports/postfx-slim-plan.md`. **Update 2026-12-23 22:35 UTC**: the span gate is fixed - `ShadowContract_SessionEnabled` now honours an explicit `shadowContractEnable=1` even when the resolved `shadowMode` stays LEGACY (`shadowContract.cpp:403-420`, definition `:419`), and the static pass is hooked at entry `0x708300` (`ShadowContract_InstallStaticPass`, `:2266`, call `:2556`, install receipt `[ShadowContract] install done` `:2570`, static pass hooked receipt `:2305`); the contract on/off run is still the proof owed (board rows 27/75). The `[CMP2]` probe lives in `shadowContract.cpp:1560-1811` (receipt at `:1724`, `ShadowContract_InstallCompositeProbe` at `:1739`, installed on the contract-off path at `:2462`); `[ShadowDark]` is at `:823-910` (receipt `:903`). All shadowContract line numbers were re-grepped 01:15Z after the legacy-sync insertion shifted the file (`[LegacySync]` `:2108-2237`, hook `:2172`, install `:2192`, `InjectHook` `:2226`, call `:2463`).
- **SMAA pending-init may never complete**: verify rasters init from RenderScene_before.
- **Timecycle day/night consistency**: dusk ped darkness reported; all pipes on GetTimecycleAmbient().
- **CColourSet "Dir" reader build break** (waterPipe.cpp, 2026-12-20): the water light upload read a CColourSet member for the timecyc Dir column, which does not exist at +0x18 (`ambientBeforeBrightness` - see the layout note gta.h:300-304); build break, fix lane dispatched. Tree status 2026-12-20: `waterPipe.cpp:1253-1255` now reads `Weather__DirRed/Green/Blue` (declared `gta.h:341`, defined `weather.cpp:44`, visible via `skygfx.h:192`) and the offending read is gone. Green build not verified by this docs lane - the dispatched lane owns build confirmation.

## 2b. Depth-dependent features - DEFERRED INDEFINITELY (2026-12-20)

depthHookEnable removed 2026-12-20 (user decision: it only causes bugs); depth-based postfx features are deferred indefinitely.

| Feature | Consumer / config | Status |
|---|---|---|
| SSAO depth | `g_ssaoDepthTex` INTZ alias, `postfx.cpp` | DEFERRED INDEFINITELY |
| Normal buffer | `normalBufferEnable`, `g_normalBufferTex` | DEFERRED INDEFINITELY |
| Velocity buffer | `velocityBufferEnable` | DEFERRED INDEFINITELY |
| SSS depth | subsurface-scattering depth, `postfx.cpp` | DEFERRED INDEFINITELY |
| Height-fog depth | `HeightFog` pass | DEFERRED INDEFINITELY |
| God-rays depth | `GodRays` pass | DEFERRED INDEFINITELY |
| DOF depth | depth-of-field pass | DEFERRED INDEFINITELY |

`DepthHook_*` is now an inert stub API (`depthhook.cpp`/`depthhook.h`), kept only so consumers compile unchanged: `DepthHook_IsDepthUnavailable()` always returns true, the depth accessors always return NULL, and `g_intzTex`/`g_intzSurf` are always NULL. Refreshed 2026-12-24 01:15 UTC: still true in tree - `depthhook.cpp:30` logs the inert receipt (`[DepthHook] inert: no hook armed ...`), `DepthHook_IsDepthUnavailable()` at `:47`, accessors return NULL at `:58,:66`. `depthPrepassEnable` stays default 0 (zero-init of `Config configs[10]`, `main.cpp:51`; field comment `skygfx.h:433-436` "default 0 until verified on hardware"; INI read `main_config.cpp:1910`, save `:2964`; consumer gate `depthPrepass.cpp:172,436`) - `depthhook` is inert and the prepass is off by default, so the depth-dependent features below are unverified on hardware.

## 3. Known FIX items from the latest audits (not yet fixed)

Highest value first; each has file:line evidence in the lane report of 2026-12-19/20.

- SSAO `__except` paths: camera raster + sampled textures not restored (postfx.cpp) — HIGH.
- [ ] Unguarded Im2D dispatches on the default path: tonemap, RenderLumaPass, RenderIBLBuffer, IVGrade, YCbCr (line numbers were pre-slim-move `postfx.cpp`; the functions now live in the `postfx_colourfilter_modern.cpp` / `postfx_luminance.cpp` / `postfx_ibl.cpp` / `postfx_ivgrade_draw.cpp` TUs). Tree 01:15Z: colour-filter draws go through `guardedIm2DRender` (e.g. `postfx_colourfilter_modern.cpp:152`, `postfx_colourfilter.cpp:62,155,198,237,310`) and `DrawIVGrade` has a camera `__try/__finally` fence (`postfx_ivgrade_draw.cpp:282-300`); the remaining TUs still need a per-TU audit.
- DepthHook (INTZ depth substitution, `depthHookEnable`): **DEFERRED INDEFINITELY** - depthHookEnable removed 2026-12-20 (user decision: it only causes bugs); depth-based postfx features are deferred indefinitely. The old findings (unchecked INTZ substitute HRESULT, stale-size recreate leaving the postfx alias dangling, unbound INTZ with the option off) are moot: the hook code is deleted and `depthhook.cpp` is an inert stub API.
- Glass alpha 0.70-1.45 curve vs documented 0.3-0.8 (Glass_Vehicle.hlsl:157) — the most likely "vehicles messed up" candidate.
- Legacy pipes lost the state-shield wrappers (24d911a) — re-test or restore for PS2/GTAIV.
- Capability globals clobbered from INI parsing in legacy mode (main.cpp:2806).
- gRenderingSpheremap no longer set around CAR_NEO env capture (neoCarpipe.cpp:399).
- Env callback state leak + non-Force light upload (vehiclePipe.cpp:2795-2889).
- Building PBR exit hardcodes ZWRITE TRUE instead of saved value (buildingPipe.cpp:1588).
- envCar shaders: unguarded normalize (envCarPS.hlsl:44-46, envCarVS.hlsl:60-61).
- Dead `s_smaaHistAge` variable after TTL removal.

### Fold-in 2026-12-20 analysis wave (AN/SI/ST/PA, DEBUG_PROTOCOL §9-10, vehicle-parity-deltas, crash-recon)

- [ ] build/tools: `EDEDPluginAttach` is declared and defined but never called, so the EDED plugin is never attached (`extendedplg.cpp:45` def, `skygfx.h:1134` decl) - call it from the plugin attach/init path.
- [ ] render/treeWind: `TreeWind_UploadWindExt` is defined but never called (`motion_fx.cpp:362`, decl `treeWind.h:96`) - wire it into the tree-wind pass or delete it.
- [ ] ui/mode: ModeManager is a half-module - the `ModeManager_*` symbols are inert stubs (`debugmenu_ui.cpp:992`) - finish the module or delete the stubs.
- [ ] plants: ported `PC_PlantsMgr` externs `WindTabel[]` with no definition in the tree (`PC_PlantsMgr.cpp:329`, comment "defined in Entity.cpp") - provide the game-side definition or a wrapper.
- [ ] hooks: 0x5DA610 is replaced wholesale by `normalmap_init()` while other patches target the same function body (`main.cpp:5107-5113` coordination block) - confirm the prologue audit covers every orphaned mid-body patch.
- [ ] stability: 0x7F9A3C READ@0 root cause still unknown; HIGH hypothesis is a live `D3DPOOL_DEFAULT` resource at Reset (`crash-recon-2026-12-20.md:35`). The `[RESET]` instrumentation lived in the depthhook Reset vtable hook, which was removed 2026-12-20 (depth hook deferred indefinitely) - if this crash reopens, instrument the Reset path in a module that is not deferred.
- [x] vehicle parity: paint composite - env REPLACES paint at grazing instead of additive env with weight + contrast cap (`VehiclePBR_Modern.hlsl:380-390`) - DONE 2026-12-23 21:30Z (board row 18): `main()` `saturate()` guards on the c22/c23 loads + c44 weights (`VehiclePBR_Modern.hlsl:511-513,523,709`), ordered positive guards c3.x/c1.y/c1.w/c44.y (`:855-857`), main entry 1038->1036 slots, other 6 entries byte-identical, 113/0 shaders.
- [ ] vehicle parity: body-alpha classification (TAC texture classes + paint-marker alpha + per-texture c48.w override) not ported (`vehiclePipe.cpp:2827-2829`) - see-through/dissolving body panels. In flight 22:35Z; partial code `vehBodyAlphaReceipt` (`vehiclePipe.cpp:1799,1811`) + `bodyAlphaClass` (`:3230-3290`).
- [x] vehicle parity: glass draw never forces ALPHABLENDENABLE=TRUE nor restores the alpha-test bundle (`vehiclePipe.cpp:2857-2984`, the glass block sets alpha test only at `:2984`) - DONE 2026-12-23 21:30Z (board row 19): `VehGlassAlphaState` 3-layer exact restore inside the `__finally` fence (`vehiclePipe.cpp:2405-2406,2529-2534`; `vehicle_glass.h:93,107,114`; `vehicle_glass.cpp:707,759,784,823`); glass IBL sky mix also DONE (row 20: s3/c28 in the glass branch, `vehicle_glass.cpp:330-361,480`).
- [ ] vehicle parity: VS sun diffuse unattenuated (ref scales direct light to 0 at 0.65) (`vehicle-parity-deltas.md:19`) - in progress (L74).

Verified DONE in the tree this wave (do not re-open): transparency module-relative VAs (`transparency.cpp:20-27`); velocity RT HRESULT (checked, `postfx.cpp:3897-3910`); `Transparency_InstallHooks` (`main.cpp:5100`); `s_spriteForceValid` split-brain (internal static only, documented `spriteFlushShield.cpp:515-516`); parity #6 lens precedence (`vehiclePipe.cpp:2841-2850`); parity #7 zero-alpha defer (`vehiclePipe.cpp:2853`); parity #9 indoor IBL gate (`vehiclePipe.cpp:2788,2960`). (`[RESET]` instrumentation was in `depthhook.cpp` - superseded: the depth hook was removed 2026-12-20 and is deferred indefinitely.)

### Fold-in 2026-12-20 deep-audit core (DA1, `deep-audit-core.md`)

- [ ] readIniFile writes the global `config` instead of the target slot - nine reads (`main.cpp:3700-3701`, `3749-3750`, `3764`, `3868-3869`, `3882-3883`) - replace with `c->`, assert `configs[0]` stays byte-identical.
- [ ] Per-config settings live in process globals with one-way latches (`main.cpp:3964` forceWindShader -> `extendedplg.cpp:22`; `iCanHasSunGlare` only ever set false `main.cpp:3725-3729`) - move each into `Config`, derive capability flags per load (related to the capability-globals entry above).
- [ ] Legacy debug menu tables out of sync: `vehPipeStr` 10 labels while index 10 ("Modern") is used (`debugmenu_ui.cpp:222,243`); `buildPipeStr[3]="Mobile"` vs `BUILDING_PBR==3` (`:221`, `skygfx.h:213-221`); `colFilterStr` misses GTAIV/Modern (`:223,256`) - one enum table per enum, always create rows and disable them.
- [ ] Grass dual pass draws twice unconditionally and leaks ZWRITE (`main.cpp:771`, `1048`) - gate both legs on entry ZWRITE + alpha, restore the saved value.
- [ ] Timecycle has two writers and no master switch (`main.cpp:1958`) - one `Weather_ApplyFrame(enabled, weather, slot, timeInterp)` entry point.

### Fold-in 2026-12-20 deep-audit render-core (`deep-audit-render-core.md`)

- [x] `FxFramePass` camera-raster write now marks the front buffer: `UFB_MarkCameraDirty()` inside `FxFramePass` (`postfx_fx_passes.cpp:247` definition, marker `:352`); DOF combine / bloom composite / CA / grain / FXAA3 run through `FxFramePass` (`postfx_fx_post.cpp:170,206,242,287`); height fog `postfx_atmos.cpp:224`, god rays `:599`, colour-filter grade `postfx_colourfilter_modern.cpp:153`, YCbCr `postfx_finaleffects.cpp:153`. DONE 2026-12-24 01:15Z (old `postfx.cpp:4330-4617` citations were pre-slim-move).
- [ ] SSAO history marked valid when no SSAO pass ran (`postfx.cpp:6638`, `:6645`, `:6926-6928`) - set `g_ssaoHistoryValid` only when `spanOk`.
- [ ] Fault-path restores can run unbalanced: unconditional `DepthHook_Restore` in `__except` (`postfx.cpp:7515`, `:9389`) against a `Suspend` inside `__try` (`:7474`, `:9257`) - counted pair like `DrawSSAO` (`:6298-6302`).
- [ ] `DrawIVGrade` flips the camera with no fault fence (`postfx.cpp:3730-3734`) - `__try/__finally` like `:1291-1310`.
- [ ] `FxFramePass` samples camera-sized inputs with padded-FB UVs (was `postfx.cpp:4352` vs quad `:4371`; now `postfx_fx_passes.cpp:247`) - upload an FB->screen scale like HeightFog c3. GodRays is FIXED: RT-sized quad + content-rect UV domain + `sunUV` c0 in the same domain (`postfx_atmos.cpp:478-491`). HeightFog c3 citation still to re-grep in `postfx_atmos.cpp`.
- [ ] `CaptureScreenSize` trusts any camera raster (was `postfx.cpp:748-754`; now `postfx_utils.cpp:126`, called `postfx_colourfilter_switch.cpp:76`, `postfx_pipechain_pass.cpp:85`) - validate against `RsGlobal` like `SmaaGetTrustedScreenSize`.
- [x] `GetPipeChainTexture` never recreates on resolution change - DONE: res-aware self-heal (`postfx.cpp`, `GetPipeChainTexture`).
- [ ] `stateTxnEnd` flushes the RW driver cache per state (`statecontract.cpp:313-327`, flush `:322` inside the loop) - one flush after the L2 loop.
- [x] Sun shafts can never run: `kSunShaftsExposure` is a hard 0 - DONE 2026-12-23 22:35Z (board row 30): exposure is `config->godRaysExposure` with `kSunShaftsExposureDefault = 0.0034f` (`src/render/postfx_fx_passes.cpp:403-461`, exposure `:419-425`, `src/render/postfx_newfx.cpp:197-198`), `[FX] SunShafts armed+drawn` receipt (`postfx_fx_passes.cpp:461`); confirmation run is board row 81. (Citations re-grepped 2026-12-24 01:15Z; the earlier `:276-335`/`:334` were stale after the slim move.)
- [ ] D3D<->RW twin mapping exists twice (`pipelinecommon.cpp:1441-1508` vs `statecontract.cpp:359-396`; header warns `statecontract.h:22-28`) - one table.

### Fold-in 2026-12-20 deep-audit postfx-passes (`deep-audit-postfx-passes.md`)

- [ ] SMAA's "previous-frame depth" is current-frame depth (was `postfx.cpp:4957`, `postfx_temporal.cpp:481`; after the slim moves `DrawSMAA` is in `src/render/postfx_smaa_pass.cpp` with the velocity gate at `:587-620,694,708,774`, `CopyDepthToPrev` note `postfx_temporal.cpp:71`, `DrawFinalEffects` still in `postfx.cpp:936`) - move `CopyDepthToPrev` to the last consumer (end of `DrawFinalEffects` after SMAA) or give SMAA its own history.
- [ ] Quarter-res prepass publishes building-only depth as *the* global depth source (`buildingPipe.cpp:2724`, `skygfx.h:424`) - keep the output private to SSAO (`postfx.cpp:6655`), leave `g_ssaoDepthTex` NULL.
- [ ] Velocity and depth-history passes ignore `SetRenderTarget` failure then mark the result valid (`postfx_temporal.cpp:195`) - set `ok`/`velocityRendered` only on a successful bind.
- [ ] Depth alias not re-published after a runtime off->on toggle of `depthPrepassEnable` (`depthPrepass.cpp:197`) - re-publish in `QuarterDepth_Begin`.
- [ ] Shadow contract leaks one texture reference per stencil pass (`shadowContract.cpp:109`, `skygfx.h:842`) - `Release` after the restore `SetTexture`.
- [ ] `QuarterDepth_Begin/End` runs per building mesh (~50 D3D9 calls + one draw, `buildingPipe.cpp:2728`, `postfx.cpp:6631`) - bracket the pass once, swap only the PS.
- [ ] Quarter depth goes stale on frames with no building draw (`depthPrepass.cpp:255`) - clear or unpublish at frame start.
- [ ] Temporal framework is dead code and its math is duplicated inline (`temporal.cpp:182`) - adopt it or delete it.
- [ ] SMAA quality knobs are dead; temporal has no switch and no dt normalization (`skygfx.h:429`) - wire `smaaPreset` back or delete the fields.

### Fold-in 2026-12-20 deep-audit world-pipes (`deep-audit-world-pipes.md`)

- [ ] Unchecked env-map plugin dereference in PS2/Xbox material callbacks (`buildingPipe.cpp:1367->1380`, `:1596->1598`; `vehiclePipe.cpp:1486->1494`, `:1912->1932`, `:3566->3567`, `:4238->4255`) - guard like the PBR cb (`buildingPipe.cpp:2599-2611`).
- [ ] `BldDedupCache` not invalidated after `TagRenderCB` draws (`buildingPipe.cpp:447-469`, call sites `:1358`, `:1618`, `:2677`) - invalidate after the tag path.
- [ ] `CAR_MOBILE` / `CAR_ENV` can render nothing - hole in the world, no fallback (`vehiclePipe.cpp:4379-4388`; still true in tree, block now ~`:4760`) - fall back to the PS2 callback like `CAR_MODERN` (`:4396`).
- [ ] Vehicle pipe switch has no `default:` case (`vehiclePipe.cpp:4347-4405`) - default to PS2 (building twin `buildingPipe.cpp:2925-2928`).
- [ ] Xbox vehicle cb dereferences `pDirect` unchecked (`vehiclePipe.cpp:1822`) - NULL guard like `:789`, `:4198`.
- [ ] Mirror band fix not gated by `mirrorDistortionFix` (`mirrorPass.cpp:808`, `:777`, gate `:868`) - move the force-FFP + depth repair under the gate.
- [ ] `hookBuildingPipe` makes permanent exe patches independent of any toggle (`buildingPipe.cpp:3312-3314`, `Patch<uint8>(0x5D7200, 0xC3)`) - hand the vanilla pipe back when `explicitBuildingPipe` is off.

### Fold-in 2026-12-20 deep-audit entities (`deep-audit-entities.md`)

- [ ] Ragdoll bound to a raw `CPed*` with no pool/identity validation and never released on read failure (`ragdoll.cpp:575-590`, `610-623`, `534-549`) - store pool index + generation, validate, remove on failure.
- [ ] Ped contract is not a no-op when disabled: entry always forces ZWRITE/ZTEST/ZFUNC and runs `pipeForceAlphaBlock`/`chars_opaqueEnforce` (`chars.cpp:1225-1302`, `chars.h:64-67`) - wrap entry+exit in `if(config->pedOpaqueContract)`, fix the header text.
- [ ] Gib geometry requested with `0x11|0x100` (no POSITIONS/TEXTURED) and the UV copy strides `CVector` over `RwTexCoords` (`dismember.cpp:296-298`, `348`) - request `rpGEOMETRYPOSITIONS|rpGEOMETRYNORMALS|rpGEOMETRYTEXTURED`, copy u,v only.
- [x] `removeBone[32]` stack OOB write - DONE: `hidx >= 32` now rejected (`dismember.cpp:267`).
- [x] Gib atomic never added to its clump - DONE: `RpClumpAddAtomic` with rollback (`dismember.cpp:449`).
- [ ] `applyImpulse(impulse, rel_pos)` passed an absolute world position (Bullet wants a COM-relative offset) (`ragdoll_death.cpp:815`, `:831`; `dismember.cpp:480`) - pass `worldPoint - body->getCenterOfMassPosition()`.
- [ ] Failed `Ragdoll_c::Init` leaves `m_pPed` set, so `IsActive()` stays true forever (`ragdoll.cpp:203-231`, `512-523`) - clear on every false return, roll back in `AddRagdoll`.
- [ ] Alive-ped motion overlay runs unconditionally with no config key (`main.cpp:1951-1952`, `5408`; `skygfx.h:663-664`) - add `pedMotionEnable` (default off) and gate both calls.
- [ ] Death ragdoll stores raw `pPed`/`pClump` and dereferences them every frame (`ragdoll_death.cpp:82-83`, `1170-1228`) - validate the pool slot, deactivate when the ped is gone.
- [ ] `chars_init`/`chars_shutdown` have no callers (`chars.h:48-49`, `chars.cpp:1698-1743`) - call from main init/detach or delete the dead API.

### Fold-in 2026-12-20 deep-audit extras-rw (`deep-audit-extras-rw.md`)

- [ ] `GetGameTime()` is not a clock - gib lifetime and blood spurts broken (`dismember.cpp:119`, `CTimer.cpp:16`, consumers `:187`, `:526`, `:581`) - one unit (seconds or ms) in one helper.
- [ ] Hand-mirrored `RwTexture` layout reads the dictionary pointer as the texture name (`brdfLibrary.h:646`, `buildingPipe.cpp:2659`) - use the real header layout.
- [ ] `vehicles.ide` fields keep leading whitespace so every string compare fails (`vehicles.cpp:233`) - trim each token.
- [ ] `handling.cfg` parser can never parse a line (`vehicles.cpp:247`) - fix the tokenizer.
- [ ] 12-byte `CVector` copy into a 2-float texcoord array (`dismember.cpp:348`) - see the entities M1/M2 entry above.
- [ ] Wrong geometry format flags for the gib mesh (`dismember.cpp:296`, `rpworld.h:1291`) - same fix as entities M1.
- [ ] Two different addresses for `RpClumpDestroy` (`dismember.cpp:55`, `RenderWare.cpp:2287`) - one address.
- [ ] `DismemberState` leaks on every failed ragdoll activation (`ragdoll_death.cpp:431`, returns `:439-452`, `:464-468`) - allocate after validation.

### Fold-in 2026-12-20 deep-audit shaders (`deep-audit-shaders.md`)

- [ ] Six LIVE pixel shaders exceed ps_3_0's guaranteed 512 instruction slots (`pipelinecommon.cpp:871-874`: VehiclePBR_Modern 996, BuildingPBRPS 742, Water_V 568, Rubber 558, Water_IV 550, Water_Parallax 543) - compile static variants through multi-entry (`fast_build.py:443-471`); shrink the vehicle cluster-light arrays (`VehiclePBR_Modern.hlsl:69-70`).
- [ ] Unguarded half-vector `normalize()` in the live vehicle PBR PS (`VehiclePBR_Modern.hlsl:153`, call sites `:624`, `:638`) - use `HalfVecSafe` (`:154-158`).
- [ ] `CloudsPS` sprite entry pays the full procedural field; `drive` is dead (`CloudsPS.hlsl:246`) - wrap the field block in `if(drive > 0.0)`.
- [ ] `SSAO_Temporal` double-remaps its kernel hash (`SSAO_Temporal.hlsl:145`) - use `tapHash` directly like `SSAO.hlsl:192`.
- [ ] Legacy car-FX VS leaves TEXCOORD0 unwritten for `fxSwitch` != 1/2 (`vehiclePipeVS.hlsl:159`) - initialize `OUT.Texcoord0`.
- [ ] Register-map drift: PS constants uploaded every frame that no bound shader declares (`waterPipe.cpp:1772`, `vehiclePipe.cpp:3418`, `:3636`) - upload only declared constants.
- [ ] `main_building` reads c22.z/.w into `clearcoat`/`subsurface` and never uses them (`VehiclePBR_Modern.hlsl:832`, `buildingPipe.cpp:2668`) - remove the reads or the upload.

### Fold-in 2026-12-20 deep-audit build-docs (`deep-audit-build-docs.md`)

- [ ] `premake5.lua` is a decoy - regenerating destroys the only working build (`premake5.lua:3`, `:28`, `:72`) - mark deprecated at the top or make it match `build/skygfx.vcxproj`.
- [ ] A fresh clone cannot be built with MSBuild alone (`build/skygfx.vcxproj:88`) - commit the missing props or document the prerequisites.
- [ ] `build()` reports success when MSBuild fails (`tools/fast_build.py:678`) - check the exit code.
- [ ] Two shader jobs write the same CSO - nondeterministic embedded shader (`tools/fast_build.py:411`) - unique output names.
- [ ] The vcxproj compiles `transparency.cpp` twice (`build/skygfx.vcxproj:169`, `:188` - verified in tree) - remove the duplicate.
- [ ] Toolset/SDK pins disagree across three files (`build/skygfx.vcxproj:18`, `:63`, `premake5.lua:66`) - one pin.

### Fold-in 2026-12-20 deep-audit legacy-toggles (`deep-audit-legacy-toggles.md`)

- [ ] There is no master OFF for the base renderer (`main.cpp:5372`, `:53`, `skygfx.h:224`) - add a master gate that reproduces vanilla.
- [ ] Always-on exe patches with no INI key (`main.cpp:5553`, `:5732`, `:5336`) - key each patch or document it as non-toggleable.
- [ ] The default profile is not vanilla (`main.cpp:3402`, `:3354`, `:4372`) - decide and document the default.
- [ ] The Vanilla preset exists but is unreachable (`presets.cpp:176`, `skygfx.h:278`, `main.cpp:4055`) - expose it.

### Fold-in 2026-12-20 rage family (summary of `rage-*.md`)

- [ ] Single-cascade sun shadow map, seeded by the cascade split math (`rage-parity-matrix.md` §5, `rage-renderer-integration.md:192`, staged plan `rage-source-shadows.md:236` A1-A6, ~8.5-10 d) - own `R32F` depth RT modelled on `depthPrepass.cpp:128-201`, composite in a full-screen pass, not in the PBR shaders.
- [ ] Mie sun lobe + non-additive sky (`rage-sky-atmosphere.md:225` #1) - `DynamicSky.hlsl`: phase term from `dot(viewDir,-sunDir)` (c3), `sky *= saturate(1-phase)`, add sun lobe.
- [ ] Gloss-driven env mip (blurry reflections) (`rage-source-vehicles.md:295` #1) - `tex2Dlod(envMapTex, float4(uv, 0, mip))`, `mip = (1-glossiness)*maxMip`, needs a mip chain on the env raster.
- [ ] Water Fresnel is a dielectric curve (IOR 1.33) (`rage-source-water.md:147` #1) - add guarded `WaterFresnelDielectric(cosA, n2)` and a `WATER_FRESNEL_DIELECTRIC` model.
- [ ] Height-blended splat weights in `main_terrainSplat` (`rage-vegetation-terrain.md:272` #1) - port `bw *= pow(bw*height, k); normalize(bw)` (also blocked by the terrain-splat consumer item in §5).
- [ ] Enable and stabilise the shadow state contract (`rage-shadow-model.md:270` #1; default 0 at `main.cpp:4384`) - stabilise, then default on.
- [ ] Adopt the top-5 megashader helpers (`rage-megashader-helpers.md:239` #1-5) - tangent frame, normal reconstruct, parallax-corrected reflection, roughness-aware env weight, hemisphere fill in `PBR_Common.hlsl`.
- [ ] Sprite/corona opacity premultiply (`rage-peds-vfx.md:285` #1) - scale additive RGB by opacity in the CSprite wrapper / `coronaShield.cpp:177-192`.
- [ ] Corrected RAGE tonemap body (`rage-source-tonemap.md:387`) - follow-up fix lane against `TonemapPass.hlsl`.
- [ ] Lighting helper deviations (`rage-source-lighting.md:37`; `RAGE_CalculateAmbient` has collapsed flags) - fix per that report §3.

### Fold-in 2026-12-20 veg family (summary of `veg-*.md`)

- [ ] Per-vertex grass sway + per-plant phase (`veg-O5-perf.md:40` V1, `rage-vegetation-terrain.md:282`) - grass wind VS instead of the CPU matrix bend in `PC_GrassRenderer.cpp:498-513`.
- [ ] Per-vertex tree branch bend with painted stiffness (`veg-O5-perf.md:40` V2, `veg-V2-bend.md:385`) - new `TreeWindRage.hlsl` + `TreeWind_UploadWindExt`.
- [ ] Leaf translucency + cutout quality (`veg-O5-perf.md:40` V4, `veg-V4-leaves.md:17`) - `TreeAlpha.hlsl:111-139`.
- [ ] Mirror the ped span on the grass side (`veg-O4-atomics.md:205`) - pass scope at `CPlantMgr::Render`, TriPlant span in `DrawTriPlants`, reuse `bldConstReuse` for wind constants.
- [ ] Runtime toggling is unsafe for `treeWind`/`treeFx` (`veg-O6-prior.md:91`) - document the restart requirement or gate at install time.
- [ ] No vegetation FPS baseline exists (`veg-O5-perf.md:54`) - capture a controlled baseline (fixed INI/camera/time, `profilerGpuTimers=1`, repeated runs) before any perf work.
- [ ] Grass LOD / billboard chain (`veg-O5-perf.md:40` V5) - only if draw calls are the bottleneck; RAGE batch compute is not SM3.0-portable.

### Fold-in 2026-12-26 00:10 UTC (late landings 2026-12-25 23:00 – 2026-12-26 00:10 UTC; ASI 2,756,608 B @ 2026-12-26 00:02:30 UTC)

Tree evidence only (greps + `stat` by this lane, 2026-12-26 00:0x UTC); **no
boot this slice**, every runtime claim is UNVERIFIED. Building blocks the
23:40 block above (kept for history): ragdoll/Bullet removal (files deleted,
vcxproj cleaned, ASI grep 0), Maximum (Default) preset row 14, CAR_GTAIV → modern
EnvPBR, HeightFog analytic, night-floor clamp skip, cutscene light dirty flag,
decal min-state, menu parity, radar indoor map, water high-altitude.

| Area | Landing | Evidence |
|---|---|---|
| Preset row 14 `doglare` 0 | `doglare` flipped 1 → 0 in the Maximum (Default) preset row: the additive `CVehicle::DoSunGlare` sprite (`zen=0`) was the clipped yellow core + magenta fringe; Index 12 IV PC row intact as an ordinary preset | `src/core/presets_table.cpp` (row 14 comment "sun glare OFF (additive flare sprite caused pink/yellow chroma speckles at edges)"); `docs/reports/foliage-chroma-speckle-fix.md` §0.2; `src/core/main_lights.cpp:69` |
| Foliage chroma / speckle | `texAlphaVerdict` no longer forces `TAC_CUTOUT` for any zero-alpha texel on soft-alpha textures (`TAC_FADED` restored; binary masks ≤2 % fringe stay CUTOUT); TreeAlpha bind gate made **per material**; receipt `[TreeAlphaBind] … psBind=1`; `[TreeAlphaGate]`, `[TreeAlphaMip]`/`[TreeAlphaCfg]` now reachable | `src/render/texalpha.cpp` (`texAlphaVerdict` Q26 arm), `src/render/treeWind.cpp:501,719,724,831`, `src/render/buildingPipe.cpp`; `docs/reports/foliage-chroma-speckle-fix.md` |
| CAR_GTAIV vehicle → modern EnvPBR | `case CAR_GTAIV` dispatches to `CustomPipeRenderCB_EnvPBR` (modern PBR, PS2 fallback) — confirm on the next run via `[VehRefl] … pipe=10` / `[VehGlassRefl]` | `src/render/vehiclePipe.cpp:4830,4839,4843,3102,4061`; `docs/reports/vehicle-reflections-iv-fix.md` |
| Vehicle reflections / lights polish | `[VehRefl] … envBound=1 s1ok=1 …` (first 8 main-pass draws + on change), `[VehGlassRefl] glass=1 envBound=1`, `[VehAmbient]`, `[VehSun]` | `src/render/vehiclePipe.cpp:3102,4061`; `src/render/vehicle_specular.cpp:249,389`; `docs/reports/vehicle-reflections-polish.md`, `vehicle-lighting-consistency.md`, `latest-fixes-verification.md` |
| HeightFog analytic (kept) + night floor | `[HeightFog] depth src=none (analytic ray/horizon distance fog)` (`postfx_atmos.cpp:67`), `maxFog` 0.15, `[Tonemap] night floor SKIP: … interior= cutscene= sceneLuma=` (`postfx_colourfilter_modern.cpp:506`) skipped for interior/cutscene/`sceneLuma<=0` | `src/render/postfx_atmos.cpp:67,107,153`, `src/render/postfx_colourfilter_modern.cpp:506`, `shaders/ps/HeightFog.hlsl`; `docs/reports/interior-washout-fix.md`, `heightfog-mosaic-fix.md` |
| Cutscene light dirty flag + residuals | `RpLightSetColor` dirty-flag wrapper `[PedLight] … rw=1 … saved=… out=…` (`chars_ambient.cpp:403`); residuals: `ambOverridden` set BEFORE `chars_PedAmbientEnter` + SEH fence, dualPassPed/dualPassDefault leg restore, `chars_render.cpp` unchanged | `src/entities/chars_ambient.cpp:403`; `src/entities/chars_contract.cpp`, `src/render/pipeline_ambient.cpp`, `src/core/main_ped.cpp`; `docs/reports/cutscene-whiteout-lightfix.md`, `cutscene-light-residuals.md` |
| Shadow decal min-state | `[DecalFix] site=… f=… forced=… mask=0x… after blend=… src=… dst=…` + `[DecalState]` pass-entry snapshot (read-only) at both decal sites; class-B black blobs = 3-layer render-state desync (L1 rw/L2 drv/L3 device) | `src/render/shadowContract.cpp:2612,2693,2861`; `docs/reports/shadow-blob-fix.md`, `shadow-art-director-pass.md` |
| Water art pass + depth source | `[Water] depthValid=1 src=prepass` (`waterPipe.cpp:397`), `[WaterDraw] vp=… dsrc=…`; caveat: `depthValid=1` is the **quarter-res prepass alias** (PBR building/vehicle meshes only, cleared to 1.0 far = partial coverage), not true full-scene depth | `src/render/waterPipe.cpp:397,621`, `src/render/water_upload.cpp`, `shaders/ps/Water_Parallax.hlsl`; `docs/reports/water-art-director-pass.md`, `water-high-altitude-fix.md` |
| Menu parity + radar (kept) | `[NativeMenu] simplified categories=7 sections=30 tools=7` (`menu_native.cpp:4866,4914`), `[ImGuiMenu] style spec=style-v1 tabs= sections=30 … ui_preset=V`; `[UISkin] radar hook installed addr=…` + `[UISkin] radar draw mode=square src=mask\|interior_map` (`radar_hooks.cpp:166,404,436`) | `src/core/menu_native.cpp:4866,4914`; `src/core/menu_sections.cpp:187`; `src/core/radar_hooks.cpp:137,166,404,436`; `docs/reports/menu-parity-audit.md`, `radar-map-fix.md` |
| R17/R19/R20 race wiring | `race_progress/rewards/gate` `.h+.cpp` added to `build/skygfx.vcxproj` + `.filters` (`ClInclude 76 / ClCompile 176`, 0 dups) and wired in `Race_InstallHooks`/`Race_Shutdown`/`RaceCore_FinishRace`; receipts `[Race] progress record id=… place=…`, `[Race] gate blocked id=… reason=gate_locked`, `[Race] gate probe … status=unproven reason=no_verified_address`; default-off/`legacyFaithful` paths silent | `build/skygfx.vcxproj:187-200,325-338`; `src/race/race_core.cpp:64-132`; `src/race/race_gate.cpp:159,172`; `src/core/main_hooks.cpp:471`; `docs/reports/race-R17-R20-wiring.md` |
| MCLA R27 remap tool | `tools/race/remap_routes.py` (new, clean-room): probe/apply/selftest, 103 races → `K:\art\mcla_extract\race_pack_sa` (208 files), axis swap only, emits `placed=false` for every race; blockers: `class_mask_empty=103`, no district placement, 64 caps, vcxproj untouched | `docs/reports/mcla-R27-remap.md:1-16,86-108,144-167` |
| Leak audit — state core | `state_txn.cpp` 3 hardening fixes (F1 COM state-block ref leak on faulting Apply/Capture etc.) + `pipeline_state.cpp` 1 guard fix + 3 null-out guards; `state_sync`/`statecontract` unchanged; build green first attempt | `docs/reports/leak-audit-state-core.md` |
| Sprite flush residual | `FlushDraw blend=0/zen=0` rows are **pre-repair snapshots** in `SpriteFlushIndexedDraw_hook` (probe → receipt → `spriteFlushReapplyConsensus`), not un-repaired draws; cleanups in `spriteFlushShield.cpp`, `spriteflush_consensus.cpp`, `corona*.cpp` | `docs/reports/sprite-flush-residual.md:1-20` |
| Log-flood residual pass | Logging-only change-gated + 60 s heartbeat gates in `pipeline_transform.cpp`, `vehicle_state.cpp`, `fp_upload.cpp` (first 4 same-format receipts, then tuple-change/heartbeat only) | `docs/reports/log-flood-residual-pass.md` |
| main.cpp hardening H1-H6 | H1 `diag_shutdown()` wired as last detach action; H2 `chars_shutdown`/`normalmap_shutdown` skipped when `lpReserved != NULL` (one bounded receipt); H3 log-path zero-init + filename-only `.` search; H4 version probe through `SafeReadableSpan()`; H5 `config &&` guards; H6 `s_detachDone` latch | `src/core/main.cpp` (`DllMain`); `docs/reports/hardening-main-cpp.md` |
| Build | `E:/games/gtasa_skygfx_plus/skygfx.asi` = **2,756,608 bytes, mtime 2026-12-26 00:02:30 UTC** (stat 2026-12-26 00:0xZ; was 2,739,712 @ 23:37:32Z) | stat |

**Still open after this slice**: native menu **U6/U8** lane in flight (final ASI
reconcile pending); MCLA R27 blockers (`class_mask_empty=103`, no district
placement table, 64 caps, axis sign); docs sync of these reports into
`docs/INI Configuration.md` / program docs; user runtime verification of
cutscene/whiteout, foliage, water prepass-caveat, `[Race]` gates and the whole
preset-14 visuals; race R07/R08/R09/R10/R11/W12; expansion X1+.

### Fold-in 2026-12-25 23:40 UTC (ragdoll/Bullet removal, Maximum (Default) preset row 14, IV vehicle modern-PBR routing, reflection + lighting polish, HeightFog analytic rewrite, washout/cutscene fixes, menu parity audit, radar indoor map; ASI 2,739,712 B @ 23:37:32 UTC)

Tree evidence only (greps/stats 2026-12-25 23:45–23:47 UTC). No boot this wave;
every runtime claim below is **UNVERIFIED**.

| Area | Landing | Evidence |
|---|---|---|
| Ped ragdoll + Bullet removal | `src/entities/ragdoll.cpp/.h`, `src/extras/ragdoll_death.cpp/.h`, `src/extras/dismember.cpp/.h` deleted (ls ENOENT); Bullet include dirs + TUs dropped from `build/skygfx.vcxproj`; `ragdollEnable` config/menu/preset rows removed; `grep -rn 'ragdoll\|Ragdoll\|Bullet' src/` = **0**, `build/skygfx.vcxproj` = **0**; `third_party/bullet/` kept on disk | `docs/reports/ped-ragdoll-bullet-removal.md` |
| Maximum (Default) preset | row 14 in `presetNames[]`/`presetConfigs[]`; bp=PBR, vp=CAR_MODERN, cf=COLORFILTER_MODERN, grade=1 (`ivGradeEnable`), vcsTrails=0, detailMaps=1/stochastic=1, doglare=0/neoWaterDrops=0 (owned); default when `gamePreset` absent (`PRESET_SKYGFXPLUSULTRAMAXDELUXE`, `[Preset] default max preset applied name=… idx=14`); IV PC row 12 kept | `src/core/presets_table.cpp:17,92-116`; `src/core/main_config.cpp:1508-1525`; `docs/reports/default-maxed-preset.md` |
| IV vehicle modern PBR | `case CAR_GTAIV` dispatch calls `CustomPipeRenderCB_EnvPBR` (modern PBR) with PS2 fallback + `[VEHICLE] CAR_GTAIV … PS2 fallback` when neoCar unavailable; preset value stays `CAR_GTAIV(9)`; IV PC vehiclePipe 9 untouched in table; `[Preset] applied=Maximum (Default)(14)` receipt | `src/render/vehiclePipe.cpp:4830,4839,4843`; `docs/reports/vehicle-reflections-iv-fix.md` |
| Vehicle reflection polish | `[VehRefl]` capture-artifact (envBound=0 was spheremap-capture samples; main pass envBound=1); `VehiclePBR_Modern` clearcoat/window/sun glint; `Glass_Vehicle` reflectance; `[VehGlassRefl]` receipt; `[VehAmbient]` vehicle lighting consistency | `src/render/vehiclePipe.cpp:3102,4061`; `src/render/vehicle_specular.cpp:389`; `docs/reports/vehicle-reflections-polish.md`, `vehicle-lighting-consistency.md` |
| HeightFog analytic rewrite | depth-independent ray/horizon fog, `maxFog` 15 % (`kFogMax` 0.15), `[HeightFog] depth src=none …` receipt, `[PostFX] DrawHeightFog … maxFog=… depth=none`; interior skip `[HeightFog] SKIP interior=`; prepass depth gate kept for SSAO path (`QuarterDepth_ConfigOn = depthPrepassEnable \|\| heightFogEnable`) | `shaders/ps/HeightFog.hlsl:25,83,108`; `src/render/postfx_atmos.cpp:67,107,153,191`; `src/render/depthPrepass.cpp:181,458-460`; `docs/reports/heightfog-mosaic-fix.md`, `distance-fog-implementation.md` |
| Washout night floor skip | `[Tonemap] night floor SKIP: exp=… floor=… nightF=… (invalid/zero luma or no exterior night evidence)` — clamp skipped instead of forcing floor | `src/render/postfx_colourfilter_modern.cpp:506`; `docs/reports/interior-washout-fix.md` |
| Cutscene whiteout + light dirty flag | `chars_ambient.cpp` `RpLightSetColor` wrapper (line 22), cutscene path keeps light colour via wrapper, no `pDirect` boost; `[PedLight] … saved=… out=… rw=1` receipt; default-pipe cutscene props `[PedLight] ctx=cutscene-default` | `src/entities/chars_ambient.cpp:12-22,348,398-403`; `src/core/main_ped.cpp:524`; `docs/reports/cutscene-whiteout-lightfix.md`, `ped-lighting-pipeline-audit.md` |
| Shadow decal min-state | `[DecalFix] site=%s f=%u forced=%d mask=0x%X …` receipt in shadowContract | `src/render/shadowContract.cpp:2813`; `docs/reports/shadow-blob-fix.md` |
| Menu parity audit + polish | 30 sections (indices 0..29 incl. `RaceWorld` 29), MenuNav 7 categories, 7 ImGui tools, native dynamic receipt counts (`categories=… sections=… tools=7`), skin gate (`ui_preset` hidden when `customSkinning==0`) parity in changed list + INI keys pane; registry scan 2026-12-25 23:47Z: **356** row macro calls / **315** unique keys (audit report's "166 row registrations / 152 unique" is an UNDER-COUNT — stale, do not cite) | `src/core/menu_sections.cpp:187`; `src/core/menu_settings.cpp:85-118`; `docs/reports/menu-parity-audit.md` |
| Radar indoor map hook | `CRadar::DrawMap` 0x586B00 detour (interior map tiles) + `[UISkin] radar draw mode=%s src=%s …` (`src=square\|vanilla\|mask\|interior_map`) and `[UISkin] radar hook installed` receipts | `src/core/radar_hooks.cpp:137,166,356,404`; `docs/reports/radar-map-fix.md` |
| Water high-altitude fallback | `[WaterDraw] vp=… v=… i=… tier=… depth=… body=… style=… stages=… rt=… fog=…` receipt + high-altitude fallback | `src/render/waterPipe.cpp:621`; `docs/reports/water-high-altitude-fix.md` |
| R23 Race & World section | section idx 29 (`"RaceWorld"`, `"Race & World"`, MC_GENERAL), 12 rows (race*, worldAssetPack*, worldZone*, betaRestore*, worldDataDir), `MENUNAV_SECTION_COUNT` 29→30; built 3,203,584 B @19:45:50Z in its own lane | `src/core/menu_sections.cpp:184-190`; `docs/reports/menu-R23-race-world-section.md` |
| Race / expansion / world landings | R13 AI, R14 rubberband, R15 ranking, R26 import tool, R28 route packs, X0 expansion ABI, W13 texture tool + asset legal (reports on disk 20:52–21:02Z) | `docs/reports/race-R13-ai.md`, `race-R14-rubberband.md`, `race-R15-ranking.md`, `race-R26-import-tool.md`, `race-R28-route-packs.md`, `sa-expansion-X0-abi.md`, `world-W13-texture-tool.md`, `world-W13-asset-legal.md` |
| Build | ASI 2,739,712 bytes @ 2026-12-25 23:37:32 UTC (ragdoll-removal build was 2,728,448 @ 21:45:17Z) | `E:/games/gtasa_skygfx_plus/skygfx.asi` |

Stale items flagged: (a) `menu-parity-audit.md` row counts 166/152 under-count
the tree (356/315 at 23:47Z); (b) prior refresh blocks carry the older ASI
bytes (3,193,344 @19:17:33Z) — superseded, kept for history; (c) the
HeightFog "real depth path" report (`distance-fog-implementation.md`, 22:28Z)
is superseded by the depth-independent analytic rewrite
(`heightfog-mosaic-fix.md`, 23:35Z); (d) the §3 19:25 block's "remaining lanes
R07–R11" is stale: R13–R15/R26 landed, R17/R19/R20 remain wiring-only (no
R19 report on disk).

**Open after this wave**: foliage chroma speckle, MiMo water art pass, MiMo
shadow art pass, 8 paid lanes + 2 angels in flight (orchestrator-owned),
R17/R19/R20 wiring, race R07/R08/R09/R10/R11, expansion X1+, W12 polish
tracker, user runtime verification of everything above (morning probe
checklist receipts).

### Fold-in 2026-12-25 ~19:25 UTC (native-menu V-wave V1–V12 complete static + race/world P0/P1/P2 landings; ASI 3,193,344 B @ 19:17:33 UTC; closeout `docs/reports/native-menu-v12-closeout.md`)

Sources: `docs/reports/native-menu-v1-style.md` … `native-menu-v9-fix.md`, `native-menu-v11-acceptance.md`, `race-R{01,02,02b,03,04,06,18,28}-*.md`, `world-W{01..11}-*.md`, and this lane's `stat`/`sha256sum`/`tasklist`/binary-grep of `E:/games/gtasa_skygfx_plus/skygfx.asi` at 19:19–19:20 UTC. Docs-only fold; no code changed.

- [x] **V-wave V1–V12 complete (static/build)** — V1 tokens/helpers/clocks; V2 rows/bar/rail/truncation; V3 check (PASS, D1 low); V4 chrome + D1 fix; V5 markers/armed/copy, footer note omitted by design; V6 check (PASS, D2); V7 motion clocks/easing; V8 backdrop; V9 check (PASS, D1–D5); V9-fix (D1 file-local receipts, D2 slide clamp, D5 assert; D3 accepted, D4 skipped); V10 deferred by decision; V11 acceptance; V12 closeout. Ledger with ASI bytes/report paths in `native-menu-v12-closeout.md` §2.
- [x] **Deployed artifact re-verified** — `skygfx.asi` **3,193,344 bytes**, mtime **2026-12-25 19:17:33.784475800 +0000**, sha256 `2d6a5b29a604ab4ba080411ca0a886d6dd890c75be30d4870459a2d754e41e0d`; `gta_sa` not running; ASI contains style + `[Race]`/`[World]` receipt templates (greps in closeout §1). Frozen contracts held (hooks `0x57BA58`/`0x576FE0`/`0x573680`, slot-4, 12-slot, screen-27 row, 29 sections/57 pages/361 rows, `legacyFaithful`, no sprite/background writes) — `native-menu-v11-acceptance.md:107-116`.
- [x] **Race/world P0/P1/P2 landed and wired** — R01 parser/validator, R02 + R02b vcxproj wiring, R03 16 config keys, R04 core/state/hooks + `main_hooks.cpp` install order, R06 checkpoint engine (build-wired, harness fail=0, link anchor), R18 5 series blocks, R28 24 route packs, W01–W08 docs/pack scaffolding/loader/lister spike, W10 zone loader; W09 and W11 both **PASS (static) with 3 conditions** (`world-W09-wave-check.md:9-15`; `world-W11-wave-check.md:8-15`); ASI receipt greps `[Race] data load`, `[Race] hooks installed`, `[Race] checkpoint`, `[World] zone load`, `[World] pack load` all present.
- [ ] **UNVERIFIED — user runtime test**: V11 §2 receipt grep list + §3 14-item screenshot checklist; SA↔V toggle; race/world default-off boot lines and enabled boot with packs copied (`world-W11-wave-check.md` §4); slot-4 restore `ok=1 diff=0`; row counts 361/316 confirmed at runtime. No game launched by any agent.
- [ ] **Residual gaps** (closeout §6): V10 (P4 icons/font) deferred, footer left note omitted, tooltip/footer polish, row counts 361/316 vs 363/318, V9 D3 accepted / D4 skipped / V6 D2 no `[ERROR]` producer, execution-report doc drift (`SKYGFX PLUS` vs `GRAPHICS`), detach release unwired, pack deploy decision `[OPEN]`, W08 lister waiting on user-supplied ISO/MCLA copy (ISO status NOT EVIDENCED).
- [ ] **Remaining lanes**: R07 markers, R08 route line, R09 HUD, R10 integration (frame-tick hook + `RaceCheckpoints_Update`, remove `RaceCheckpoints_LinkAnchor`), R11 check, W12 HUD/UI polish tracker, ISO/MCLA listing wait, user runtime test.
- **Rollback**: `docs/plans/gta6-look-menu-rearrangement-plan/baseline/` (`baseline-pre-v1.txt`, `menu-family-pre-v1-2026-12-25.tar.gz`, `skygfx.ini.pre-v1.bak`, 17:37 UTC); `skygfx.ini.pre-partc.bak` / `skygfx.ini.bak_uilook_20261225`; git HEAD `24d911a` with `src/core/menu_native.cpp` + `docs/reports/` untracked (488 porcelain entries).
- **Board**: `docs/plans/next-lanes.md` new state block 2026-12-25 ~19:25 UTC + wave log; numbered rows 100–111 unchanged (V-wave tracked by the plan ledger and closeout report).

### Fold-in 2026-12-25 ~17:02 UTC (native-menu perfection plan Part C executed: A1–A20 done, ASI 3,045,888 B @ 16:59:12 UTC; report `docs/reports/native-menu-execution-report.md`)

Sources: 19 agent reports `docs/reports/native-menu-a{1..19}-*.md`, `docs/reports/native-menu-execution-report.md` (A20, 17:02Z), A20 `stat`/`sha256sum`/binary-grep of `E:/games/gtasa_skygfx_plus/skygfx.asi` at 17:01Z, and a static re-parse of `BuildSettingRows()` (`src/core/menu_settings.cpp:51-1358`). Does not supersede the 09:52Z overnight block (different program).

- [x] **A1–A19 landed in phase order P0→P4, A20 docs fold landed** — ledger with files, ASI bytes after each lane and report paths in `native-menu-execution-report.md` §2. Build green each lane (`--fastest` exit 0, 96 CSOs up-to-date / 0 failed, no `--check-shaders`).
- [x] **Shared core (A1/A2)**: new `src/core/menu_core.h` (138 L) + `src/core/menu_core.cpp` (637 L); 12 kinds / 24 gates / 14 step overrides / `kKeyDefaults` / `MenuCore_FormatImGui|FormatNative` / `MenuCore_HardOverride` / `MenuCore_StepFor`; golden harness 62,364 cases 0 fail (temp path `...\opencode\a1_golden\`, outside repo); native `NREK_*` mirror deleted; `core init` + `core adopt` receipts.
- [x] **Navigation & native foundations (A3/A9/A10/A12/A14/A15)**: 8th category **Tools & Config**; bounded breadcrumbs; cursor memory/clamp; 12-slot geometry; empty states; `[OVR]`/`[GATED]`/`(restart)`/`[lock]` markers + hard-override guard; 4 PresetChoice syncs + MASK/noise/enum edit shims (19 onEdit shims audited); NOISEQ parity 0..3; section desc + group header rows (action-20 SKIP) + `(OFF)` hint; L/R repeat acceleration (×1 ×6 then ×4, INT/FLOAT only); page staleness token + in-place rebuild (`page rebuild reason=`) and slot-4 backup/restore/stale-reset guards.
- [x] **Gap modules (A4/A5/A6/A7/A8/A13)**: Presets (17, press-twice, details, restart warning); Row options on every setting-row Accept + Reset defaults (29 sections, press-twice); Changed only + Search (overlay); Info (Effective summary, INI Keys 318 keys/32 pages, All Settings 318/32); Diagnostics (Effective/Subsystem/Forward+/Profiler/Noise + Regenerate noise); Named configs (`configs\*.ini` cap 32, Load/Overwrite press-twice, New → overlay) + Reload INI; hex hotkeys `0x%X` step 1 → overlay editor; shared `MenuCore_IsValidCfgName`.
- [x] **Shields + waves (A11/A17/A18/A19)**: real `MenuSection` **Shields** (index 28, 7 rows) + removed duplicate from ImGui Advanced pane → **29 sections**; all 29 wired in `SectionWaveForId`, `section check wave=1|2|3 id= rows= pages=` once per section/session; `CountSectionPages` fix (General 4→3); A18 fixes: `ClampMenuRanges` before persist, `IvGradeMaskSet` path, Film grain `Grain FX pass` label, Water `[lock]`; A19: Vehicle reflection `[lock]`.
- [x] **Art pass (A16)**: title and screen-27 row 7 = **`SKYGFX PLUS`** (`+` is not a plus glyph in FONT_GOTHIC/FONT_MENU — proven from `fonts.dat`/`fonts.txd`); CFont base state snapshot/restore (`0xC71A60..0xC71A9C`) on every exit incl. SEH; arrow gating `SafeReadableSpan`; `art pass back7=1 arrow=1 font_restore=1 title_glyph=plus_fallback` one-shot.
- [x] **Deployed ASI** (`stat -c '%s %y'` 17:01Z): **3,045,888 bytes, 2026-12-25 16:59:12 UTC**, sha256 `331448be…66c113` (pre-P0 2,971,136 @ 15:15:56Z, `baseline-2026-12-25.txt:403-405`); binary greps hit `stage2b installed`, `section check wave=%d id=%s rows=%d pages=%d`, `art pass … plus_fallback`, `SKYGFX PLUS`. Worktree uncommitted.
- [x] **Counts (A20 static parse + report tables)**: 29 sections, **57 section pages** (wave1 116 rows/18 pages, wave2 124/19, wave3 121/20), **361 rows / 316 unique keys** (40 dup keys) vs plan/parity's 363/318 — 2-row discrepancy flagged (`native-menu-execution-report.md` §4 #1); GTA IV = **22** rows not 24; A19 summary "129 rows / 393 entries" is wrong (table sums 121/164); page counts differ from chapter flat estimates because A12 desc/group slots count against the 12-slot budget (Main 6, Vehicle 4, Shadows 3, Advanced 5).
- [ ] **UNVERIFIED — needs in-game run**: everything visual/behavioural. Receipt grep list + expected values (`native-menu-execution-report.md` §5) and user test script (§6, ch 100 adapted to `SKYGFX PLUS` and Row-options-on-Accept); screenshots (§11) orchestrator/MiMo sign-off; ImGui regression; live receipt flood check; slot-4 restore and CFont restore in-game.
- [ ] **Residuals / deferred** (`native-menu-execution-report.md` §9): step diffs vs chapter prose left on shared `MenuCore_StepFor` (`dofBokehRadius`, `heightFogStartHeight` dead step, `tonemapMaxExposure`, `tonemapCurve*`, `ivGamma`, `waterSpecularPower` 1..1024, `vehPBRLayers`/`zwriteThreshold*` step 5); `kKeyDefaults` lacks `gta5Mode`, `cutsceneGlareFix`, `pointLightSpriteFix`, `interiorAmbientFix`; `RowNeedsRestart` (frozen `menu_rows.cpp`) lacks `shadowMode`/`shadowContractEnable`/`legacyFaithful`; `Forward+` `+` glyph in frozen/shared strings; Vegetation desc says "instancing"; docs rewrites ch 99 items 4–6 not done (page map 28-section stale, history map has no A1–A20 entries, parity closure addendum, polish/conventions/art-dir cross-refs; assembled `part-c` ch 92/97 text still says `SkyGFX+`/28 sections); `a1_golden` in temp; commit pending.
- **Rollback**: `docs/plans/native-menu-perfection-plan/baseline/baseline-2026-12-25.txt`, `menu-family-2026-12-25.tar.gz`, `skygfx.ini.pre-partc.bak` (7,977 B), temp `a1_golden\before\`+`sha256.txt`, per-lane recipes in each report.
- **Board**: `docs/plans/next-lanes.md` new state block 2026-12-25 ~17:0x UTC + section N rows 100–112 (9 open probe/residual rows + done marker).

### Fold-in 2026-12-24 09:52 UTC (final late landings Q14/Q24/Q26/Q30/Q41/Q43 + Q65 build; build 2,948,608 at 09:51:42Z; board 99 rows / 46 done / 53 open)

Sources: `docs/reports/q30-building-pbr-guard.md` (09:50Z), `docs/reports/q43-eded-wind.md` (09:51Z), `docs/reports/q59-cso-collision.md` (06:57Z), `docs/reports/overnight-run-report.md` §8, and a 09:52-09:57Z tree/stat/string spot-check. Supersedes the "Open after this wave" cell of the 09:36Z fold-in.

- [x] **Q14 DONE - `bldDedupLog` 5 s time gate** (`src/render/bld_receipts.cpp:4-29`, `bld_receipts.h:51`): `BLD_DEDUP_WINDOW_MS = 5000`, unsigned wrap-safe `GetTickCount` delta, silent unless at least one skip counter moved, counters zeroed per emitted line; `grep "% 600"` = 0 in `bld_receipts.cpp`/`buildingPipe.cpp`/`bld_variants.cpp`.
- [x] **Q26 DONE - texalpha CUTOUT arm** (`src/render/texalpha.cpp:274-283`): an alpha-carrying format (`texAlphaFormatCarriesAlpha`) with ANY zero-alpha texel now classifies CUTOUT even with partial texels present; all-zero stays OPAQUE; the binary 0/255 arm is kept first (`:271-275`); contract comment `:5-8`, `TexAlpha_ClassName` `:478`.
- [x] **Q24 DONE - `bldSplatTerrainOnly`** (`skygfx.h:906`, `main_config.cpp:953,2401-2405,2681-2682,2749,2992-2993,3468`): default 0; `bld_variants.cpp:170-178` requires `bldSplatSurfaceIsTerrain(bldSplatResolveSurfaceType(...))` (null/invalid resolves to 0 = reject); new bounded receipt `bldSplatTerrainReceipt` (`:44-95`) emits `[BldSplat] name='%s' detail='%s' tile=%d reason=terrainOnly|noSurfaceGate`, cap 32/process, one `[BldSplatOvf]` per 5 s, called `:215-217`.
- [x] **Q41 DONE - legacyFaithful overrides** for the now-existing keys (`main_config.cpp:953-955`): `bldSplatTerrainOnly = 0`, `bldTacOpaqueAlphaGuard = 0`, `ededWindEnable = 0` beside `treeAlphaMipBoost`.
- [x] **Q30 DONE - TAC_OPAQUE ALWAYS guard** (`buildingPipe.cpp:4545-4560`): `tacOpaqueGuard = config && config->bldTacOpaqueAlphaGuard != 0`, `forceAlways = !tacOpaqueGuard || (tacAlphaCarrying != 1)`; polarity finalized **1 = gate active, default 1 everywhere** (`main_config.cpp:452-453,954,2406-2412,2683-2684,2750,2994-2995,3469`; `skygfx.h:909-912`) so the live F2 guard of `class-g-splat-gate-code-proof.md` R2 is preserved; `legacyFaithful` forces 0; `[BldPbrTex]` / `bldLogPbrTex` untouched (`:4244`).
- [x] **Q43 DONE - EDED attach + default-off WIND** (`src/core/main_hooks.cpp:133-145`): `myPluginAttach` chains `... && TexDBPluginAttach() && EDEDPluginAttach()` and emits one `dbglog_first("EDED_attach")` receipt `[EDED] attached=1 ededAtmOffset=0x%X`; idempotence + partial-attach latch `src/rw/extendedplg.cpp:102-137`. WIND consumers gated on `ededWindEnable` default 0: `motion_fx.cpp:213-222` (`motionFx_windOwned` false when disabled), `buildingPipe.cpp:1951-1956,2351,3796` (PS2/Xbox/PBR callbacks fall back to `DefinedVertexShader::DEFAULT`); key `main_config.cpp:955,2413-2417,2685-2686,2751,2996-2997,3470`, `skygfx.h:913`.
- [x] **Q65 DONE - final build** (`E:/games/gtasa_skygfx_plus/skygfx.asi` = **2,948,608 bytes, mtime 2026-12-24 09:51:42 UTC**, stat verified 09:52Z): `python tools/fast_build.py --fastest` exit 0, `--shaders` 96 unique CSOs 0 failed; `E:` free 3245 MB; `git status --short` 465 entries = 154 M / 45 D / 266 ??; 18 key strings verified in the ASI (`LegacySync`, `WfStage`, `StateCoh`, `RadOut`, `AmbFrozen`, `CoronaWhite`, `[Preset] applied`, `[CopTrim]`, `[TacClass]`, `[Glass]`, `[VehIVpre]`, `[VehIVfault]`, `bldTacOpaqueAlphaGuard`, `bldSplatTerrainOnly`, `ededWindEnable`, `treeAlphaMipBoost`, `[EDED]`; `[BldSplat]` 2 hits). No persistent Q65 log left on disk - build figures are orchestrator-reported, artifact stat + strings re-checked here.
- [x] **Hardening / leak-audit suite complete (static + compile-time)**: 22 `leak-audit-*.md` + 3 `hardening-*.md` + `water-const-reuse-fix.md` = 26 reports (plus `ini-hardening.md`); earlier out-of-scope residuals `WaterConstReuse`, `particles_gpu` O1, `postfx_fx_passes` viewport/scissor and `chars_*` are fixed. No runtime leak/refcount observation exists for any fix - MP11/MP12.
- [ ] **Remaining: morning probes MP1-MP14 only** (`docs/reports/morning-probe-checklist.md`; 16-stage schedule, T1-T14) + non-code rows 93-95. Note the checklist's 06:55Z tree-state table still says `bldSplatTerrainOnly`/`bldTacOpaqueAlphaGuard` are absent - both keys are present now (Q24 default 0, Q30 default 1 = gate live); `ededWindEnable` stays default 0 until toggled (absence of WIND sway at default is expected).
- [ ] **Non-code rows still open**: 93 Q11 INI docs debt (186 parsed-but-undocumented keys, 153 wrong `Parsed In` cells); 94 epoch-wrap external consumers in `buildingPipe.cpp`/`main_scene.cpp`; 95 teardown residuals (`main.cpp` detach has no `diag_shutdown()`, `normalmap_shutdown` cannot unregister rpnormmap plugins, `DNInstance_default` VB-create-fail decl leak, 15 shaders without IDR = pre-existing skip). Residual by file: `docs/reports/overnight-run-report.md` §8.5.

### Fold-in 2026-12-24 09:36 UTC (second leak-audit wave 07:37-09:34Z; build 2,934,784 at 09:33:56Z; board 99 rows / 43 done / 56 open)

Sources: the 11 new reports listed below, `docs/reports/hardening-building-group.md` (07:41Z), a 09:36Z tree/stat spot-check. The wave was still writing at 09:34Z - re-stat owed if more edits land.

- [x] **Queue rows Q20/Q25/Q27/Q31 DONE** (`docs/reports/hardening-building-group.md`, 07:41Z, `buildingPipe.cpp`/`bld_receipts.cpp/.h`/`bld_material.cpp/.h`):
  - Q20: `bldConstLog` moved off the 1/600-call counter to a 5 s `GetTickCount` window (`blocks_uploaded`/`blocks_reused` cycle counters unchanged, `calls=` added); `[WallDepth]` new-tuple/transition lines gated to a 5 s window (max 8/window), `[WallDepthSum]` gains `win_suppressed=`; seen-set 64 and probe/bad per-frame budgets unchanged.
  - Q25: `bldLogPbrTex(name, fmt, w, h, levels, ps, tac, alphaDec, s1Owner)` in `bld_receipts.cpp/.h` - `[BldPbrTex]` keyed on the full tuple, cap 64/process + 4-slot overflow ring flushed by one `[BldPbrTexOvf]` per 5 s; call sites in the PBR cb (memoised via new 32-slot `bldTexDesc`, `buildingPipe.cpp:4244`) and the `bld_material.cpp` stage-0 guard.
  - Q27: `bldSamplerGuardS3(tag, entry)` (`bld_material.cpp:310`, called `buildingPipe.cpp:3969`) read-first/write-diff re-assert of s3 LINEAR/LINEAR/LINEAR + CLAMP U/V while `iblBound`; `BldSamplerState` gains `bias` (`D3DSAMP_MIPMAPLODBIAS`), `[BldMatSamp]` records `bias=%.2f` with bias in the dedupe key.
  - Q31: `bldPSProbeSphere` (`bld_receipts.cpp:678`, call `buildingPipe.cpp:2938`) - first 3 sphere-pipe draws per session emit `[BldPS] px=(r,g,b,a) ... pipe=sphere probe=i/3` with no `postfxDumpDebug` dependency (own budget; `BLD_PS_READBACK_MAX=6` flag-gated probe kept); board row 91 marked done, runtime `px=` read is MP3.
- [x] **Hardening findings in the building group**: H1 1x1 readback `SYSTEMMEM` lock/unlock + 4-interface Release now fenced (`locked` flag + `bldUnlockSafe`/`bldReleaseSafe` in `bld_receipts.cpp`/`buildingPipe.cpp`); H2 `bldPbrProbeStage` Release fenced (`bldReleaseSafe`).
- [x] **11 more leak audits landed 07:37-09:34Z** (22 `leak-audit-*.md` total on disk): `leak-audit-forwardplus.md` (07:38Z), `leak-audit-pipeline-shaders-lights.md` (07:39Z), `leak-audit-core-hooks.md` (07:40Z - null-guarded original callbacks in `main_scene`/`main_hooks`/`main_misc`/`main_lights`/`main_grass`, SEH fences on skidmark/tag/grass/cloud paths, FBWP `OpenThread` handle fix, grass PS re-create leak fix), `leak-audit-postfx-colour-iv.md` (07:40Z - colourfilter/ivgrade/finaleffects TUs), `leak-audit-postfx-smaa-luma-ibl.md` (07:40Z - unchecked `RwFrameCreate` in `SMAATryInitRasters` fixed with `RwCameraDestroy`+NULL rollback, SearchTex retried after AreaTex exists), `leak-audit-extras-entities.md` (07:41Z - `wheels` init latch reset on early failure, `RagdollDestroyWorld()` on every partial-allocation failure + `Ragdoll_Shutdown` slot clearing), `leak-audit-postfx-pipe-atmos-temporal.md` (09:32Z - `s_pipeChainNoPackTex` file-scope + released in `ReleasePipeChainClassifyResources`, classify c0/c1 PS constants save/restore), `leak-audit-postfx-rad-ssao.md` (09:32Z - `GetDepthFallbackTex` device-change tracking, checked RT/VP capture + scissor + bind SEH + PS c0 in `PostFX_CopyDepthToTexture`), `leak-audit-postfx-receipts.md` (09:32Z - `FxPostWfSampleRT0` `volatile` SEH state + `locked` flag + `pBits` guard), `leak-audit-vehicle-render.md` (09:34Z - `vehiclePipe_cleanup()` on all three `vehIvFence*` fault exits so VS/PS + s0-s5 never stay bound after a caught fault), `leak-audit-neo.md` (09:34Z - Neo VS handle ownership/device-recreate seam N1, `ONCE` idempotence N2, tweak-table finite/bounds guards N3).
- [ ] **Open after this wave (verified 09:36Z)**: Q14 `bldDedupLog` still `++calls % 600` (`bld_receipts.cpp:6-14`); Q24 `bldSplatTerrainOnly` 0 hits; Q26 dxtA not consumed by policy (`buildingPipe.cpp:4333`); Q30 `bldTacOpaqueAlphaGuard` 0 hits (its `bldLogPbrTex` half now exists); Q41 absent keys cannot be zeroed yet; Q43 `ededWindEnable` 0 hits / `EDEDPluginAttach` not chained; Q65 clean `--fastest` confirmation + `git status --short` count; morning probes MP1-MP14 + visual D slate unrun.
- [ ] **Deployment**: `E:/games/gtasa_skygfx_plus/skygfx.asi` = **2,934,784 bytes, mtime 2026-12-24 09:33:56 UTC** (stat 09:36Z; build inside the receipts/rad-ssao/vehicle/neo audit lanes; trail: 2,894,336 @07:14:53Z -> 2,926,080 @09:31:56Z -> 2,934,784 @09:33:56Z). Working tree uncommitted (branch `expIV-work`, HEAD `24d911a`, 465 paths: 154 M / 45 D / 266 ??).

### Fold-in 2026-12-24 07:15 UTC (overnight queue Q01-Q66 + 10 leak audits + follow-up hardening; build 2,894,336 at 07:14:53Z; board 99 rows / 42 done / 57 open)

Sources: `docs/plans/overnight-queue.md` (Q01-Q66, 11 waves + 14 morning probes), `docs/reports/overnight-run-report.md` (Q61, 06:56Z), `docs/reports/morning-probe-checklist.md` (Q62, 06:57Z), the ten `docs/reports/leak-audit-*.md` (06:45-06:54Z), the follow-up hardening reports (06:57-07:00Z), and a 07:39Z tree/stat spot-check. No game run happened in the window.

- [x] **Overnight queue: Q01-Q23 and Q28-Q66 minus the open rows landed** (`overnight-run-report.md` §2; 30/66 rows evidenced landed by mtime + grep at 06:55Z, 14 doc-only reports).
- [x] **IV rework audit fixes (Q01-Q10)**: `[GTAIV]` aliases only `ADD_IF_MISSING` when `iniGet2(...).empty()` (`main_config.cpp:2739-2747`); `[Config] resolved bp=%d vp=%d cf=%d grade=%d` load receipt (`main_config.cpp:2851`); preset columns 24/24 applied (`presets.cpp`, `q02-preset-columns.md`) and Vanilla 32/32 reset incl. `c->preset` (`presets_vanilla.cpp:39`, `q03-vanilla-preset-columns.md`); INI doc citations fixed (`q04-ini-doc-citations.md`); menu/comment alignment (`menu_presets.cpp:34-36`, `menu_settings.cpp:884-891`, `skygfx.h:1001`, `postfx_ivgrade_draw.cpp`, `debugmenu_ui.cpp`).
- [x] **PedAmbient + TreeAlpha log budgets**: Q12 `[PedAmbient]` only on transition + `[PedAmbientSum]` (`chars_ambient.cpp:146-157,262-277`, kills the 222,255-line top tag); Q13 distinct-tuple `[TreeAlphaBind]`/`[TreeAlphaCfg]` + 10 s summaries (`treeWind.cpp:540,597,903-943`); Q28 `treeAlphaMipBoost` key default 0 (`skygfx.h`, `main_config.cpp:446-448,945,2386-2390`, `treeWind.cpp:24,111,181`, `TreeAlpha.hlsl`), zeroed under `legacyFaithful` (Q41).
- [x] **Log flood + crash/logging hardening**: Q15 16 MB cap + `[LogVol] capped` + newest-4 archive (`diagnostics.cpp:88,199-204,1240`), `[LogVol]` top-5 (`:691`); Q17 `[HANG]` adds `eip=`/`top=` (`crashhandler.cpp:736,773,779,806,911,923-932`); Q18 `s_faultSeen` watchdog suppression (`crashhandler.cpp:70,314,702-740,1153-1175,1242`); Q19 `vehReceiptGate` (`vehiclePipe.cpp:1782,2270-2290,3876-3899`); Q22 `[CoronaFlushSum]` + first-16/5 s (`coronaShield.cpp:1091-1100,1147`); Q23 `[SfConsensusSum]` + 8-sample bound (`spriteflush_consensus.cpp:88-89,419,483`); Q48 `diag_removeVEH` dropped decision comment (`diagnostics.cpp:1312`), `diag_ringDump` wired (`:1063`); Q15/Q17/Q18 re-verified preserved by `leak-audit-diagnostics-crash.md`.
- [x] **State / contract**: Q33 `[CMP2]`/`[CMP2-POST]` paired `rw/drv/dev/pend` read (`shadowContract.cpp:1707-1722`); Q35 single flush in `state_txn.cpp:401` (`stateTxnEnd`) / `:60` (resync), 0 flushes in `statecontract.cpp`; Q36 `PipeRWFlushAt` + `StateBlockLive` + alphaexit flush-then-pin (`pipeline_state.cpp:107-152,436,560-576`); Q37 txn block APIs documented INERT (`statecontract.h:158-170,211`, `state_txn.cpp:331`); Q39 shared bias helper (`sunShadow.cpp:525-562`); **Q50-Q53 bias columns DONE** - `SC_DepthBias`=30/`SC_SlopeBias`=31/`SC_COUNT`=32 (`statecontract.h:125-128`), `kScProfile` 448 DWORDs (`state_profiles.cpp:7-13`), masked extended capture (`state_txn.cpp:96-235`), override API + `kSvColumnName` `SC_COUNT`-sized (`shadowContract.cpp:284,1061-1084`).
- [x] **Dead-source / dead-TU / build hygiene**: Q34 `q34-shadows-cleanup.md` (`Shadows_LegacyDecalAlpha` removed, header wiring reconciled); Q44 `DrawProfilerTab` gone; Q45 `q45-imgui-recreate.md` (`[ImGuiReset] created=` verified in ASI); Q46 `FxEntryFrameIsWhite`/`FxBloomInfoReceipt`/`FxWhiteFrameReceipt` 0 hits; Q47 `ModeManager_*` 6 stubs (`debugmenu_ui.cpp:1867-1878`, `modeManager.h:5,30`); Q49 `gta.cpp` 233 lines; Q54 `temporal.cpp/.h` gone (0 includes); Q55 `SMAA.cpp/.h`, `EdgeDetection.h`, `normalmap_plugin.cpp`, `HLSL_hook.cpp/.h`, `test.cpp` gone; Q56 `PC_PlantsMgr*`, `custom_mode.cpp`, `mobile.cpp`, `pc_patched_mode.cpp`, `ps2_mode.cpp`, `xbox_mode.cpp`, `skygfx_bridge.cpp`, `menu_inject.cpp/.h` gone; Q57 `q57-skygfx-cleanup.md` (10 dead mode decls removed, 6 orphan headers 0 includers); Q58 vcxproj/filters 06:41Z; Q60 `VehShaders_ResetSurfaceMemo`/`InvalidateSurfaceTypeCache` 0 hits (`veh_shaders.cpp`, `brdfLibrary.h`, `wheels.*` 06:24Z).
- [x] **Q59 build-tool CSO collision fix**: `docs/reports/q59-cso-collision.md` (06:57Z) - `multi_entry` table above the single-entry scan, its basenames form `reserved_cso`, single-entry `neoVehiclePass1VS/2VS.hlsl` rows skipped with `NOTE:` (multi-entry wins, no CSO names/IDs changed), duplicate-output `RuntimeError` guard, `--check-shaders` covers all 113 via temp files; `py_compile` exit 0, `--check-shaders` 113 passed / 0 failed, `--shaders` 96 unique CSOs / 0 duplicate / 0 failed.
- [x] **Shader proofs**: Q29 `q29-shader-bounds-proof.md` (`--check-shaders` exit 0, 113/0; bounds PASS for `buildingPipePS.hlsl`/`VehiclePBR_Modern.hlsl`, 7 residual low/visual notes); Q66 `class-g-splat-gate-code-proof.md` (R1 PASS for `block2_high`/`gen_chrome`/`sjmlaeloda999`/`ws_dudelogo`; CPU `bldSplatTerrainOnly` gate absent; shader slope gate live; fxc slots `main_terrainSplat` 99, `main_building` 859, `main` 1,065; 0 shader edits); Q32 `[GridProbe] ibl_capture ... smp=` (`postfx_ibl.cpp:271`).
- [x] **Ten leak audits (06:45-06:54Z)** across ~30+ TUs (`overnight-run-report.md` §2.7): `leak-audit-postfx-lifecycle.md`, `-env-ibl.md`, `-mirror.md`, `-water.md`, `-rw-plugins.md`, `-texdb.md`, `-depth-sunshadow.md`, `-pipelinestate.md` (F1 epoch wrap reset `[StateCoh] raw epoch wrapped`, F2 device change clears L3 proof, F3 `StateBlockKeyFromShadow` epoch check), `-diagnostics-crash.md`, `-sprite-corona.md` (L1 HIGH `SPRITE_WIN_FLUSH` frame-net leak fixed; O1 `particles_gpu.cpp:835` noted out of scope).
- [x] **Follow-up hardening lanes landed**:
  - `docs/reports/leak-audit-chars.md` (06:59Z, `chars_render/texture/contract/ambient.cpp`): failed-call COM ref hardening, entry-capture balance bits on contract exit, `legacyFaithful` live-toggle balance leaks fixed, SSS sampler/constants save-restore, pDirect fill fault ordering + non-finite guards.
  - `docs/reports/water-const-reuse-fix.md` (06:59Z, `water_upload.cpp`): `WaterConstReuse` treats `count` as float4 register count, compares/copies `count*4` floats, slot bounds 4 regs / 16 floats, null/tier/finite guards; ASI 2,891,776 at 06:59:14Z.
  - `docs/reports/hardening-particles-gpu.md` (07:00Z, `particles_gpu.cpp`): O1 `SpriteFlushShield_Capture()` moved inside one `__try`, `FillVB` VB unlock on fault, `EnsureVB`/`Shutdown` release safety + device tracking, `FxCamBuild`/`FxProject` finite guards, `FrameFlush` bound clamp, `GetDeviceCaps` SEH; ASI 2,893,824 at 06:59:51Z.
  - `docs/reports/hardening-postfx-fx-passes.md` (07:00Z, `postfx_fx_passes.cpp`): `FxPassToRT`/`FxFramePass` capture-flagged viewport/DS/scissor save-restore, SEH-fenced pass body + restore, `FxDepthState` pre-seed, RT0 probe, `DrawSunShafts`/`DrawDOF` finite clamps; ASI 2,893,312 at 07:00:26Z.
- [x] **Magenta wall L3 blend pin**: `buildingPipe.cpp:948-963` (07:00Z) - `buildingPipe_setVertexAlpha` also pins device `D3DRS_ALPHABLENDENABLE`; L1/L2 pair was `applied[]`-gated so raw writers could leave the device blended while the cache held FALSE, drawing opaque `TAC_OPAQUE` meshes blended and bleeding under-alpha RGB as speckle (`[WallDepth]` proves `NODEPTH ... hasAlpha=0 ... blend(dev=1)` on `block2_high`/`gen_chrome`/`ws_oldpaintedyello`/`cos_hiwaymid_256`/`sandnew_law`/`ws_carparknew2a`).
- [x] **TACveh/PBRConst flood cut v2**: `vehicle_state.cpp:31-136` run-bounded `[TACveh]` (per-texture/per-verdict caps, change-only reprint, collision first 16/process, one 5 s `[TACveh] summary`; v1 printed 26,943 lines in 9 min), `texalpha.cpp:23-94` `[TACvehSum]` 5 s summary, `pbrConstLog` one line per ~10 s per tag (`vehicle_state.cpp:792-808`); file mtimes 07:13-07:14Z, deployed ASI 2,894,336 at 07:14:53Z.
- [x] **Ground-shadow analysis**: `docs/reports/run-0608-shadow-analysis.md` (06:18Z) - no shadow-composite/decal state failure in 06:07:40-06:08:10; black C-arcs = `CSkidmarks` tyre-mark ribbons (`particleskid`, default black {0,0,0,255}); dark-grey polys = legitimate static/projected shadow geometry; `[CMP2-POST]` tuple healthy (`blend=1 src=5 dst=6 zen=0 stencil EQUAL ref=1`); `[LegacySync]` reconciled every logged pass entry; `[FlushDraw3L]` rw=drv=dev agreement.
- [x] **Docs Q61/Q62**: `docs/reports/overnight-run-report.md` (06:56Z) and `docs/reports/morning-probe-checklist.md` (06:57Z; 16-stage schedule MP1-MP14 + visual D slate, 14 decision tables T1-T14, safety protocol, capture/grep recipe, 06:55Z tree-state table).
- [x] **Board `docs/plans/next-lanes.md` refreshed 07:15Z**: row 92 done via Q42 `rw-deferred-state.md`; rows 93-99 appended (theme M: INI key-audit doc debt, epoch-wrap external consumers, detach/normalmap cleanup gaps, class-G absent keys Q24/Q25/Q30/Q31/Q41, log-flood remainder Q14/Q20, Q26/Q27, Q65 final build + morning probes); rows 17/24/27/42/43/44/45/55/59/64/65/76/88/89/90/91 annotated; totals 99 rows / 42 done / 57 open; wave log `2026-12-24 06:10-07:15 UTC`.
- [ ] **Open queue rows (verified in tree 06:55Z + 07:39Z spot-check)**: Q14 `bldDedupLog` still `++calls % 600` (`bld_receipts.cpp:6-14`); Q20 partial `bldConstLog` still `% 600` (`buildingPipe.cpp:2938`, call `:3664`) though `[WallDepthSum]` landed (`:986-1016`); Q24 `bldSplatTerrainOnly` 0 hits (`bld_variants.cpp` 04:19Z); Q25/Q30 `bldLogPbrTex`/`bldTacOpaqueAlphaGuard` 0 hits (substance pre-existing: `[BldPbrTex]` `bld_receipts.cpp:1561`, call `buildingPipe.cpp:4084`; alpha-carrying guard `bldTexFormatCarriesAlpha` `buildingPipe.cpp:4317,4333`); Q26 `dxtA` computed/logged (`texalpha.cpp:138-143`) but policy consults only format-only `bldTexFormatCarriesAlpha`; Q27 `bld_material.cpp` untouched since 20:39Z (`[BldMatSamp]` `:214-258` pre-existing); Q31 `[BldPS] px=` still `postfxDumpDebug`-only (`bld_receipts.cpp:305,447`); Q41 new keys absent so only `treeAlphaMipBoost`/`shadowBiasModel` zeroed (`main_config.cpp:945,954`); Q43 `EDEDPluginAttach` defined (`extendedplg.cpp:102`) but not chained from `myPluginAttach`, `ededWindEnable` 0 hits; Q65 clean `--fastest` confirmation pass + `git status --short` count owed (45 deleted / 462 dirty paths uncommitted).
- [ ] **Morning probes unrun (need a game run)**: MP1-MP14 + visual D slate per `docs/reports/morning-probe-checklist.md` (IV preset activation, class-G INI arms + receipt read, tree foliage, shadow bias R1/R2, shadow contract on/off + `[CMP2]` pending read, sunShadow A/B, block-grid bisect, white capture, `Renewed120` gate, FPS verification, hang false-positive, corona cone, yellow markers, magenta-wall rerun); owning board rows 24/27/29/64/65/69/72/73/74/75/76/79/80/82/91.
- [ ] **Residual leak-audit risks still open**: epoch-wrap external consumers in `buildingPipe.cpp`/`main_scene.cpp` (next-lanes row 94); `main.cpp` `DLL_PROCESS_DETACH` has no `diag_shutdown()`, `normalmap_shutdown` cannot unregister rpnormmap plugins, `DNInstance_default` VB-create-fail decl leak, 15 shaders without IDR = pre-existing build skip (row 95); Q11 INI key-audit doc debt - 186 parsed-but-undocumented keys, all 153 `Parsed In` cells name wrong files (`ini-key-audit.md`, row 93); class-G absent keys Q24/Q25/Q30/Q31/Q41 (row 96); log-flood remainder Q14/Q20 (row 97); Q26/Q27 (row 98); Q65 final build + morning probes (row 99). FIXED in the follow-up lanes: `WaterConstReuse` (`water-const-reuse-fix.md`), `particles_gpu` O1 (`hardening-particles-gpu.md`), `postfx_fx_passes` viewport/scissor (`hardening-postfx-fx-passes.md`), `chars_*` (`leak-audit-chars.md`).
- [ ] **Deployment state**: `E:/games/gtasa_skygfx_plus/skygfx.asi` = **2,894,336 bytes, mtime 2026-12-24 07:14:53 UTC** (stat, 07:39Z); build trail 2,860,544 (05:44Z) -> 2,867,200 -> 2,871,296 -> 2,883,072 -> 2,886,144 -> 2,889,728 (06:54:35Z) -> 2,891,776 (06:59:14Z) -> 2,893,312 / 2,893,824 (07:00Z) -> 2,894,336 (07:14:53Z); working tree uncommitted (branch `expIV-work`, HEAD `24d911a`).

### Fold-in 2026-12-24 05:45 UTC (IV rework Waves 1-6 + fix batch; build 2,860,544; board read at 05:45Z)

- [x] **IV rework Waves 1-6 DONE** (`docs/reports/iv-mode-rework-plan.md` executed, 05:32Z; `docs/plans/iv-mode-modular.md` marked SUPERSEDED 2026-12-24):
  - GTA IV is an ordinary preset row (`IV Xbox 360`, `IV PC` in `src/core/presets_table.cpp`: `buildingPipe=GTAIV`, `vehiclePipe=GTAIV`, `colorFilter=GTAIV`, `ivGradeEnable=1`, the old `IVMode_ApplyDefaults` columns incl. `detailMaps/stochasticTexturing/sunGlare/neoWaterDrops/envMapSize/envMapFarClipMult`, SMAA `-1` sentinel).
  - `ivMode` Config/PresetConfig field and INI key renamed `ivGradeEnable` (`src/skygfx.h:311,497`; `presets.cpp:47`); `pipeline=GTAIV` also sets `colorFilter=COLORFILTER_GTAIV` (`main_config.cpp:1057`).
  - `[GTAIV]` live aliases `ivBuilding/ivVehicle/ivColorFilter/ivTone` parsed at load (`main_config.cpp:1756-1809`), mapped onto `buildingPipe`/`vehiclePipe`/`colorFilter`/`ivGradeEnable` with `[IVMigrate]` receipts, normalised to `-1` in memory; `[GTAIV] ivWater/ivShadows/ivPeds/ivWeather` are dead stored keys (`[IVDeadKey]`, `main_config.cpp:1811-1818`); `ivSaturation`/`ivCurves` dead stored keys too.
  - `src/render/iv_mode.cpp` and `src/render/iv_mode_modular.h/.cpp` deleted (removed from `build/skygfx.vcxproj`).
  - Legacy `[SkyGfx] ivMode` still read as a migration alias only (`src/core/main_config.cpp:1719-1726`), one `[IVMigrate] key=ivMode value= -> ivGradeEnable`; new key `ivGradeEnable` wins; family default (1 if any of building/vehicle/filter = GTAIV) when both absent; save writes `ivGradeEnable` (`main_config.cpp:2990`) and stops writing `ivMode`.
  - Build green, deployed ASI **2,860,544 bytes** (`E:/games/gtasa_skygfx_plus/skygfx.asi`, 05:44Z); working tree **uncommitted** (branch expIV-work, large uncommitted set incl. deleted `src/render/iv_mode.cpp`, modified `src/core/*`, `resources/cso/*`).
  - Docs updated (2026-12-24): `docs/INI Configuration.md` (ivGradeEnable, legacy alias, `[GTAIV]` aliases/dead keys, IV preset grading, GTAIV colorFilter mapping), `docs/Backwards Compatibility.md` (same), `docs/plans/iv-mode-modular.md` (superseded).
- [x] Tree edge speckle / foliage bind: done (`docs/reports/tree-edge-speckle-analysis.md`, 05:18Z).
- [x] Motion blur: fixed.
- [x] Cyan trim (COP): demoted (`docs/reports/cop-cyan-trim-analysis.md`, 05:11Z).
- [x] Night cloud band (night glow band): fixed (`docs/reports/night-glow-band-analysis.md`, 05:11Z).
- [x] IV crash (vehicle, stack overflow): fixed (`docs/reports/iv-vehicle-crash-analysis.md`, 05:08Z).
- [ ] **Verify on next user run** (no user run since 05:44Z build):
  - IV preset activation: `[Preset] applied=IV PC` (or `IV Xbox 360`), `[IVGrade] enable=1 mask=0x..`, `[IVBld]` present, `[VehIV]`+`[VehIVpost]` pairs with no crash, `[IVFallback]` 0 lines.
  - Legacy `ivMode` INI migration: old `[SkyGfx] ivMode=1` -> `[IVMigrate] key=ivMode value=1 -> ivGradeEnable`; `ivGradeEnable` wins when both present; saved INI has `ivGradeEnable` and no `ivMode`; `[GTAIV]` aliases emit `[IVMigrate]` and normalise to `-1`; `[IVDeadKey]` for `ivWater/ivShadows/ivPeds/ivWeather/ivSaturation/ivCurves`; `[IVMode]`/`[IVModeSrc]` receipts absent.
  - Visual: night cloud band, cyan trim, tree speckle, motion blur.

### Fold-in 2026-12-24 02:05 UTC (board `docs/plans/next-lanes.md` read at 02:05Z: 92 rows, 41 done, 51 open; tree re-grepped 02:00-02:04Z)

- [x] Run 2026-12-24 01:52-01:56 on build 2,837,504: whiteout ABSENT (`[WhiteFrame]` 0; `[WfStage] armed` `postfx_wfreceipt.cpp:187-194` + two non-white events); performance much better (30-96 FPS typical, heavy scenes 6-18); remaining classes: black wedges/black buildings still dominant; block-grid black squares with colored dots; `[SpriteQuad] tag=flush70CF20` up to 265k quads/5 s, `maxSize=2338px` half-extent (`spriteFlushShield.cpp:388,633`, `main_lights.cpp:260`); `[CoronaFlush]` s0 `tex=cloud1` `tf` garbage (`coronaShield.cpp:567-570,1127`); `[CMP2]` 123/150 volume-state; `[LegacySync]` fixes 1-4 states at pass entry (`shadowContract.cpp:2108-2169`, receipt `:2156`); `[StateCoh] alpha-exit restore!=pin` vtx/ref/fn drift (`pipeline_state.cpp:1297-1304`); `[BldBlack] pipe=sphere verdict=unknown` with clean inputs (`bld_receipts.cpp:814-894`). Board rows 10/15/24/29/31/42/43/44/45/46/47/48/49/50/51/52/53/59/60/64/67/73/75/76/80/82 annotated.
- [x] RW 3.6 deferred dirty-list interpretation of `[CMP2]`: `RwD3D9SetRenderState` (`0x7FC2D0`) stages pending[] plus a dirty list; `_rwD3D9RenderStateFlushCache` (`0x7FC200`) flushes it before every draw (`pipeline_state.cpp:636-637,1400-1417`). `[CMP2]` at `0x71167F` (`shadowContract.cpp:1724,1783`) samples the LAST FLUSHED state before `DrawRect`, so 123/150 volume-state is a pre-flush read and NOT proof of swallowed composite writes.
- [x] PostFX slim COMPLETE re-confirmed: step 33 `postfx_finaleffects.cpp` 01:09:57Z (`DrawFinalEffects` `:34-35`), `postfx.cpp` 353 lines at 01:08:00Z, 34 role TUs `build/skygfx.vcxproj:277-310` (+ `postfx.cpp:275`, `postfx_temporal.cpp:276`); deployed ASI **2,837,504 bytes at 01:30Z** after `postfx_wfreceipt.cpp` 01:29:09Z; board rows 63/78 marked done 02:05Z.
- [x] `legacyFaithful` F1-F19 postfx gates landed: `postfx_lf()` predicate `postfx_internal.h:19-33` with one-shot `[LegacyFaithful] postfx gates active`, gates in 20 postfx TUs; board row 71 marked done 02:05Z; per-gate parity receipt under `legacyFaithful=1` still owed.
- [x] Docs landed: `docs/reports/dead-source-inventory.md` (01:14Z, board row 85 done - 167 `.cpp` / 153 ClCompile, 9 unreachable headers, `EDEDPluginAttach` highest-impact dead symbol; `chars_init`/`chars_shutdown` wired, `TreeWind_UploadWindExt` absent), `whiteout-2346-rootcause.md` (01:11Z - white injected at/after the tonemap draw; CA/Grain stage-0 bind, UFB, state leak, bloom creation ranking), `giant-triangle-origin.md` (01:11Z - 06:18 flush is a screen-space Im2D batch `fvf=0x144` 34 quads, `s0(cop=3)=SELECTARG2(DIFFUSE)` ignoring `cloud1`; current tree has `spriteFlushConsensusStage0()` `spriteflush_consensus.cpp:261-330`, called `:420`), `next-run-probe-checklist.md` (01:08Z), `ped-interior-flicker-analysis.md` (01:04Z), `black-foliage-2346-log-analysis.md` (01:08Z), `statecontract-bias-columns-design.md` (01:05Z).
- [x] Shadow bias model default-off re-verified (`main_config.cpp:2348-2350,2530-2531`, forced 0 under `legacyFaithful` `:1013`, `shadows.cpp:1088` gate); R1/R2 run still owed (row 82).
- [ ] RW3.6 deferred-state follow-ups opened as board rows 88-92: 88 shadow state latch/flush under deferred state (`shadowContract.cpp:1983-2072,2108`, `pipeline_state.cpp:376,594`); 89 `pipeline_state` flush ordering vs `[StateCoh] alpha-exit restore!=pin` (`pipeline_state.cpp:1255-1259,1280-1310`, `statecontract.cpp:313-327`); 90 sprite producer attribution (`flush70CF20` 265k/5 s `maxSize=2338px`, `CoronaFlush` `cloud1` `tf`; `spriteFlushShield.cpp:388,633`, `main_lights.cpp:260`, `corona_draw.cpp:427-687`, `coronaShield.cpp:1127`); 91 black sphere probe (`[BldPS]` 1x1 readback `bld_receipts.cpp:300-335`); 92 RW state-defer doc.
- [ ] Open probes still unrun (board rows 10, 24, 27, 29, 64, 65, 69, 70, 72, 73, 74, 75, 76, 79, 80, 82); block-grid bisect sheet (row 73) and the two magic keys (rows 69/72) are now unblocked (all four legacy-sync lanes and slim step 33 landed 01:09-01:11Z).

### Fold-in 2026-12-24 01:15 UTC (board `docs/plans/next-lanes.md` read at 01:05Z: 87 rows, 37 done, 50 open; tree re-grepped 01:15Z)

- [x] Shadow black-mass root-cause fix (`pipeline_state.cpp`, 00:50Z): `PipeL3ShadowInvalidate` clears every L3 shadow slot, bumps the raw-write epoch and emits the bounded `[StateCoh] l3 shadow invalidated` receipt (`src/render/pipeline_state.cpp:129-142`, receipt `:140`); `PipelineState_DropStateBlockCache` calls it (`:357-373`, call `:370`); the world baseline drops the block cache and the L3 shadow (`:1435`); `pipeExitAlphaMode` restores L1/L2, flushes through the RW D3D9 cache, then re-pins the device raw through `pipeL3Set` when the epoch proof is gone or a restored value differs from the enter pin (`:1207-1295`, flush `:1261`, raw pins `:1285-1293`), with the `[StateCoh] alpha-exit restore!=pin` receipt (`:1297`). Anchors: `pipeL3Set` `:376`, `pipeDeviceStateSet` `:594`, `pipeApplyWorldBaseline` `:1420`.
- [x] Shadow legacy-sync entry hook at `0x7113B0` (`[LegacySync]`, `shadowContract.cpp`): `LegacySync_Reconcile` compares the six state legs against the device and repairs rw/drv/L3 with one bounded receipt (`src/render/shadowContract.cpp:2108-2169`, receipt `:2156`); `ShadowLegacySync_hook` (`:2172`, `lf_win()` bypass `:2176-2180`, SEH fault receipt `:2185`) is installed by `ShadowContract_InstallLegacySync` (`:2192`) with the same `83 EC 18 B9 00 AE A9 00` prologue check as the stencil-pass hook (`:2201-2213`), `InjectHook` at `:2226`, verified E9, receipt `hooked at entry via trampoline` `:2237`; called on the contract-off path at `:2463`.
- [x] Sprite consensus device-authority (`spriteflush_consensus.cpp`, 00:50Z): DEVICE is the authority (`:13-32`); the `rw==drv!=dev` case heals both cache legs, never the device (`:101-160`, records `dev authority` at `:149-150`); failed reads seed `0xFFFFFFFF` and never repair an unread leg (`:37-49,187-192,272`); unresolved splits emit bounded `[SfConsensus]` (`:47,339`); re-applied on every flush (`spriteFlushShield.cpp:643`, `spriteFlushReapplyConsensus` `spriteflush_consensus.cpp:342`), outside the 2 s probe throttle and gated by `lf_win()`.
- [x] Whiteout carrier fixes: stage-0 `NULL -> flush -> raster` bind doctrine in `ColourFilter_Modern` (`postfx_colourfilter_modern.cpp:29-33`, called `:70,196`) and its teardown NULL-commit flush (`:659-671`, flush `:671`); `FxFramePass` entry stage-0 NULL-commit flushes (`postfx_fx_passes.cpp:109,125`), raw stage-0 clear on teardown (`:368-372`), `UFB_MarkCameraDirty()` (`:352`); bloom mips cleared to 0 on create with the `[FX] Bloom mips created: cleared N mip(s)` receipt (`postfx_fx_post.cpp:29-68`, called `:114-115`) plus the saturated-input clamp (`:130-131`); GodRays fixed projection (`FxGetSunScreenPos` `postfx_atmos.cpp:368-379`), off-screen guard (`:391-395`), parameter sanitize + hard additive-gain bound `kGrGainMax = 0.25f` (`:397-448`), content-rect UV domain + `sunUV` c0 (`:478-491`), `UFB_MarkCameraDirty()` (`:599`); NaN-safe shader guards in `GodRays.hlsl:31-64,100-125`, `HeightFog.hlsl:26-40,71,76-96,98-100`, `TonemapPass.hlsl:113-123`, `TonemapLUT.hlsl:76-84,393-402` (CSOs rebuilt 00:51-00:54Z, mtimes 00:50:55-00:54:25Z); postfx reset lifecycle in `postfx_reset.cpp` (`PostFX_DeviceResetHook` `:101`, `[RESET] enter` `:104`, `[ResetChurn]` `:113`, `StateContract_ReleaseDeviceBlocks` `:174`, `PipelineState_DropStateBlockCache("device reset")` `:184`, `Reset returned` `:191`, `recreate` `:195`, `exit` `:213`, `EnsureDeviceResetHook` `:219`, early arming `PostFX_ArmDeviceResetHookEarly` `:294-303`, `OnDeviceReset` `:318`); radiosity iteration weights normalised to sum 1 (`postfx_radiosity.cpp:231-247`, `wsum` in `[RadOut]` `:310`); luminance targets cleared at creation - measure 8x8 black, adapt A/B 1x1 0.18 (`postfx_luminance.cpp:156-180`, `EnsureLuminanceTargets` `:182-229`, `[LumAudit]` `:228`, `guardedClearRTAndRestore` `:178`).
- [x] Ped ambient freeze + interior flicker: `GameAmbientThisFrame` is ONE value per game frame (`pipeline_ambient.cpp:222`, freeze `:244-354`, receipt `:639`); the night-only gate is gone (`:200` comment); interior exemption (`:67-74,154-160`); analysis `docs/reports/ped-interior-flicker-analysis.md` (23:52Z, mtime 01:04:36Z); ped side frame-keyed cache (`chars_ambient.cpp:7-12,40-70`, key check `:272-282`, `[PedAmb]` `:353`).
- [x] Ped owner order: shared ped ambient owner (outermost Enter saves the game `pAmbient`, nesting-counted; `chars_ambient.cpp:79-109`, `chars_PedAmbientEnter` `:254`, `[PedAmbient]` `:335`, `Leave` `:377`); clump span Enter/Leave (`main_ped.cpp:509,595`); bounded `[PedOwnerOrder]` open/close/anomaly receipts (`chars_contract.cpp:485-561`, close receipt `:556-561`) ordered against the contract exit; frame-boundary span close + cache invalidation (`chars_render.cpp:168-189`).
- [x] PostFX slim COMPLETE: step 33 `postfx_finaleffects.cpp` landed 01:09:57Z (`DrawFinalEffects` `:34-35`, SMAA `:47`, FXAA `:69`, YCbCr `:84`, overlay `:170`, `UFB_EndWindow` `:180`), registered `build/skygfx.vcxproj:310`; `postfx.cpp` = **353 lines** at 01:08:00Z; 34 role TUs at `build/skygfx.vcxproj:277-310` (36 postfx `.cpp` total incl. `postfx.cpp:275` and `postfx_temporal.cpp:276`); link artifacts 01:10:53-01:11:07Z, deployed ASI 2,836,992 bytes at 01:11:06Z.
- [x] `legacyFaithful` F1-F19 postfx gates LANDED (board row 71 done 2026-12-24 02:05Z): `postfx_lf()` predicate `postfx_internal.h:19-33` (one-shot `[LegacyFaithful] postfx gates active`); gates in 20 postfx TUs (`postfx.cpp` 0 hits). Re-grepped 02:00Z: F2-F6 dispatch (`postfx_colourfilter_dispatch.cpp:42-76`), modern (`postfx_colourfilter_modern.cpp:39`), switch 18 hits (`postfx_colourfilter_switch.cpp:102-521`), F10 (`postfx_temporal.cpp:792-801`), F12 (`postfx_atmos.cpp:318`), F19 (`postfx_pipechain_pass.cpp:54`), finaleffects SMAA/FXAA (`postfx_finaleffects.cpp:47,69`), radiosity body F7/F8 (`postfx_radiosity_body.cpp:48-99`), plus `postfx_fx_passes.cpp`, `postfx_fx_post.cpp`, `postfx_normal.cpp`, `postfx_pipechain.cpp`, `postfx_smaa_pass.cpp`, `postfx_ssao.cpp`, `postfx_ssao_overhaul.cpp`, `postfx_state.cpp`, `postfx_colourfilter.cpp`, `postfx_radiosity.cpp`, `postfx_radiosity_vcs.cpp`, `postfx_wfreceipt.cpp`. Still owed: per-gate parity receipt under `legacyFaithful=1`.
- [x] ModernColorFilter dead-shader guards: `pow(max(color.rgb, 0.0), 1.2)` X3571 guard (`shaders/ps/ModernColorFilterPS.hlsl:20-22`, CSO 01:04:09Z); the shader is loaded (`pipeline_shaders.cpp:422`) but has no draw consumer (decl `skygfx.h:1366`, def `postfx.cpp:45`, variant row `shader_variants.cpp:83`); sibling guards in `GTA_SA_ModernColor.hlsl:48-50,159-162` and `ColorFilter_CrossMix.hlsl:129,138-139,147`.
- [x] TACveh / WallDepth logging cuts: `[TACvehSum]` 5 s summary (`texalpha.cpp:23-26,84`) + set-index hash mix (`:42-51`), per-frame `[TACveh]` budget 6 class / 2 collision + suppression receipt (`vehicle_state.cpp:31-50,78-96`); `[WallDepth]` dedupe - first 8 lines/process + one per distinct descriptor tuple (`seen[64]`) + NODEPTH<->ok transitions, `[WallDepthSum]` 5 s totals, logging-only (`buildingPipe.cpp:984-1035,1049,1120-1175`; calls `:2098,2468,4163`).
- [x] `Renewed120` AV root cause + shutdown AV fix: external `Renewed120.asi` reads `CCutsceneObject` fields past a plain `CObject`, skygfx not in the call chain (`docs/reports/veh-av-renewed-rootcause.md`, 22:02Z); mitigation `CutsceneSkeleton=0`; verification run is board row 79 (OPEN-PROBE). Shutdown AV `0x7F36C2`: `releaseDetailResources` skips `RwTexDictionaryDestroy(detailTxd)` at detach and leaks it to the OS (`src/extras/texdb_detail.cpp:220-235`, receipt `:229`), detach policy `src/core/main.cpp:825-836`, report `docs/reports/shutdown-av-7f36c2.md` (21:56Z).
- [x] Shadow bias model: `shadowBiasModel` parsed/clamped default 0 (`main_config.cpp:2348-2350`), INI write (`:2530-2531,2681,2867`), forced 0 under `legacyFaithful` (`:1013`), field comment (`skygfx.h:1014-1019`); copied to `sc.biasModel` (`shadows.cpp:759`); default-off gate `UpdateDynamicShadowBias` + `[ShadowBias] span=`/`applied` receipts (`shadows.cpp:1072-1076,1191-1196,1212-1216,1242-1246,1306-1311`); hardware DEPTHBIAS/SLOPESCALEDEPTHBIAS save/apply/restore in the contract spans (`shadowContract.cpp:239-315`); audit `docs/reports/shadow-bias-model.md` (21:55Z); R1/R2 run still owed (board row 82, runsheet `docs/reports/shadow-contract-ab-runsheet.md` 22:35Z).
- [x] Interop docs: `docs/reports/interop-contracts.md` (21:33Z) - single-writer contract for cross-module shared surfaces (three-layer doctrine, `pipeL3Set` the only L3 writer). The earlier in-code comment citations (`statecontract.h:159`, `buildingPipe.cpp:86`, `vehiclePipe.cpp:195`) do not grep in the 01:15Z tree - stale; the report's own anchors re-verified: `pipeline_state.cpp:376` (`pipeL3Set`), `:594` (`pipeDeviceStateSet`), `:1420` (`pipeApplyWorldBaseline`).
- [ ] NOT YET VERIFIED IN GAME (need a user run): the final user run on the 01:11Z build is pending; block-grid / magenta palms+strips / yellow mission-marker verification still unrun (class C/G/H rows 15, 55-58, 64-66, 73; runsheets `docs/reports/blockgrid-bisect-runsheet.md`, `docs/reports/next-run-probe-checklist.md`); open-probe rows at 01:05Z: 10, 24, 27, 29, 64, 65, 69, 70, 72, 73, 74, 75, 76, 79, 80, 82.
- [ ] Open by design: `depthPrepassEnable` default 0 and `depthhook` inert stub (`depthhook.cpp:30,47,58,66`; `main.cpp:51`; `skygfx.h:433-436`) - depth-dependent features stay deferred indefinitely (§2b).

### Fold-in 2026-12-23 22:35 UTC (board `docs/plans/next-lanes.md`: 87 rows, 29 done, 58 open)

- [x] Shutdown AV `eip=0x7F36C2` root cause + FIX: `RwTexDictionaryDestroy` (`0x7F36A0`) on our `detailTxd` at detach (`docs/reports/shutdown-av-7f36c2.md`, 21:56Z); `releaseDetailResources` now skips the destroy and leaks `detailTxd` to the OS with the `[TexdbDetail] shutdown skip destroy ... detailTxd=%p` receipt (`src/extras/texdb_detail.cpp:14-15,220-235`), detach-policy comment updated (`src/core/main.cpp:825-836`); board row 2 done.
- [x] VEH AV READ `eip=5B94D41D fault=0x23` root cause: external `Renewed120.asi` bug, skygfx not in the call chain (`docs/reports/veh-av-renewed-rootcause.md`, 22:02Z) - `Renewed120.asi+0xD41D` reads `CCutsceneObject`-only `+0x17C`/`+0x180` past a plain `CObject` (pool stride `0x19C` vs `sizeof(CObject) 0x17C`), gated by `Renewed120.ini` `CutsceneSkeleton=1`; mitigation `CutsceneSkeleton=0`; board rows 1/5 done, verification run is board row 79.
- [x] `[BldBlack]` verdict + `[BldBlackSum]`: taxonomy `material-zero/no-texture/ambient-zero/black-tex/unknown` (`src/render/bld_receipts.cpp:814-882`), `why=` is the fired test or the verdict, one per-pipe counter bump per logged line (`:1111-1127`), per-pipe summary (`:894-940`), PBR line `src/render/buildingPipe.cpp:3896`; board row 41 done.
- [x] `[TexDbMiss]` bounded receipt: `bldTexDbMissReceipt` prints `site= tex= ctx= -> fallback=` once per distinct `(site, ctx, name)` (cap 32 + 1/5 s overflow) on the `ps2/xbox/sphere/pbr` paths (`src/render/buildingPipe.cpp:382-460`, calls `:1856,2295,2487,3725`); fallback named is the existing `faketexinfo`/`white`/`skip-draw`, no new neutral texture; board row 34 done.
- [x] `ivGradeMask=0` semantics: `ResolveIvGradeMask` returns `raw & IVG_ALL` so 0 clears every bit (`src/render/postfx_ivgrade_draw.cpp:75-77`; re-grepped 01:15Z) and `DrawIVGrade` early-outs before PS/copy/state when no live stage bit is set (`:200-202`); `DrawIVGrade` also now has the camera End/Begin inside `__try/__finally` (`:282-300`) with begin-failure and frame-copy-create-failure receipts (`:298`,`:257`); board rows 35 done, 7 annotated.
- [x] Shadow contract: enter gate fixed (`ShadowContract_SessionEnabled` honours explicit `shadowContractEnable=1` even when `shadowMode` stays LEGACY, `src/render/shadowContract.cpp:403-420`, definition `:419`; board row 11 done); static pass hooked at entry `0x708300` (`ShadowContract_InstallStaticPass`, `:2266`, call `:2556`, entry-hook receipt `:2305`, install receipt `:2570`; board row 12 done); `Shadows_DecalOpacity` wired through `ShadowContract_CompositeDecalColor` (`:1126-1145`, call `:1277`, `[DecalOpacity]` `:1143`; board row 13 done). Line numbers re-grepped 01:15Z after the legacy-sync insertion shifted the file (old `:296-312/:405-420/:1666-1700/:1958/:1972-1976/:1001-1026/:1152/:1018` were stale).
- [x] Sun shafts exposure config-driven: `config->godRaysExposure` with `kSunShaftsExposureDefault = 0.0034f` (`src/render/postfx_fx_passes.cpp:403-461`, `DrawSunShafts` `:403`, exposure sanitize `:419-425`, `[FX] SunShafts armed+drawn` `:461`; `src/render/postfx_newfx.cpp:197-198`; the earlier `postfx_fx_passes.cpp:276-335` citation was stale); board row 30 done.
- [x] `interop-contracts.md` landed (row 77, 21:33Z): shared-surface single-writer note plus 3 comment-only drift notes (`statecontract.h:159`, `buildingPipe.cpp:86`, `vehiclePipe.cpp:195`).
- [x] PostFX slim steps 16-29 landed: `postfx_colourfilter_modern.cpp` ... `postfx_pipechain.cpp` (registered `build/skygfx.vcxproj:277-305`), `postfx_pipechain_pass.cpp` on disk 22:31Z (not yet registered); `postfx.cpp` = **1,778 lines** at 22:31Z (was 7,169 at 21:27Z); deployed ASI 2,784,256 bytes (22:28Z).
- [x] PostFX slim remaining steps 30-33 (board rows 63/78): **DONE 2026-12-24 01:09:57Z** - `postfx_atmos.cpp` (`:307`), `postfx_reset.cpp` (`:308`), `postfx_colourfilter_switch.cpp` (`:309`) and `postfx_finaleffects.cpp` (`:310`) all landed and registered; `postfx.cpp` = 353 lines at 01:08:00Z (see §1 row and the 01:15 fold-in).
- [x] `legacyFaithful` F1-F19 gates: **LANDED 2026-12-24 02:05Z** - `postfx_lf()` `postfx_internal.h:19-33`; gates in 20 postfx TUs; `postfx.cpp` 0 hits (see the 02:05 fold-in and board row 71).
- [x] Shadow bias model: audit `docs/reports/shadow-bias-model.md` (21:55Z) landed and the implementation landed (`shadowBiasModel` default 0, `[ShadowBias]` receipts, hardware DEPTHBIAS/SLOPESCALEDEPTHBIAS in the contract spans; see the 01:15 fold-in). The R1/R2 run is still owed (board row 82).
- [ ] `[WhiteFrame]` real tonemap-input histogram landed: `FxPostWfTonemapInputSample` (`src/render/postfx_wfreceipt.cpp:156`) called pre-draw (`src/render/postfx_colourfilter_modern.cpp:630`), exit receipt prints `in p99/mean/clip` + `inValid=` + `bloomMipsCreated=` + `bloomMipMax=` (`postfx_wfreceipt.cpp:240-263`, dbglog `:261`; the earlier `:186`/`:592` citations were stale), cadence key fixed to the per-call counter (`src/render/postfx_receipts.cpp:442-466`, `FxWhiteFrameDue` `:449`, cadence `:464`); `[WfStage]` per-stage samples landed (`postfx_wfreceipt.cpp:164-303`, sites `postfx_colourfilter_switch.cpp:354-532`, `postfx_colourfilter_modern.cpp:156,638`). The whiteout root-cause report `docs/reports/whiteout-2346-rootcause.md` (01:11Z) ranks CA/Grain stage-0 bind > UFB desync > state leak > bloom creation; the white capture run is board row 80 (open).
- [ ] Open probes still unrun (board rows 10, 24, 27, 29, 64, 65, 69, 70, 72, 73, 74, 75, 76, 79-82); `[CMP2]`/`[ShadowDark]` current tree lines re-grepped 01:15Z: `[CMP2]` block `shadowContract.cpp:1560-1811` (receipt `:1724`, install `:1739`, contract-off call `:2462`) and `[ShadowDark]` `:823-910` (receipt `:903`).
- [x] Lanes in flight at 22:35Z that have now landed: `ragdoll_death`, `texalpha`, menu cleanup (`src/core/menu_*.cpp`), next-run probe checklist doc, F1-F19 placement map doc, SSAO shaders (`shaders/ps/SSAO*.hlsl*`, board row 84 done). Still open: body-alpha classification (`vehiclePipe.cpp` unchanged as of 01:15Z), `bld_material.cpp` unchanged since 20:39Z.

### Fold-in 2026-12-23 21:10 UTC (board `docs/plans/next-lanes.md`: 78 rows, 14 done, 64 open at 21:05Z)

- [x] shadow module M2 migrated to `shadows.cpp`: legacy fix install now lives behind `Shadows_InstallLegacyFixes()` (`src/render/shadows.cpp:14-17,1125`, decl `shadows.h:183`, called from the startup path at `src/core/main_hooks.cpp:528`); next-lanes row 38 marked done. M3 contract absorption still open in `shadows-master.md` (kept).
- [x] `sunShadow` M1 wired: module built (`sunShadow.h`/`sunShadow.cpp` in `build/skygfx.vcxproj`), config key `sunShadowEnable` parsed/clamped at `src/core/main_config.cpp:2195-2197` and saved at `:3204`; caster in `src/render/buildingPipe.cpp:4011-4025`; composite at `src/render/postfx.cpp:3535`; device-reset release at `postfx.cpp:4128`; bounded skip receipts `SunShadow_LogSkip` (`src/render/sunShadow.cpp:137`, call sites `:542-553,714-718`); interior gate `SunShadow_InInterior` on `CGame::currArea` (`sunShadow.cpp:154-156`, used `:542`/`:714`). Default INI stays `0`.
- [ ] `sunShadow` enable A/B still open (next-lanes rows 69/72): no run has shown `sunShadowEnable=1` active; procedure and receipts in `docs/reports/sunshadow-enable-runsheet.md` (needs `depthPrepassEnable=1` in both arms for `g_ssaoDepthTex`).
- [x] PostFX slim steps 1-12 landed as 12 role TUs: `postfx_receipts`, `postfx_state`, `postfx_guard`, `postfx_utils`, `postfx_colorcycle`, `postfx_frontbuffer`, `postfx_luminance`, `postfx_ivgrade`, `postfx_newfx`, `postfx_fx_helpers`, `postfx_wfreceipt`, `postfx_radiosity_vcs` (`build/skygfx.vcxproj:141-142,277-288`; `postfx.cpp:7` includes `postfx_internal.h`). `src/render/postfx.cpp` = **8,524 lines** at 21:04Z (was 11,445 at 16:36Z, 9,007 at 20:59Z).
- [ ] PostFX slim remaining steps (next-lanes rows 63/78): next move is the radiosity split `postfx_radiosity.cpp` (plan §3 row 12), then `postfx_radiosity_body.cpp` (row 13) through `postfx_finaleffects.cpp` (row 33) per `docs/reports/postfx-slim-plan.md:103-125`; `postfx.cpp` stays serialized.
- [x] `legacyFaithful` master mode: field `config->legacyFaithful` (`src/skygfx.h:1011`), INI read at `src/core/main_config.cpp:2199-2206`, in-memory override block `applyLegacyFaithfulOverrides` (`src/core/main_config.cpp:956-1017`, called `:2671`); gates landed in ped/chars, buildings, vehicle, windows/shadows/state shields, water and temporal (185 `legacyFaithful`/`lf()` hits across 34 `src/` files; e.g. `buildingPipe.cpp` 49, `vehiclePipe.cpp` 11, `waterPipe.cpp` 7, `chars.h:11`) plus the temporal F10 body gate (`src/render/postfx_temporal.cpp:725`). Default stays `0`.
- [x] `legacyFaithful` postfx F1-F19 gates (next-lanes rows 70/71): **LANDED 2026-12-24 02:05Z** in the post-slim TUs (row 71 done) - `postfx_lf()` predicate `postfx_internal.h:19-33`, gates in 20 postfx TUs including F19 `postfx_pipechain_pass.cpp:54`, F12 `postfx_atmos.cpp:318`, F7/F8 `postfx_radiosity_body.cpp:48-99`; post-slim `postfx.cpp` has 0 `legacyFaithful` hits (it holds only residue: 353 lines). Per-gate runtime parity receipt still owed. Design `docs/reports/postfx-legacy-gates-design.md`; placements `docs/reports/legacy-faithful-f1-f19-placements.md`.
- [x] Logging volume reduction landed (-66% lines): PERF-scope lines are parse-and-dropped when the profiler is off and the PERF ring is gated (`src/core/diagnostics.cpp:430-448`), one-shot `[LogVol]` receipt (`diagnostics.cpp:418,478-509`), `[SEQ]` stream is memory-only (`diagnostics.cpp:180,403`).
- [x] `[CMP2]` composite probe landed in `shadowContract.cpp` on the `shadowContractEnable=0` path: bounded full-draw read of blend/src/dst/zen/zw/zf/stencil/sref/smask/op with a 16-draw budget (`src/render/shadowContract.cpp:1578-1585`, read-only install `:1838-1845`).
- [ ] Read `[CMP2]`/`[ShadowDark]` from a user run (next-lanes rows 24/75): probe landed; no run has been read yet.
- [x] State profiles `SC_StencilEnable` phantom-slot fix landed: index 14 is the `SC_BASE_COUNT` hole, `SC_StencilEnable`..`SC_ShadeMode` sit at their enum indices 15..28 (`src/render/statecontract.cpp:79-101,134-135`; `src/render/state_profiles.cpp:157-179`).

## 4. Architecture / aspirational (from design docs)

- **64-bit transition** (`docs/obsidian-vault/Architecture/32_to_64_Bit_Transition_Reference.md`, 16 steps): **DEFERRED** by user decision 2026-12-20. Do not schedule.
- **Crysis 1 parity goals (15)** mapped into `docs/plans/backlog-100.md` §I as C1-C15 (HDR, cascaded shadows, 4+ lights, water waves/foam, wind trees, terrain blend, motion blur, camera DOF, bloom, sun rays, Medium-settings parity, 30+ FPS, artifact-free, INI-toggleable). Active, tracked in the backlog.
- `memory-bank/.cache/knowledge-timeline.md`: learning timeline (graphics theory, RW internals) — not a work queue.
- GTA SA Design Document / Key Addresses / PS2 / Xbox / RenderWare reference docs: knowledge base, no action items.

## 5. Backlog-100 `[S][NEXT]` mechanical items (19 listed; 16 DONE 2026-12-20, 3 NEXT)

DONE 2026-12-20 (verified in tree): 1 HairEnhance.hlsl:48 · 2 PBR_Lighting.hlsl:60-61 · 3 PBR_Lighting.hlsl:77 · 4 buildingPipePS.hlsl:126 · 5 normMapBuildingPS.hlsl:40 · 6 buildingPipePS.hlsl:132 + normMapBuildingPS:46 · 7 SSAO_ps20.hlsl:85 · 8 SSAO_ps20:97 / SSAO:152 / SSAO_VertexDepth:94 · 9 SkinSSS.hlsl:63-83,100 · 10 CarPaint_Reflections.hlsl:118,126 · 23 envMapSize clamp (main.cpp:3313-3314) · 32 specCarFxVS c36 collision (vehiclePipe.cpp:30-35, REG_eyeSpec=44) · 33 RwMatrixInvert identity fallback (vehiclePipe.cpp:295-300 etc.) · 34 env UV guards (vehiclePipe.cpp:343-344,436-437) · 50 dbglog_throttle race + overread (skygfx.h:108-152, diagnostics.cpp:136) · 66 s3 IBL gate c46.y (vehiclePipe.cpp:2692,2982).

NEXT (3): 24 radiosityFilterPasses clamp [0,6] (no clamp in src/; needs postfx owner) · 36 texdb.txt malformed quote + hasdetail clamp (recon L74) · 87 xboxBuildingVS c36/c37 - DONE 2026-12-20 (buildingPipe.cpp:1265-1266).
New NEXT 2026-12-20: glass IBL sky mix not ported (no s3/c28 in glass branch, vehiclePipe.cpp:2469-2470) · terrain splat has no live consumer (terrainSplatPS never assigned, buildingPipe.cpp:26/793) · Water Gerstner shape constants hardcoded (Water_VS.hlsl:92-96; waterWave*/c11 plumbing already exists).

## 5b. Residuals from completed backport waves

- L65 correction: `PipeChain_ConsumerReady` gate call sites are `buildingPipe.cpp` and `vehiclePipe.cpp` only (the two `if(PipeChain_ConsumerReady() && PipeChain_ClassifyBegin(...))` blocks; definition `postfx.cpp:7285`). The earlier 1932/3156 figures were stale; L65 verified 1990/3181, and lines drift with edits (current tree: buildingPipe.cpp:2058, vehiclePipe.cpp:3447). The state shield is semantically `if(stateShield){...}` (declared `bool stateShield = true;`, buildingPipe.cpp:2132, vehiclePipe.cpp:3690) - not literally unbraced code.
- W6 Diagnostics: add `ForwardPlus_DrawClusterDebug();` call in postfx.cpp; redirect `dbglog_throttle` in skygfx.h for TUs that don't include diagnostics.h; wire profiler readout (PfSnapshotNames/PfFrameInfo/PfFrameHistory/PfBindSnapshot/PfNotesSnapshot/PfResetStats) into debugmenu_ui.cpp (currently stubbed); noiseDetail: buildingPipe/shader half + regenerate noise tile on toggle.
- W2 PostFX: passes wired but inert until the FX shader packs (.cso/HLSL) land.
- L10 shader notes: `shaders/unifiedPipe.hlsl` fails standalone FXC (`include/colorSpace.hlsl(74): error X3004 undeclared identifier 'c43'`) - pre-existing, file not in the build list. `vs/neoVehiclePass1VS/2VS` CSOs collide with `vehiclePipeVS.hlsl` multi-entry (`main_neoPass1/2`) output names; the multi-entry pass runs later and overwrites them - **fixed 2026-12-24 by Q59** (`docs/reports/q59-cso-collision.md`: multi-entry wins via `reserved_cso`, single-entry colliding rows skipped with a `NOTE:`, duplicate-output `RuntimeError` guard, `--shaders` 96 unique CSOs / 0 duplicate / 0 failed, `--check-shaders` 113/0).
- L39 glass parity: **DONE 2026-12-23 21:30Z** (board row 20) - s3/c28 read+bound in the glass branch (`vehicle_glass.cpp:330-361,480`; sky-only c28 fallback comment `:253-258`); glass blend restore also DONE (row 19, `vehiclePipe.cpp:2405-2406,2529-2534`, `vehicle_glass.cpp:707,759,784,823`). Original note kept for history: IBL sky mix not ported to glass; `Glass_Vehicle.hlsl` read only s0/s1 plus c0, c1, c22, c23 and c25-c27.
- L45 camRasterRepair: config plumbing only as of 2026-12-20 - `main.cpp:3810-3812` parse/clamp, `main.cpp:4592` save, `debugmenu_ui.cpp:1331` toggle, `skygfx.h:836` field; `grep -rn camRasterRepair src/` and `git diff src/core/main.cpp` show no consumer in the render path, so the adoption cache is not wired yet.
- L36 Gerstner waves: base wavelengths (34 m / 17 m), angular rates (1.05/1.60) and amplitude ratios (0.16/0.07) remain compile-time constants in `Water_VS.hlsl:90-97`; only height/scale/speed are driven from Config via VS c11 (`waterPipe.cpp:1196-1205`, fields `skygfx.h:582-584`). `Water_Parallax.hlsl` already consumes the VS `waveNormal` (TEXCOORD6) in all three style paths (`:745`, `:947`, `:1138`). The working tree reverses the previous "water plane geometry is NEVER displaced" contract (HEAD `Water_VS.hlsl` header) with amplitude 0 as the opt-in default - the owner must resolve that doc conflict.
- L64 SMAA bounded-retry cap: listed in the L64 fix list but still unapplied in the tree.
- L66 deployment: the deployed ASI is stale vs the working tree - redeploy needed once builds settle. Tree 2026-12-24 01:15Z: deployed `E:\games\gtasa_skygfx_plus\skygfx.asi` = 2,836,992 bytes at 01:11:06Z, built after step 33 (`postfx_finaleffects.cpp` 01:09:57Z; link artifacts 01:10:53-01:11:07Z); any edit after 01:10:53Z is not in it. Update 02:05Z: deployed = **2,837,504 bytes at 01:30Z** (built after `postfx_wfreceipt.cpp` 01:29:09Z; link 01:30:20Z) - the 2026-12-24 01:52-01:56 run is on that build. Update 09:36Z: deployed = **2,934,784 bytes at 2026-12-24 09:33:56 UTC** (stat; second leak-audit wave 07:37-09:34Z; trail 2,926,080 @09:31:56Z; wave still writing at 09:34Z - re-stat owed). Update 09:52Z (final): deployed = **2,948,608 bytes at 2026-12-24 09:51:42 UTC** (Q65 DONE: `python tools/fast_build.py --fastest` exit 0, 96 unique CSOs 0 failed; artifact stat + 18 key strings re-verified; trail 2,934,784 @09:33:56Z -> 2,948,608 @09:51:42Z; `E:` free 3245 MB). Update 07:15Z: deployed = **2,894,336 bytes at 2026-12-24 07:14:53 UTC** (stat; after the overnight queue wave + follow-up hardening + 07:00 `buildingPipe.cpp` L3 pin + 07:13-07:14 `vehicle_state.cpp`/`texalpha.cpp` TACveh v2; clean `--fastest` confirmation is Q65, board row 99). (Earlier dumps: 2,784,256 bytes 22:28Z; 2,825,728 bytes 01:01Z; 2,827,776 bytes 01:05:07Z; 2,860,544 bytes 05:44Z; 2,889,728 bytes 06:54:35Z; 2,891,776 bytes 06:59:14Z; 2,893,312 / 2,893,824 bytes 07:00Z.)
- FXAA3: `IDR_FXAA3` / `FXAA3.cso` not yet embedded in `resources/resource.h` / `resource.rc`.
- W5-L2 cloud hygiene (PARTIAL): stage-0 texture capture and the unconditional Z-test/Z-func save landed (`main.cpp:2345`, `:2385-2402`); the blend/write values are captured (`main.cpp:2404-2416`) but never restored, and the Z restore is still gated on `cloudZFix` (`main.cpp:2509`) instead of unconditional. Remaining: blend/write restore + unconditional Z restore.
- TreeAlpha PS wiring pending: config plumbing only - `main.cpp:3938-3940` parse/clamp, `:4681` save, `debugmenu_ui.cpp:1026` TreeAlpha_SetProfile. `pipelinecommon.cpp:989` loads IDR_TREEALPHAPS into its static `treeAlphaPS` but the getter (`:822-825`) has no callers, and `treeWind.cpp:31`'s separate global `treeAlphaPS` is never assigned, so `TreeAlpha_Active` (`treeWind.cpp:65`) and `TreeAlpha_Upload` (`:197`) always early-return; no tree-pass binding exists in `buildingPipe.cpp` (lines reported by L51, re-verified in tree 2026-12-20).
  - UPDATE 2026-12-20 (F23): the "no callers / no tree-pass binding" part is now stale. `GetTreeAlphaPS()` is called from `buildingPipe.cpp:1037` (PS2/GTAIV building callback binds the TreeAlpha PS per mesh when `TreeAlpha_Active(atomic)` and no IV shader is bound), with the FFP alpharef applied at `:933` (`TreeAlpha_ApplyAlphaRef`) and restored at `:1168` (`TreeAlpha_RestoreAlphaRef`). The original text above is kept for history.
- mirrorPass phase 2 pending: `mirrorPass.cpp` is phase 1 only - module structure with the composite entry available, no hook install (`:396`, `:413-419`); the wiring and hook body are phase 2 (`:423-432`, "WIRING (phase 2)").
- spriteFlushShield hooks pending: phase 1 has no hooks - nothing calls the capture/close code yet (`spriteFlushShield.cpp:38`). The two caller hooks (SpriteFlushIndexedDraw 0x70CF20, PostFxFlush 0x701FE9) are documented at `:20-27`.
- texdb ranked fixes dispatched: backlog-100 item 36 family (malformed quote + hasdetail clamp, recon L74; Lane D in `backlog-100.md:128`). Tree 2026-12-20 already shows the unclosed-quote skip and hasdetail clamp at `extras/texdb.cpp:63-66,85-89` - not yet credited in this index; verify which lane landed them and commit.
- vcxproj: the lane report said the 6 new TUs (statecontract, spriteFlushShield, mirrorPass, treeWind, motion_fx, particles_gpu) were missing from the project. Tree check 2026-12-20: the working-tree `build/skygfx.vcxproj` (modified, uncommitted) lists all six under ClCompile at `:165-170` and their headers at `:145-150` - confirm the regenerated project is kept/committed.
- W5-L2 cloud hygiene (DONE 2026-12-20): blend/write restore now replays through `pipeDeviceStateSet` (`main.cpp:2544-2567`) and the Z restore is unconditional (`main.cpp:2537-2543`). This supersedes the PARTIAL entry above.
- Resource ID range map (2026-12-20, `resources/resource.h`): 100-109 grass/utility · 110-119 GTAIV · 120-139 SMAA/SSAO · 140-159 PostFX · 160-179 grading · 200-210 PBR/modern (+240 rubber modern) · 211-219 vehicle legacy · 220-221 GTAIV vehicle/building · 222-239 building legacy + PBR (238/239 building PBR) · 241-242 water style variants · 243-246 restored legacy shaders · 250-251 atmospheric · 252 velocity reconstruct · 253-254 tonemap · 255 cloudsSkyPS RESERVED-ONLY (no CSO; needs a fast_build multi_entry row) · 256 cloudsPS · 257 TreeAlphaPS embedded (cso/TreeAlpha.cso, 696 bytes; `resource.rc:114`) · 260-264 AA/lens slot (FXAA3 260, 261/262 grain/CA fallback, 263-264 reserved) · 265+ DOF/bloom block · 277 Mirror_Composite reserved (no CSO, no RC entry - mirrorPass bails to the vanilla blit).
- TreeAlpha PS wiring (M5, 2026-12-20): `treeAlphaPS` was doubly defined. `pipelinecommon.cpp:990` loads IDR_TREEALPHAPS into the handle owned by `treeWind.cpp:31` (extern decl `pipelinecommon.cpp:17`). Unify lane dispatched. The debug-menu stub was replaced by `extern void TreeAlpha_SetProfile(int fx);` (`debugmenu_ui.cpp:31`, call `:1026`).
- envmap reset-generation invalidation (M9, 2026-12-20): `envmap.cpp` tracks an env-raster generation (`:32-44`) and rejects cached identity/size on a reset (`:103`, `:114`, `:145-147`). Addresses backlog item 80.
- Modules landed 2026-12-20: `statecontract` (L50) and `coronaShield` (L35) - both ship with no callers yet (see the `statecontract.h` header note); `mirrorPass` phase 1 (L54), `spriteFlushShield` phase 1 (L44/L49), `treeWind` + `motion_fx` (L51).
- coronaShield build listing: `build/skygfx.vcxproj` lists the six other new TUs (`:165-170`) but not `coronaShield.cpp/h` (grep 2026-12-20) - confirm whether it compiles via another path.

## 5c. Structural integrity findings (2026-12-20 audit wave, ranked)

- **SI6 resource ownership**: SMAA + SSAO-overhaul teardown double-free their rasters on every Reset (texture owns raster - destroy the texture only); shader-latch Release leaks; velocity HRESULT unchecked; aoRT ref leak on SEH path; radiosity static stale → double free. (The `OnIntzRecreated` INTZ-leak item is DEFERRED INDEFINITELY with the depth hook - removed 2026-12-20.)
- **SI8 hook sites**: transparency.cpp uses module-relative 0x153213/0x333F10 as absolute VAs (never works); moon-mask gate before INI load; corona install before the wrapper it verifies; 0x5D7F40 double-hook; 0x5DA610 full replace orphans mid-body patches; ~60 sites unverified; 0x44E82E/0x44ECEE double-hooked with SilentPatch.
- **ST4 decl/def drift**: s_spriteForceValid split-brain (static shadows extern); TreeWind_UploadWindExt never called; Transparency_InstallHooks never called; WindTabel undefined extern; ModeManager half-module.
- **ST3 init order**: moon-mask gate, corona install order, UG event path skipping weather/ragdoll/normalmap, Reset coverage window, shader lifetime latch.
- **SI2 config drift**: sun* zero-init multipliers blacken the sun; preset dual-pass clobbered; vision/filter keys don't round-trip.
- **AN6 core/rw**: texdb plugin offset used before attach (sev 5); normalmap late attach; version check warns only.
- **ST1 build graph**: 55 globbed vs 49 listed sources; vcxproj filters stale; EDEDPluginAttach never called.

## 6. Doc hygiene log

- 2026-12-26 (docs dedupe index, 00:24 UTC): `docs/reports/docs-dedupe-index.md` written — canonical-doc map per topic, 20 overlap clusters, 23 stale/false-claim highlights, 12-doc reading order, latest-fixes receipt-grep cross-reference, cleanup suggestions (no docs deleted; snapshot ASI 2,756,608 B @ 00:05:10 UTC). No code changed.
- 2026-12-25 (docs fold, ~19:25 UTC — V12 native-menu V-wave closeout): `docs/reports/native-menu-v12-closeout.md` written from V1–V9-fix/V11 reports and the race/world reports; artifact re-verified by stat/sha256/tasklist/binary grep (3,193,344 B @ 19:17:33 UTC, sha256 `2d6a5b29…e41e0d`); V1–V12 ledger, frozen contracts, rollback pointers, residual gaps and next-test pointer recorded; `docs/MASTER-TODO.md` header refreshed, §1 rows for the V-wave restyle + MCLA-SA race/world lanes added, §3 fold-in 2026-12-25 ~19:25 UTC added, §8 D49 added; `docs/plans/next-lanes.md` state block + wave log appended. No code changed; no numbered board rows changed.
- 2026-12-25 (docs fold, ~17:02 UTC — A20 native-menu execution report): 19 lane reports `docs/reports/native-menu-a{1..19}-*.md` collated into `docs/reports/native-menu-execution-report.md` (agent ledger + ASI bytes, 29-section page table, receipt grep checklist, user test script, gap-closure table, ch 97 DoD split into PASS-static vs UNVERIFIED-runtime, residuals, rollback). Header refreshed; §1 row "Native settings menu perfection plan (Part C)" added; §3 fold-in 2026-12-25 ~17:02 UTC added; §8 D48 added. Discrepancies recorded: registry rows 361/316 unique keys by static parse vs 363/318 in plan/parity (A11 quoted 363), A19 summary 129 rows/393 entries vs its own table 121/164, GTA IV 22 rows (not 24), A16 title `SKYGFX PLUS` replaces `SkyGFX+` on screen 27 row 7 and in crumbs. Not done here (outside A20 write scope): page-map/history-map/parity/polish rewrites (ch 99 items 4–6) and the assembled `part-c` ch 92/97 text updates.
- 2026-12-24 (docs fold, 09:52 UTC, final): late overnight landings folded from `docs/reports/q30-building-pbr-guard.md` (09:50Z), `docs/reports/q43-eded-wind.md` (09:51Z), `docs/reports/q59-cso-collision.md` (06:57Z) and `docs/reports/overnight-run-report.md` §8: header re-dated; new §3 "Fold-in 2026-12-24 09:52 UTC" records Q14/Q24/Q26/Q30/Q41/Q43/Q65 closed with file:line, the hardening-suite count (22 leak-audit + 3 hardening + water-const = 26), the final build evidence (2,948,608 bytes @ 09:51:42Z, 96 unique CSOs 0 failed, 465 git entries) and the residual-by-file table pointer; §1 `legacyFaithful` and PostFX slim rows + §5b L66 re-dated to the final build; §8 D47 added. Board `docs/plans/next-lanes.md`: new "State @ 2026-12-24 09:52 UTC (final reconciliation)" block, wave log `09:36-09:57 UTC`, rows 96/97/98 marked done, row 99 partial (Q65 done, probes unrun); totals 99 rows / 46 done / 53 open. `overnight-run-report.md` §8 appended (late landings, build evidence, suite count, MP1-MP14-only remainder, residuals by file). Caveats recorded: `morning-probe-checklist.md` 06:55Z tree-state table and `overnight-queue.md` `[ ]` status cells are stale for Q24/Q26/Q30/Q43 (outside this lane's write scope); no runtime leak/refcount observation exists for any hardening fix. No code changed by this docs lane.
- 2026-12-24 (docs fold, 09:36 UTC): second leak-audit wave folded from `docs/reports/hardening-building-group.md` (07:41Z) and the 11 audit reports `leak-audit-{forwardplus,pipeline-shaders-lights,core-hooks,postfx-colour-iv,postfx-smaa-luma-ibl,extras-entities,postfx-pipe-atmos-temporal,postfx-rad-ssao,postfx-receipts,vehicle-render,neo}.md` (07:38-09:34Z): header re-dated; new §3 "Fold-in 2026-12-24 09:36 UTC" block records Q20/Q25/Q27/Q31 closed + building-group hardening + the 11 audits; §1 PostFX slim deployment and §5b L66 re-dated to 2,934,784 bytes at 09:33:56Z; §8 D46 added (covers both the 07:15 and 09:36 passes). Board `docs/plans/next-lanes.md`: new "State @ 2026-12-24 09:36 UTC" block, wave log `07:37-09:36 UTC`, row 91 done (Q31), rows 96/97/98/99 annotated; totals 99 rows / 43 done / 56 open. Caveat recorded: the wave was still writing at 09:34Z - re-stat/re-fold owed if more edits land. No code changed by this docs lane.
- 2026-12-24 (docs fold, 07:15 UTC): overnight queue wave (Q01-Q66, `docs/plans/overnight-queue.md`) folded from `docs/reports/overnight-run-report.md` (Q61 06:56Z) and `docs/reports/morning-probe-checklist.md` (Q62 06:57Z): header refreshed; §1 PostFX slim deployment re-dated to 2,894,336 bytes at 07:14:53Z, `legacyFaithful` row adds Q40 reverify + Q41 zeroing, new row for statecontract bias columns Q50-Q53 DONE; §3 new "Fold-in 2026-12-24 07:15 UTC" block records Q01-Q23/Q28-Q66 landed items (IV audit fixes, PedAmbient/TreeAlpha log budgets, log-flood cuts, crash/logging hardening, state/contract Q33/Q35-Q37/Q39/Q50-Q53, dead-source/dead-TU disposition, Q59 CSO collision fix, Q29/Q66 shader proofs, ten leak audits, follow-up hardening `leak-audit-chars.md`/`water-const-reuse-fix.md`/`hardening-particles-gpu.md`/`hardening-postfx-fx-passes.md`, magenta-wall L3 blend pin `buildingPipe.cpp:948-963`, TACveh/PBRConst flood cut v2 `vehicle_state.cpp:31-136,792-808`/`texalpha.cpp:23-94`, ground-shadow analysis `run-0608-shadow-analysis.md`), the open queue rows (Q14, Q20 partial, Q24-Q27, Q30-Q31, Q41, Q43, Q65), the morning probes MP1-MP14 unrun, and the residual leak-audit risks; §5b L10 CSO collision marked fixed by Q59 and L66 deployment re-dated; §8 D46 added. Board `docs/plans/next-lanes.md` at 07:15Z: 99 rows, 42 done, 57 open (row 92 done via Q42, rows 93-99 appended). No code changed by this docs lane.
- 2026-12-24 (docs fold, 05:45 UTC): IV rework Waves 1-6 landed (plan `docs/reports/iv-mode-rework-plan.md` executed, `docs/plans/iv-mode-modular.md` marked SUPERSEDED). `docs/INI Configuration.md` and `docs/Backwards Compatibility.md` de-document `ivMode` as live: `ivGradeEnable` is the key, `ivMode` is a legacy migration alias (`main_config.cpp:1719-1726`, new key wins), `[GTAIV] ivBuilding/ivVehicle/ivColorFilter/ivTone` are load-time aliases normalised to `-1` (`[IVMigrate]`), `[GTAIV] ivWater/ivShadows/ivPeds/ivWeather` and `ivSaturation/ivCurves` are dead stored keys (`[IVDeadKey]`), GTA IV is an ordinary preset row (`IV Xbox 360`/`IV PC`), `pipeline=GTAIV` sets `colorFilter=GTAIV`. §3 fold-in 05:45 UTC records the rework plus tree speckle/foliage bind, motion blur fix, cyan trim demotion, night cloud band fix, IV crash stack-overflow fix, and the next-run verification list; §8 D45 added. No code changed.

- 2026-12-20: TODO.md header de-staled (C: copy no longer "ignore"); completed execution plans marked `[x]`; feature-backport-program statuses updated. See git for the exact set.
- 2026-12-20 (L76 docs sync): `docs/DEBUG_PROTOCOL.md` §9 crash signature catalog added (A 0x7F9A3C, B 0x465F3F, from L12 forensics); backlog-100 item 87 DONE (buildingPipe.cpp:1265-1266), 24/36 notes; §5b extended with L64 SMAA retry cap, L66 stale deployment, FXAA3 embedding.
- 2026-12-20 (L56 memory sync): `docs/plans/vehicle-parity-deltas.md` added to §1; delta rows #3 (glass parity, L39) and #5 (env sky capture, L40) marked DONE in that table; §5b residuals added for L39 IBL sky mix, L45 camRasterRepair adoption cache, and L36 Gerstner wave constants / water-plane doc conflict. `memory-bank/progress.md` got a dated lane-wave entry.
- 2026-12-20 (L25 memory sync): `memory-bank/activeContext.md` rewritten from the stale 2026-08-31 baseline to the 24d911a/30-lane reality (Current State + Active Issues; cumulative rules kept, four new rules added: lane timing ledger, INTZ recreate callback contract, CSO freshness check, root `buildingPipePS.hlsl` not FXC-validated by fast_build). `memory-bank/progress.md` got a dated 2026-12-20 entry. §2/§3 evidence unchanged.
- 2026-12-20 (M18 docs sync): §5b appended with W5-L2 cloud hygiene (partial), TreeAlpha PS wiring, mirrorPass phase 2, spriteFlushShield hooks, texdb ranked fixes, and the vcxproj TU check; §2 added the CColourSet Dir reader break and its Weather__Dir tree status.
- 2026-12-23 (docs fold, `next-lanes.md` row 40): §2 vehicle bullet extended with the 16:36 run receipt (50x VEH AV READ `eip=5B94D41D fault=0x23`, 1x shutdown `eip=0x7F36C2`, 47 dumps present); §2 added the `[BldBisect]` read-out (all post-startup cycles `blackFrac 0.00`; removal owned by another lane) and the SP_ShadowVolume exe-truth correction (blend TRUE `ZERO/ONE`, ColorWrite `ALL`, masks `0xFFFFFFFF`, composite `LESSEQUAL` ref 1) plus the unwired `Shadows_DecalOpacity` / `sunShadow` M1 and 11,445-line `postfx.cpp` state; `docs/reports/baseline-parity-windows.md` row 9, row 10 doc-note and §2 risk #1 reconciled from COLORWRITE=NONE to ColorWrite ALL against `shadows-master.md` §2.2. No code changed.
- 2026-12-20 (F17 docs fold-in): §5b appended with W5-L2 cloud hygiene DONE, the resource ID range map, TreeAlpha unify (M5), envmap reset-generation invalidation (M9), landed modules (statecontract/coronaShield/mirrorPass/spriteFlushShield/treeWind/motion_fx) and the coronaShield vcxproj check; §1 fold-in line added. `docs/plans/30-lane-fix-program.md`, `feature-backport-program.md` and `backlog-100.md` updated in the same pass.
- 2026-12-23 (docs fold, 22:35 UTC): §1 rows for PostFX slim and `legacyFaithful` de-staled (slim 1-29 landed, `postfx.cpp` 1,778 lines at 22:31Z, 28 TUs registered + `postfx_pipechain_pass.cpp` on disk unregistered); §2 vehicle bullet extended with the `Renewed120` root cause (`docs/reports/veh-av-renewed-rootcause.md`) and the shutdown AV fix (`docs/reports/shutdown-av-7f36c2.md`, `texdb_detail.cpp:14-15,220-235`), `[BldBisect]` and SP_ShadowVolume bullets updated (gate fix + `0x708300` hook, `[CMP2]`/`[ShadowDark]` current lines); §3 20-wave vehicle parity checkboxes (paint composite, glass blend, glass IBL) ticked, sun-shafts checkbox ticked, SMAA/Im2D/normal-map citations de-staled; new "Fold-in 2026-12-23 22:35 UTC" block added (shutdown AV fix, Renewed120 root cause, BldBlack verdict, TexDbMiss, ivGradeMask=0, shadow contract gate/hook/decal opacity, sun shafts, interop doc, slim 16-29 and remaining 30-33, bias model audit + implementation pending, WhiteFrame histogram landed); §5b L39 glass parity marked DONE (rows 19/20) and L66 deployment state dated (ASI 2,784,256 bytes at 22:28Z); §8 ledger D42 added. No code changed.
- 2026-12-24 (docs fold, 01:15 UTC): standing board `docs/plans/next-lanes.md` read at 01:05Z (87 rows, 37 done, 50 open) and the tree re-grepped 01:10-01:15Z. §1 PostFX slim marked COMPLETE (`postfx.cpp` 353 lines at 01:08:00Z, 34 role TUs `build/skygfx.vcxproj:277-310`, `postfx_finaleffects.cpp` 01:09:57Z, deployed ASI 2,836,992 bytes 01:11:06Z); §1 `legacyFaithful` row restated (gates in 19 of 34 postfx TUs, `postfx.cpp` 0 hits); §2 stale citations corrected (`Shadows_DecalOpacity` `shadows.cpp:571`/`shadows.h:322`, `ShadowContract_SessionEnabled` `:403-420`, `ShadowContract_CompositeDecalColor` `:1126-1145/:1277/:1143`, `InstallStaticPass` `:2266/:2556/:2570/:2305`, `[CMP2]` `:1560-1811/:1724/:1739/:2462`, `[ShadowDark]` `:823-910/:903`, `kBlackMassBisect` `buildingPipe.cpp:2781`); §2b confirms `depthPrepassEnable` default 0 and the inert `depthhook`; §3 Im2D/FxFramePass/UV/CaptureScreenSize citations re-anchored to the moved TUs; the 22:35 fold-in's slim/bias/in-flight checkboxes updated; new "Fold-in 2026-12-24 01:15 UTC" block records the shadow black-mass fix, `[LegacySync]` 0x7113B0 hook, sprite consensus device-authority, whiteout carrier fixes, ped ambient freeze/interior flicker/owner order, slim completion, F1-F19 gates in flight, ModernColorFilter guards, TACveh/WallDepth cuts, Renewed120/shutdown AV, shadow bias model, interop docs, and keeps the open items (final user run, block-grid/magenta/yellow verification, open probes, depth features deferred); §5b L66 deployment state re-dated; §8 D43 added. No code changed.
- 2026-12-24 (docs fold, 02:05 UTC): standing board `docs/plans/next-lanes.md` read at 02:05Z (92 rows, 41 done, 51 open; was 87/37/50) and the tree re-grepped 01:58-02:04Z. §1 PostFX slim row and `legacyFaithful` row updated (slim rows 63/78 done, ASI 2,837,504 bytes 01:30Z; all F1-F19 postfx gates landed in 20 TUs via `postfx_lf()` `postfx_internal.h:19-33`, row 71 done); §3 old checkboxes 01:15 lines updated (F1-F19 gates [x], `legacyFaithful` postfx.cpp F1-F19 [x]); new "Fold-in 2026-12-24 02:05 UTC" block records the 01:52-01:56 run on build 2,837,504 (whiteout absent, 30-96 FPS typical / heavy 6-18, black buildings dominant, block-grid black squares with colored dots, `flush70CF20` 265k/5 s `maxSize=2338px`, `CoronaFlush` s0 `cloud1` `tf`, `[CMP2]` 123/150 volume-state re-interpreted via RW3.6 deferred dirty-list semantics, `[LegacySync]` 1-4 states at pass entry, `[StateCoh] alpha-exit restore!=pin` vtx/ref/fn drift, `[BldBlack]` sphere `verdict=unknown` clean inputs), the post-effects docs (`dead-source-inventory`, `whiteout-2346-rootcause`, `giant-triangle-origin`, `next-run-probe-checklist`, `ped-interior-flicker-analysis`, `black-foliage-2346-log-analysis`, `statecontract-bias-columns-design`) and the new open rows 88-92; §5b L66 deployment re-dated to 2,837,504 bytes at 01:30Z; §8 D44 added. No code changed.
- 2026-12-23 (docs fold, 21:10 UTC): §1 added PostFX slim, `legacyFaithful` and `sunShadow` M1 rows plus the fold-in note (board `docs/plans/next-lanes.md`: 78 rows, 14 done, 64 open at 21:05Z); §2 SP_ShadowVolume bullet tail de-staled (span-entering item kept open; `Shadows_DecalOpacity` now `shadows.cpp:568`, called at `shadowContract.cpp:995`; `postfx.cpp` 8,524 lines; slim plan written); new §3 fold-in block records shadow M2, sunShadow M1 wiring, slim steps 1-12, `legacyFaithful` outside-postfx gates, log-volume reduction, `[CMP2]` probe and the `SC_StencilEnable` fix as done with file citations, and keeps sunShadow A/B, slim remainder, F1-F19 gates and the `[CMP2]` read open. No code changed.

## 8. Lane ledger (type → duration)

Rule (2026-12-20): every lane reports start time, end time, duration and a fix-type tag. Rank fix classes by speed at program end.

| Lane | Type | Files | Duration | Build |
|------|------|-------|----------|-------|
| L1-L21 (pre-ledger) | mixed | various | n/a (not recorded) | green |
| L10 | shader guards | 10 shader files | ~ (not recorded) | green |
| L16 | inline-lock init race | skygfx.h | n/a (pre-timing rule; build 48s) | green 2,266,624 |
| F17 | docs | MASTER-TODO.md, 30-lane-fix-program.md, feature-backport-program.md, backlog-100.md | 4m0s (03:43:28-03:47:28 UTC) | n/a (docs) |
| X5 | docs | MASTER-TODO.md, backlog-100.md (deep-audit + rage/veg fold-in) | 4m (22:40-22:44 UTC) | n/a (docs) |
| D40 | docs | MASTER-TODO.md, baseline-parity-windows.md (16:36 receipt + SP_ShadowVolume exe-truth fold) | 7m30s (17:00:43-17:08:13 UTC) | n/a (docs) |
| D41 | docs | MASTER-TODO.md (21:10 UTC fold: shadow M2, sunShadow M1, postfx slim, legacyFaithful, log volume, CMP2, SC_StencilEnable) | 1m (21:04-21:05 UTC) | n/a (docs) |
| D42 | docs | docs/plans/next-lanes.md, MASTER-TODO.md (22:35 UTC refresh: rows 1/2/5/11/12/13/30/34/35/41/77 done, new rows 79-87, slim steps 16-29, stale citations fixed) | 22:29-22:56 UTC | n/a (docs) |
| D43 | docs | MASTER-TODO.md (01:15 UTC refresh: slim COMPLETE, `[StateCoh]`/`[LegacySync]`/consensus/whiteout/ped/slim/bias folds, stale citations re-grepped, open items kept) | 1m (01:11-01:13 UTC) | n/a (docs) |
| D44 | docs | docs/plans/next-lanes.md, MASTER-TODO.md (02:05 UTC refresh: 01:52-01:56 run on build 2,837,504, rows 63/71/78/85 done, new rows 88-92 RW3.6 deferred-state follow-ups, F1-F19 gates landed, slim/deploy re-dated) | 02:03-02:06 UTC | n/a (docs) |
| D45 | docs | docs/INI Configuration.md, docs/Backwards Compatibility.md, docs/plans/iv-mode-modular.md, docs/plans/next-lanes.md, docs/MASTER-TODO.md (IV rework Waves 1-6 fold: `ivMode`->`ivGradeEnable`, `[GTAIV]` aliases/dead keys, IV preset row, superseded modular plan; speckle/motion blur/cyan trim/night band/IV crash; next-run verify list) | 05:44-05:50 UTC | n/a (docs) |
| D46 | docs | docs/plans/next-lanes.md, docs/MASTER-TODO.md (overnight queue Q01-Q66 fold + second leak-audit wave: row 92 done, rows 93-99 appended, rows 17/24/27/42-45/55/59/64/65/76/88-91/96-99 annotated, row 91 done via Q31, Q20/Q25/Q27/Q31 closed, 10+11 leak audits + 4 hardening reports folded, ASI re-stat 2,894,336 -> 2,934,784 @09:33:56Z) | 07:39-09:38 UTC (two passes: 07:39-07:45 interrupted, resumed 09:33-09:38) | n/a (docs) |
| D47 | docs | docs/reports/overnight-run-report.md, docs/plans/next-lanes.md, docs/MASTER-TODO.md (final reconciliation: Q14/Q24/Q26/Q30/Q41/Q43/Q65 closed, rows 96/97/98 done + row 99 partial, suite count 26 reports, build 2,948,608 @09:51:42Z, MP1-MP14-only remainder, residuals by file) | 2m (09:51:30-09:53:30 UTC) | n/a (docs) |
| D48 | docs | docs/reports/native-menu-execution-report.md (new), docs/MASTER-TODO.md, docs/plans/next-lanes.md (A20 native-menu Part C fold: A1–A19 ledger + ASI bytes, 29-section page table, receipt checklist, user script, gap closure, ch 97 DoD, residuals, rollback; ASI 3,045,888 B @16:59:12Z; board rows 100–112) | ~5m (16:59:45-17:02 UTC) | n/a (docs) |
| D49 (V12) | docs | docs/reports/native-menu-v12-closeout.md (new), docs/MASTER-TODO.md, docs/plans/next-lanes.md (V-wave V1–V12 closeout + race/world P0–P2 fold: ledger, artifact re-verify 3,193,344 B @19:17:33Z sha256 `2d6a5b29…`, frozen contracts, rollback, residuals, next lanes; board state block + wave log) | ~2m (19:19-19:21 UTC) | n/a (docs) |
| D50 | docs | docs/MASTER-TODO.md, docs/plans/next-lanes.md, docs/plans/overnight-queue.md, docs/reports/morning-probe-checklist.md, docs/reports/overnight-run-report.md (23:40 UTC fold: ragdoll/Bullet removal, Maximum (Default) preset 14, IV vehicle modern-PBR routing, VehRefl/VehGlassRefl/VehAmbient, HeightFog analytic rewrite + interior skip, Tonemap night floor SKIP, PedLight rw=1, DecalFix, menu parity audit, radar indoor map, WaterDraw, RaceWorld section, R13/R14/R15/R26/R28/X0/W13; ASI 2,739,712 B @23:37:32Z; receipt greps appended to morning checklist) | 23:45-23:50 UTC | n/a (docs) |
| D51 | docs | docs/MASTER-TODO.md, docs/plans/next-lanes.md, docs/plans/overnight-queue.md, docs/reports/morning-probe-checklist.md, docs/reports/overnight-run-report.md (00:10 UTC fold of 2026-12-25 23:00 – 2026-12-26 00:10 landings: preset 14 doglare 0, foliage chroma/speckle `TAC_FADED` + per-material `TreeAlphaBind` psBind=1, CAR_GTAIV modern EnvPBR, VehRefl/VehGlassRefl/VehAmbient, HeightFog analytic + night floor SKIP, cutscene light + residuals, DecalFix/DecalState, water art pass + `[Water] src=prepass` caveat, menu parity + radar, R17/R19/R20 wiring, MCLA R27 remap tool 103 races, leak-audit-state-core, sprite flush residual, log-flood residual, main.cpp hardening H1-H6; ASI 2,756,608 B @ 2026-12-26 00:02:30Z; receipt greps appended to morning checklist §7) | 00:0x UTC | n/a (docs) |
- 2026-12-20 residual: perfNow() in skygfx.h lazily inits perfFreq/perfFreqInv without sync - same narrow race class as the L16 lock fix; candidate lane.

## 9. Shared view-space normal buffer (idea, deferred)

- 2026-12-20 (user): "create our own view-space buffer to share that we can recycle later" - one reusable view-space normal buffer shared across consumers (SSAO / PipeChain / PBR blend / temporal history) instead of per-consumer rasters, recycled per frame.
- Priority per user: get PBR and SSAO working first; revisit the shared buffer afterwards.
- Context: the normal-buffer recon (2026-12-20) found the current buffer is half-res, view-space, depth-reconstructed, and its PBR consumers wrongly blend it into world-space N. The depth hook was removed 2026-12-20 (deferred indefinitely), so any depth-dependent buffer path must be re-evaluated against SSAO's needs.
- 2026-12-20 native-first plan, steps 1+2 DONE: removed the PBR s4 normal-buffer bind and the 0.3 normal lerp from `VehiclePBR_Modern.hlsl` (`main` + `main_building`); c24.w is now always 0 (buildingPipe/vehiclePipe); `normalBufferOffset`/`normalBufferScale` retired from Config, INI parse/save (keys still accepted, ignored) and the debug menu. PBR now shades with the geometry normal; SSAO/PipeChain s2/s6 consumers untouched (steps 3-4).

## 10. Simplify program - smallest-first (started 2026-12-20)

User directive: trace every file relating to lamp posts, lighting, shadows, shading and the tree system; fix the smallest files first; at every point evaluate whether the code belongs where it is; refactor and simplify as you fix so complexity never compounds - "complex issues should have simple solutions that preserve full functionality".

Doctrine:
- Smallest first: work the ladder top-down; a rung is simplified before the next starts.
- Right home: every fix asks whether the code belongs where it is; move/merge instead of patching around.
- Simplify while fixing: a lane leaves its files shorter or equally simple - never more complex.
- Full functionality preserved: no feature dropped to make a fix small.
- Append-only: lanes report into the table below; nothing is deleted.

File ladder (working order): shaders includes -> small shaders -> shader cores -> treeWind/motion_fx -> buildingPipe/vehiclePipe -> coronaShield -> pipelinecommon -> shadow contract -> postfx.

| Lane | Ladder rung / scope | Report |
|---|---|---|
| T1 | [pending report] | [pending report] |
| T2 | [pending report] | [pending report] |
| T3 | [pending report] | [pending report] |
| T4 | [pending report] | [pending report] |
| T5 | [pending report] | [pending report] |
| T6 | [pending report] | [pending report] |
| T7 | [pending report] | [pending report] |
| T8 | [pending report] | [pending report] |
| T9 | [pending report] | [pending report] |
| T10 | [pending report] | [pending report] |
| T11 | [pending report] | [pending report] |
| T12 | [pending report] | [pending report] |
| T13 | [pending report] | [pending report] |
| T14 | [pending report] | [pending report] |
| T15 | [pending report] | [pending report] |
| T16 | [pending report] | [pending report] |
| T17 | [pending report] | [pending report] |
| T18 | [pending report] | [pending report] |
| T19 | [pending report] | [pending report] |
| T20 | docs tracker (this lane) | §10 + backlog-100 §K seeded; stale water-profile comments fixed (`waterPipe.h:31`, `skygfx.h:592`, `main.cpp:4113`) after grep proved the consumers exist |

## 2026-12-31 fold-in (docs correlation / wave register, this lane)

Landed (code complete; several in unbuilt batch / runtime-unverified unless report states otherwise) — cross-registered:

- [x] **Shadow Map mode (G-R1 / vanilla P1 #5) IMPLEMENTED** — single-cascade sun shadow map + shadow style resolver (`shadowStyle`), vehicle caster; resolves mode 3 to Map. Report: `docs/reports/shadow-system-mcla-rage.md`. (Spec closure: `docs/reports/spec-docs-correlation.md` §4b.)
- [x] **Distance fog vanilla match** — hybrid vanilla-linear/Koschmieder curve. Report: `docs/reports/fog-vanilla-match.md` (builds on `distance-fog.md`). Vanilla-gap row #1 annotated fixed.
- [x] **Smog restore** — code complete. Report: `docs/reports/smog-restore.md`. Vanilla-gap annotated fixed.
- [x] **Yellow/drab foliage (PostGrade)** — hue-preserving luma grade. Reports: `docs/reports/yellow-foliage-drab.md`, `docs/reports/saturation-parity.md`.
- [x] **Vehicle presets/MCLA styles** — vehicle style resolver/presets. Report: `docs/reports/vehicle-presets-mcla.md` (see also `vehicle-unification.md`).
- [x] **Menu parity + GTA V-style overlay** — missing rows surfaced. Report: `docs/reports/menu-parity-gtav.md`.
- [x] **INI slimming** — fix-key purge (QOL/FEATURE kept). Report: `docs/reports/ini-slimming.md`.
- [x] **Corona/shield refactor** — analysis+tidy. Report: `docs/reports/corona-shield-refactor.md`.
- [x] **Shadow shading parity** — report: `docs/reports/shadow-shading-parity.md`.
- [x] **Spec/docs correlation** — render half + verified G-R1–G-R6 closures recorded: `docs/reports/spec-docs-correlation.md`.
- [x] **Vanilla feature-gap survey** annotated with fixed statuses: `docs/reports/vanilla-feature-gaps.md`.

Still open / verify: runtime captures for fog/smog/shadow-map; G-R2/G-R3/G-R4/G-R5 remain documented truth (not code-fixed here) — see spec-docs-correlation §4b.
