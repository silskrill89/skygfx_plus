# Overnight run report — 2026-12-24 night window (Q61)

Lane: doc-writer (Q61, W11). Write scope: this file only; everything else read-only.
Window reported: 2026-12-24 06:10Z – 06:55Z UTC, tree `C:\Dev\shaisse_hub\skygfx_plus`
(branch `expIV-work`, HEAD `24d911a`, 465 uncommitted paths in `git status --short`
= 154 M / 45 D / 266 ??).
Sources: `docs/plans/overnight-queue.md`, every lane report written 06:15–06:54Z, the
ten `docs/reports/leak-audit-*.md` files, and a source re-grep of the current tree
(06:55–06:58Z). Nothing below claims runtime verification — no game launch happened
in this window (quiet-window rule, `overnight-queue.md:35-39`).

---

## 1. Executive summary + build state

- **30 of 66 queue rows have a landed source/doc change in the window**, proven by
  file mtime + grep (table in §2). 14 doc-only rows produced reports under
  `docs/reports/`; 10 leak-hardening audits landed code across 30+ TUs at 06:45–06:54Z.
- **Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` — 2,889,728 bytes,
  mtime 2026-12-24 06:54:35 UTC** (confirmed by `stat`, matches the last leak lanes'
  build logs). Baseline at window open was 2,860,544 bytes (05:44Z).
  Size trail recorded by lane reports: 2,867,200 (Q02/Q03, 06:15–06:16Z) →
  2,871,296 (Q45, 06:22Z) → 2,883,072 (Q57, ~06:40Z) → 2,886,144 (mirror audit,
  06:47Z) → **2,889,728** (all leak lanes, 06:52–06:54Z).
- **Build proof per lane:** `python tools/fast_build.py --fastest` exit 0; `--shaders`
  0 failed inside the same run (98 shaders up-to-date; Q29 ran `--check-shaders` 113/0).
  Every lane hit at least one transient concurrent lock retry (`C1083` permission
  denied on an `.obj`, `LNK1104` on `skygfx.dll`, `MSB6003` tlog, MSB3073 post-build
  copy race, and one transient `texdb_detail.cpp` in-flight compile error from a
  sibling lane) and succeeded on retry — §5.
- **No runtime A/B was performed tonight.** No screenshot, no FPS measurement, no
  `[BldPbrTex]`/`[CMP2]` capture from the new binary. Everything visual is a morning
  probe (§6, §7).
- Two in-flight classes of work remain from the queue: the **class-G magenta-wall
  attribution** (now narrowed by Q66's code proof: R1 on the named materials, R2, R3,
  R8 all PASS; CPU-side `bldSplatTerrainOnly` gate still absent) and the **TACveh /
  PedAmbient-adjacent per-callback log emitters** left in `vehicle_state.cpp` /
  `texalpha.cpp` (§3). `docs/reports/morning-probe-checklist.md` (Q62) is **not on
  disk yet** at 06:55Z.

Queue status cells in `docs/plans/overnight-queue.md` were **not** updated by the
lanes (all rows still show `[ ]`); the landed/open split in this report is derived
from artifacts and source, not from the status column.

---

## 2. Completed lanes, grouped by theme

Legend: **[R]** = lane report on disk · **[S]** = source re-grepped in this lane
(06:55Z) · `file:line` = current-tree handle.

### 2.1 IV rework + audit fixes (W1–W2 core)

| row | evidence |
|---|---|
| Q01 | [S] `src/core/main_config.cpp:2739-2747` — `[GTAIV]` live aliases (`ivBuilding`/`ivVehicle`/`ivColorFilter`/`ivTone`) only `ADD_IF_MISSING` when `iniGet2(...).empty()`; comment states the `[SkyGfx]` fallback shadow that was finding 4 of `iv-rework-audit.md` |
| Q02 | [R] `docs/reports/q02-preset-columns.md` — 24/24 `PresetConfig` columns applied, `grep -c "[Preset] applied=" == 1`; `src/core/presets.cpp` comment block added (mtime 06:15Z) |
| Q03 | [R] `docs/reports/q03-vanilla-preset-columns.md` — 32/32 fields reset; fixed `c->preset` reset in `src/core/presets_vanilla.cpp:39`; 17 rows == `NUM_PRESETS`, 23/23 initializers each |
| Q04 | [R] `docs/reports/q04-ini-doc-citations.md` — `main_config.cpp:1719-1726` → `1820-1833` in `docs/INI Configuration.md:282` and `docs/Backwards Compatibility.md:86`; old range 0 hits |
| Q05 | [S] `src/core/menu_presets.cpp:34-36` GTAIV case writes `colorFilter=COLORFILTER_GTAIV`, no `ivGradeEnable` write |
| Q06 | [S] `src/core/menu_settings.cpp:884-891` comment now names the intentional double key and `GetCoverageRows` dedupe |
| Q07 | [S] `src/skygfx.h:1001` comment matches `raw & IVG_ALL` (`postfx_ivgrade_draw.cpp:77`); old "0 is treated as 0x7F" gone |
| Q08 | [S] `grep "presets.cpp:130" src/render/postfx_ivgrade_draw.cpp` = 0; gate comment names `config->ivGradeEnable` |
| Q09 | [S] `src/core/main_config.cpp:2851` single `[Config] resolved bp=%d vp=%d cf=%d grade=%d` load receipt |
| Q10 | [S] `src/core/debugmenu_ui.cpp` — old "grade sliders … subsystem switches" phrase 0 hits |
| Q11 | [R] `docs/reports/ini-key-audit.md` — 153 documented keys / 140 parsed / 186 parsed-but-undocumented / 0 save-without-parse; all 153 `Parsed In` cells name `config.cpp`/`main.cpp` wrongly (residual, §7) |

### 2.2 Preset / INI precedence + class-G / tree-alpha levers

| row | evidence |
|---|---|
| Q28 | [S] `treeAlphaMipBoost` in `src/skygfx.h`, `src/core/main_config.cpp:2713` (`ADD_IF_MISSING` default 0), `src/render/treeWind.cpp:24,111,181`, `shaders/ps/TreeAlpha.hlsl` — mip-band cutout boost, default off |
| Q38 | [R] `docs/reports/state-sync-extended-audit.md` — Q50 in tree, Q51–Q53 not at 06:23Z; extended-sync plan against post-Q50 columns |
| Q40 | [R] `docs/reports/legacy-faithful-reverify.md` — F1–F19 all resolve, 0 missing gates, `postfx.cpp` 0 `lf(` hits |
| Q47 | [S] `src/core/debugmenu_ui.cpp:1867-1878` `ModeManager_*` stubs returning `MODE_NONE`/false; `src/core/modeManager.h:5,30` backport note |
| Q41 | [S] `applyLegacyFaithfulOverrides` zeroes `treeAlphaMipBoost` (`main_config.cpp`, override block) beside `shadowBiasModel = 0` |
| Q22/Q23 | [S] `src/render/coronaShield.cpp:1091-1100,1147` `[CoronaFlushSum]` + first-16/5 s gate; `src/render/spriteflush_consensus.cpp:88-89,419,483` `[SfConsensusSum]` + 8-sample bound |
| Q32 | [S] `src/render/postfx_ibl.cpp:271` `[GridProbe] ibl_capture ... smp=min/mag/mip/addr` |
| Q29 | [R] `docs/reports/q29-shader-bounds-proof.md` — `--check-shaders` exit 0, 113/0; bounds PASS for `buildingPipePS.hlsl` and `VehiclePBR_Modern.hlsl`; 7 residual low/visual notes |
| Q66 | [R] `docs/reports/class-g-splat-gate-code-proof.md` — R1 PASS for `block2_high`/`gen_chrome`/`sjmlaeloda999`/`ws_dudelogo` (no `hasdetail=`, never bind `terrainSplatPS`), CPU gate absent, shader slope gate live; fxc slots `main_terrainSplat` 99, `main_building` 859, `main` 1,065; 0 shader edits |

### 2.3 Log-flood reductions (measured via 06:08 census, code-side only)

Census baseline (`overnight-queue.md:26-29`): 54.6 MB / 405k lines in 9.3 min,
~710 lines/s; top tags `[PedAmbient]` 222,255 (54.9 %), `[TACveh]` 27k,
`[VehiclePBR]` 21k, `[PBRConst]` 18k, `[BldDedup]` 15k, `[WallDepth]` 11.5k,
`[TreeAlphaCfg]` 8.2k, `[TreeAlphaBind]` 4.5k.

| row | code change | expected effect on census |
|---|---|---|
| Q12 | [S] `src/entities/chars_ambient.cpp:146-157,262-277` — 2 s window; one `[PedAmbient]` per change, else one `[PedAmbientSum]` | kills the 222,255-line top tag (~54.9 % of the log) |
| Q13 | [S] `src/render/treeWind.cpp:540,597,903-943` — distinct-tuple `[TreeAlphaBind]`/`[TreeAlphaCfg]` receipts + 10 s summary lines | 12.7k lines → bounded sample + 1/10 s summary |
| Q19 | [S] `src/render/vehiclePipe.cpp:1782,2270-2290,3876-3899` — `vehReceiptGate` (first 8, on-change ~5 s, forced ~10 s summary); old `vehLogCounter++ % 3600` gone | removes the ~21k `[VehiclePBR]` + `MESH@frame` bulk |
| Q22 | [S] `coronaShield.cpp:1077-1100,1147` (above) | first 16/5 s + distinct `tf=` list (cap 8) |
| Q23 | [S] `spriteflush_consensus.cpp:88-89,392-419,483` | 265k/5 s flush lines → 8 samples/window + sum |

The 06:08 census attributes the FPS drop to logging itself (`run-0608-triage.md`
TL;DR: 54.6 MB / 9.3 min, 11 FPS overview at the 06:05 volume peak). **The post-change
volume has not been measured** because no run of the 2,889,728-byte build happened —
that is morning probe MP11.

### 2.4 Crash / watchdog / logging hardening

| row | evidence |
|---|---|
| Q15 | [S] `src/core/diagnostics.cpp:88` `DIAG_LOG_SIZE_CAP` 16 MB, `:199-204` `[LogVol] capped …` + stops file writes; `:1240` archive keeps newest 4; `:691` `[LogVol] … linesPerSec/bytesPerSec … top5=` |
| Q17 | [S] `src/core/crashhandler.cpp:736,773,779,806,911,923-932` — `[HANG]` line appends `eip=<module>+0x<rva> top=<4 addrs>` from dump-time thread context |
| Q18 | [S] `crashhandler.cpp:70,314,702-740,1153-1175,1242` — `s_faultSeen` set on fault; watchdog emits `[HANG] suppressed reason=%s … age=%u` (landed wording is `reason=fault`/`focus`, not `postcrash`) and writes no `.dmp`/`.txt` |
| Q48 | [S] `src/core/diagnostics.cpp:1312` — explicit "Q48 decision: no `diag_removeVEH`" comment; `diag_ringDump` wired (`:1063`), `diag_lookupScope`/`diag_shutdown` present |

The Q15/Q17/Q18 behaviour was re-verified unchanged by the diagnostics leak audit
(`leak-audit-diagnostics-crash.md`: "Q15 … Q17 … Q18 preserved").

### 2.5 State / contract

| row | evidence |
|---|---|
| Q33 | [S] `src/render/shadowContract.cpp:1707-1722` — `[CMP2]`/`[CMP2-POST]` paired `rw/drv/dev/pend` read, read-only, emitted only while the deferred queue is non-empty |
| Q35 | [S] `statecontract.cpp:28` comment; the flush now lives once in `src/render/state_txn.cpp:401` (stateTxnEnd) and `:60` (resync); 0 `_rwD3D9RenderStateFlushCache` calls in `statecontract.cpp` |
| Q36 | [S] `src/render/pipeline_state.cpp:107-152,436,560-576` — `PipeRWFlushAt` + `StateBlockLive` + `alphaexit` flush-then-pin ordering (re-verified byte-for-byte by `leak-audit-pipelinestate.md` §1) |
| Q37 | [S] `src/render/statecontract.h:158-170,211` + `state_txn.cpp:331` — `stateTxnBeginBlock`/`stateTxnSetPass` documented INERT (0 callers); `rollback=` boundary untouched |
| Q42 | [R] `docs/reports/rw-deferred-state.md` — RW3.6 `pending[]`/dirty-list model, `0x7FC2D0`/`0x7FC200`, receipt pre/post-flush table, single-writer rule |
| Q39 | [S] `src/render/sunShadow.cpp:525-562` — `ShadowBias_Save/Apply/Restore` helper; semantics unchanged (leak pass fixed Begin SEH ownership only) |
| Q50 | [S] `src/render/statecontract.h:125-128` — `SC_DepthBias`=30, `SC_SlopeBias`=31, `SC_COUNT`=32 |
| Q51 | [S] `src/render/state_profiles.cpp:7-13` — `kScProfile[SP_COUNT][SC_COUNT]` 448 DWORDs; runtime-owned rows noted |
| Q52 | [S] `src/render/state_txn.cpp:96-235` — masked extended capture side table (base arrays stay `SC_BASE_COUNT` 14, static_assert at `:113-116`) |
| Q53 | [S] `src/render/shadowContract.cpp:284,1061-1084` — bias columns via override API, `kSvColumnName[]` `SC_COUNT`-sized, no raw `SetRenderState(D3DRS_DEPTHBIAS)` outside the table |
| Q34 | [R] `docs/reports/q34-shadows-cleanup.md` — `shadows.h` wiring banner reconciled to real callers (`main_config.cpp:3515-3516`, `main_hooks.cpp:167,528`, `main_scene.cpp:355`, `main.cpp:902`), dead `Shadows_LegacyDecalAlpha` removed |

### 2.6 Dead-source / deletions / build hygiene

| row | evidence |
|---|---|
| Q44 | [S] `DrawProfilerTab` gone (`grep src/` only a comment in `menu_settings.cpp:1324`) |
| Q45 | [R] `docs/reports/q45-imgui-recreate.md` — `postfx_reset.cpp` calls `UI_ImGuiIsInitialized` + `UI_ImGuiCreateDeviceObjects` SEH-guarded after Reset, `[ImGuiReset] created=%d` literal verified in ASI |
| Q46 | [S] `FxEntryFrameIsWhite` / `FxBloomInfoReceipt` / `FxWhiteFrameReceipt` 0 hits in `src/` |
| Q47 | [S] see §2.2 |
| Q49 | [S] `src/rw/gta.cpp` 233 lines (31-line diff), modified 06:35Z |
| Q54 | [S] `src/render/temporal.cpp/.h` gone, `"temporal.h"` 0 includes |
| Q55 | [S] `SMAA.cpp/.h`, `EdgeDetection.h`, `normalmap_plugin.cpp`, `HLSL_hook.cpp/.h`, `test.cpp` gone |
| Q56 | [S] `PC_PlantsMgr*`, `custom_mode.cpp`, `mobile.cpp`, `pc_patched_mode.cpp`, `ps2_mode.cpp`, `xbox_mode.cpp`, `skygfx_bridge.cpp`, `menu_inject.cpp/.h` gone (git status `D`) |
| Q57 | [R] `docs/reports/q57-skygfx-cleanup.md` — 10 dead `*Mode_ApplyDefaults/GetPreset` decls removed from `skygfx.h`, `UploadUnifiedConstants` DEAD-KEEP, 6 orphan headers confirmed 0 includers |
| Q58 | [S] `build/skygfx.vcxproj` + `.filters` mtime 06:41Z (36,834 B / 1,744 B) |
| Q60 | [S] `VehShaders_ResetSurfaceMemo` / `InvalidateSurfaceTypeCache` 0 hits in `src/`; `src/extras/veh_shaders.cpp`, `brdfLibrary.h`, `wheels.*` mtime 06:24Z |

### 2.7 Leak audits (all 10, 06:45–06:54Z)

| report | in-scope TUs | fixes |
|---|---|---|
| `leak-audit-postfx-lifecycle.md` | `postfx_reset.cpp`, `postfx_newfx.cpp`, `postfx_guard.cpp`, `postfx_state.cpp` | scissor restore no longer clobbers caller restore; `FxDepthState` uninit read under `legacyFaithful`; `FxCreateRT` failure-path release; viewport/scissor capture-failure replay |
| `leak-audit-env-ibl.md` | `env_capture.cpp`, `env_mips.cpp`, `envmap.cpp`, `pipeline_ibl.cpp` | SEH ownership of `GetSurfaceLevel` surfaces in `EnvGenerateMipsImpl` (new `EnvMipBlitLevel`); leeds `EndUpdate` moved inside fence; sphere span RT0/DS capture inside fence; leeds clear-receipt RT release |
| `leak-audit-mirror.md` | `mirrorPass.cpp`, `mirror_state.cpp`, `mirror_spans.cpp`, `mirror_gate.cpp` | `MirrorPass_FaultExit()` releases VS/PS/s0 COM refs + closes receipt slot on fault; probe SEH fence releases `rt`/`sys`; null out-param deref in `MirrorBufferGate`; stale receipt slot on device loss |
| `leak-audit-water.md` | `waterPipe.cpp`, `water_body.cpp`, `water_profile.cpp`, `water_upload.cpp`, `water_resources.cpp` | 6 unguarded failed-create out-pointer paths + 1 reset-cache gap; steady-state path verified clean |
| `leak-audit-rw-plugins.md` | `pipeplg.cpp`, `extendedplg.cpp`, `normalmap.cpp`, `defaultFuncs.cpp`, `normmap_stubs.cpp` | partial-attach retry latches (`0x131`, `0xEDED`); `EDEDPluginWrite` registered; RWX trampoline freed on refused inject; MatFX/plugin-offset `>0` guards; hook-callback null guards; `void*` forwarder types |
| `leak-audit-texdb.md` | `texdb.cpp`, `texdb_detail.cpp`, `texdb_lookup.cpp`, `texdb_parse.cpp` | single-init latch; stale `stochasticViews.base` on replacement (`forgetStochasticView`); `classCache`/lookup-cache release at shutdown; idempotent `TexDBPluginAttach`; detach stays pure-CPU |
| `leak-audit-depth-sunshadow.md` | `depthPrepass.cpp`, `depthhook.cpp`, `sunShadow.cpp`, `sunShadow.h` | sunShadow Begin SEH ownership + `s_saved.active` window; depthPrepass same window; device-loss gate `!= D3D_OK`; `depthhook.cpp` inert stub unchanged |
| `leak-audit-pipelinestate.md` | `pipeline_state.cpp` | F1 32-bit epoch wrap reset (`[StateCoh] raw epoch wrapped`); F2 device-pointer change clears L3 shadow/alpha pin/cull shadow (`[StateCoh] device changed … proofs cleared`); F3 `StateBlockKeyFromShadow` epoch check |
| `leak-audit-diagnostics-crash.md` | `diagnostics.cpp`, `crashhandler.cpp`, `main_guards.cpp` | watchdog thread handle leak + start race CAS latch; `dbghelp` module refcount + dump handle in `__finally`; `diag_ringDump` handle leak on fault; minidump handle leak on SEH fault; Q15/Q17/Q18 preserved |
| `leak-audit-sprite-corona.md` | `coronaShield.cpp`, `corona_draw.cpp`, `corona_window.cpp`, `spriteFlushShield.cpp`, `spriteflush_consensus.cpp`, `spriteflush_state.cpp`, `spriteWindow.cpp` | L1 HIGH leaked `SPRITE_WIN_FLUSH` level: frame net now force-releases geometry and always runs `SpriteWindow_FrameClose`; L2/L3 SEH texture/DS releases hoisted; L4/L5 replay-camera and stale-geometry hygiene |

### 2.8 Docs / proofs written in the window

`hang-2026-12-24-060829.md` (watchdog false positive: main thread in WinMain idle
`Sleep(100)` because window inactive — not a deadlock), `run-0608-triage.md`
(54.6 MB / 405,054 lines, VEH storm = `Renewed120.asi+0xD41D`, top tags, magenta-wall
best-fit materials), `run-0608-shadow-analysis.md` (C-arcs = `CSkidmarks`, not
shadow), `iv-rework-audit.md` (05:45Z, pre-window input), `q02`, `q03`, `q04`, `q29`,
`q34`, `q45`, `q57`, `ini-key-audit.md`, `legacy-faithful-reverify.md`,
`state-sync-extended-audit.md`, `rw-deferred-state.md`,
`class-g-splat-gate-code-proof.md`, the 10 `leak-audit-*.md`, and this report.

---

## 3. Open / in-flight / blocked queue rows

Confirmed open from the current tree (06:55Z):

| row | state | what is missing |
|---|---|---|
| Q14 | open | `src/render/bld_receipts.cpp:6-14` `bldDedupLog` still `++calls % 600` (file mtime 04:44Z, untouched) |
| Q16 / Q21 | open | `src/render/texalpha.cpp` (22:31Z) and `src/render/vehicle_state.cpp:703-710` (20:42Z) untouched; `pbrConstLog`/`[TACveh]` callers still per-callback (**TACveh flood class still open**) |
| Q20 | partial | `[WallDepthSum]` present (`buildingPipe.cpp:986-1016`) but `bldConstLog` (`buildingPipe.cpp:2922-2930`) is still `% 600` per callback; file mtime 05:42Z, no change tonight |
| Q24 | open | `bldSplatTerrainOnly` 0 hits in `src/`; `bld_variants.cpp` mtime 04:19Z; Q66 confirms CPU selector still `noSurfaceGate` |
| Q25 / Q30 | open as rows | `bldLogPbrTex` 0 hits and `bldTacOpaqueAlphaGuard` 0 hits; `bld_receipts.cpp` 04:44Z / `buildingPipe.cpp` 05:42Z untouched. Note: the substance is already in the tree from pre-window work — `[BldPbrTex]` (`bld_receipts.cpp:1561`, call `buildingPipe.cpp:4084`) and the alpha-carrying `ALWAYS` guard (`bldTexFormatCarriesAlpha`, `buildingPipe.cpp:4317`) are live and proven by `class-g-splat-gate-code-proof.md` R2 |
| Q26 | open as row | `texalpha.cpp:107-140` classifier already returns `dxtA`; file untouched tonight (22:31Z) |
| Q27 | open | `bld_material.cpp` 20:39Z untouched; `[BldMatSamp]` (`:214-254`) pre-existing |
| Q31 | open | `[BldPS] px=` pre-existing (`bld_receipts.cpp:608`), file untouched tonight; no evidence the `postfxDumpDebug` gate was removed |
| Q43 | open | `ededWindEnable` 0 hits; `main_hooks.cpp` mtime 20:50Z |
| Q59 | open | `tools/fast_build.py` mtime 01:24Z; root-stem collision skip exists (`:437-441`) but the `neoVehiclePass1VS`/`vehiclepipeVS` multi-entry resolution was not changed tonight |
| Q62 | pending | `docs/reports/morning-probe-checklist.md` **does not exist** at 06:55Z |
| Q63 | pending | `docs/plans/next-lanes.md` mtime 05:44Z (no `[done]` mirrored) |
| Q64 | pending | `docs/MASTER-TODO.md` mtime 05:44Z (no fold-in / D46 ledger row) |
| Q65 | effective | no separate final-build lane ran, but the last lane build deployed 2,889,728 B at 06:54:35Z and `--shaders` was 0 failed in every run; a clean `--fastest` confirmation pass is still owed |
| Q61 | this report | — |

**Open problem threads (not queue rows):**

1. **Magenta wall (class G).** Q66 narrows it: R1 excluded for `block2_high`,
   `gen_chrome`, `sjmlaeloda999`, `ws_dudelogo`, `macbrij2_LAe`; R2/R3/R8 PASS.
   Still unattributed for the 06:07:46 shot; needs morning probes P1–P4 of
   `class-g-splat-gate-code-proof.md` §8 and MP2/MP3 (P3 = the `bldSplatTerrainOnly`
   key, which is Q24).
2. **TACveh flood.** Q16/Q21 unlanded (above); `[TACvehSum]` exists
   (`texalpha.cpp:84`) but per-draw `[TACveh]`/`[PBRConst]` lines still emit from
   `vehicle_state.cpp`.
3. **Ground-shadow / residual ground geometry docs.** Triage + shadow analysis landed
   (`run-0608-triage.md`, `run-0608-shadow-analysis.md`: C-arcs = `CSkidmarks`, grey
   polys = legitimate static shadows). No code changed; attribution remains morning
   probe MP6/MP14. `docs/reports/shadows-issues.md` / `shadows-master.md` were not
   updated this window.

---

## 4. Hardening / leak-cleanup summary table

| area | lane(s) | fixes (count) | residual notes |
|---|---|---|---|
| postfx lifecycle / guard | leak-audit-postfx-lifecycle | 4 | `FxDepthState` default seeding only matters under `legacyFaithful`; healthy-driver paths unchanged |
| env capture / IBL | leak-audit-env-ibl | 4+ | `postfx_ibl.cpp` NOT in that lane's scope (touched only by Q32) |
| mirror composite | leak-audit-mirror | 4 | `mirror_internal.h` contract not edited; local decl for `MirrorPass_FaultExit` |
| water pipe | leak-audit-water | 6 guarded out-pointers + 1 reset cache | `WaterConstReuse` compares/copies `count` floats while callers pass a register count (1 or 4) and uploads are float4 registers — cache under-compares multi-register blocks (`leak-audit-water.md:84-86`); `waterPipe_shutdown` intentional no-Release; 15 shaders without IDR are pre-existing build-script skips |
| RW plugins / default pipes | leak-audit-rw-plugins | 11 | `EDEDPluginWrite` uses verified `0x7ECB30` via TU-local pointer; legacy callbacks leave stage/texfactor state as-is (state-restore gap reported, not a leak); `normalmap_shutdown` cannot unregister rpnormmap plugins (no teardown API); `DNInstance_default` VB-create-fail decl leak reported |
| texdb | leak-audit-texdb | 4 | `detailTxd` intentionally not destroyed at detach (Q-shutdown); `peds.ide` missing latched one-shot |
| depth / sunShadow | leak-audit-depth-sunshadow | 4 | `depthhook.cpp` inert stub unchanged; `Q39 ShadowBias` left semantically untouched; `direct cl /c` only (no build deploy of that lane's own) |
| pipeline_state | leak-audit-pipelinestate | 3 | external epoch consumers (`buildingPipe.cpp`, `main_scene.cpp`) store the same 32-bit epoch — collision after a 2^32-bump wrap needs out-of-scope edits |
| diagnostics / crashhandler | leak-audit-diagnostics-crash | 5 | `main.cpp` `DLL_PROCESS_DETACH` has no `diag_shutdown()` call (out of scope; OS reclaims single handle); `psapi.dll` intentionally pinned |
| sprite / corona | leak-audit-sprite-corona | 5 | **O1: `src/render/particles_gpu.cpp:835` calls `SpriteFlushShield_Capture()` outside its `__try`** — shader refs not guarded (outside write scope, unfixed); O2: `texdb_detail.cpp` mid-edit caused one transient compile failure (resolved by sibling lane) |

Cross-cutting hardening in the same window: `pipeline_state.cpp` epoch/device proof
invalidation (F1/F2/F3), `stateTxn` extended capture (`state_txn.cpp:96-235`), and
`main_config.cpp` IV alias persistence fix (Q01).

---

## 5. Validation evidence

- **Build command for every code lane:** `python tools/fast_build.py --fastest`
  (queue safe rule 5, `overnight-queue.md:60-64`). All published exit codes are 0
  on the final attempt. Shader compile inside those runs: `0 compiled, 98 up-to-date,
  0 failed`. Q29 additionally ran `python tools/fast_build.py --check-shaders` →
  exit 0, 113 passed / 0 failed (6.43 s), and manual FXC of all six
  `buildingPipePS.hlsl` entries rc=0.
- **ASI byte sizes per lane (from reports):** Q02/Q03 2,867,200; Q45 2,871,296;
  Q57 2,883,072; mirror audit 2,886,144; env-ibl, water, rw-plugins, texdb,
  depth-sunshadow, pipelinestate, diagnostics-crash, sprite-corona, postfx-lifecycle
  all **2,889,728** (06:52–06:54Z). On-disk `stat`: 2,889,728 B, 06:54:35Z.
- **Transient lock retries (expected, concurrent lanes, not code errors):**
  `C1083` permission denied on `menu_settings.obj` (Q03 attempt 1), `main_config.obj`
  (postfx-lifecycle attempt 1, sprite-corona attempt 1), `C1083` on
  `CL.read.1.tlog` / `MSB6003` (env-ibl retries), `LNK1104` on `skygfx.dll` /
  `texdb_detail.obj` (pipelinestate attempt 1, diagnostics-crash, rw-plugins),
  MSB3073 post-build `copy` race (mirror attempt 1), and one intermediate failure on
  sibling `texdb_detail.cpp(111): error C2065: 'stochasticViews'` (mid-edit, fixed
  06:52Z). Ordering of the window: W3/W4-style log and IV lanes ran 06:11–06:35,
  W7/W8/W9 state+dead-source lanes 06:20–06:43, W10/wiki/docs 06:20–06:40, then the
  ten leak audits serialised 06:45–06:54.
- **Grep proofs** are cited per lane in §2 (each line is a current-tree handle
  re-checked 06:55–06:58Z, not carried from a report).
- **Runtime:** none. No game process was started, no screenshot, no log sampled from
  the new ASI, no FPS run. `E:` free space was not re-measured in this lane.

---

## 6. Morning test pointer

Start with `docs/reports/morning-probe-checklist.md` (Q62, MP1–MP14 mapping).
**That file is not on disk at 06:55Z** (Q62 pending); until it lands, the interim
checklist is `docs/plans/overnight-queue.md` §`Morning probes` (`:271-294`), with
per-probe detail in `docs/reports/next-run-probe-checklist.md`,
`shadow-contract-ab-runsheet.md`, `sunshadow-enable-runsheet.md`,
`blockgrid-bisect-runsheet.md`, `corona-cone-bisect-runsheet.md`.
Recommended first runs, in order: MP12 (new `[HANG] eip=/top=` + `suppressed`),
MP5–MP6 (`[CMP2]` pending-paired, `[ShadowBias]`, `dbi`/`sbi`), MP3–MP4
(`[BldPbrTex]`/`[BldSplat]`, `treeAlphaMipBoost`), MP11 (`[LogVol]` volume/FPS on
the reduced-log build), MP1 (IV preset receipts via the new `[Config] resolved` line).

---

## 7. What is not proven / needs morning run

1. **Log-volume reduction (Q12/Q13/Q19/Q22/Q23)** — code-only proof. The next run's
   `[LogVol] linesPerSec/bytesPerSec/top5=` and the 16 MB cap / newest-4 archive
   behaviour under real traffic are unmeasured (MP11).
2. **All leak/hardening fixes** — compile + static proof only. No crash, hang, Reset,
   device-loss or D3D pool residue has been observed post-fix. The 16 MB cap's
   `[LogVol] capped` edge, watchdog `reason=fault` suppression path, and the new
   `__try/__finally` cleanup paths have not fired in a real run.
3. **State/contract changes (Q33/Q35/Q36/Q37/Q39/Q50–Q53)** — `SC_COUNT` 32 and
   `kScProfile` size are compile-time/static proofs; `[CMP2]` pending pairing,
   `[state_override]` `dbi`/`sbi`, `[SV-OUT] extDrift` bits 16/17 and the
   `rollback=14` receipt are untested against a live device. `shadowBiasModel=0`
   path emitting no `[state_override]` is asserted in code only.
4. **Class-G magenta wall** — R1/R2/R3/R8 excluded for the named materials by log +
   code proof; the actual source of the chroma is still unattributed. `bldSplatTerrainOnly`
   (Q24) is not in the tree; P1–P4 probes must run.
5. **IV preset / INI migration (Q01–Q10)** — no load of a fresh `pipeline=GTAIV` /
   `gamePreset=IV PC` INI on the new binary; the `[Config] resolved` line, alias
   precedence, `[Preset] applied=` and the Q01 second-load migration round-trip are
   unverified at runtime.
6. **Tree alpha (`treeAlphaMipBoost=1`)** — shader key present and default 0; canopy
   speckle A/B (MP4) not run; `fxc /Fc` slot count for the edited `TreeAlpha.hlsl`
   was not reproduced in this report's lane.
7. **Q34 shadows facade** — wiring table is grep-verified; no runtime proof that the
   removed `Shadows_LegacyDecalAlpha` wrapper had no indirect/asm caller, and the
   `Shadows_Shutdown` initializer fix is untested.
8. **Q11 INI key audit residual** — 186 parsed-but-undocumented keys and all 153
   `Parsed In` cells naming wrong files remain documentation debt, not fixed.
9. **TACveh / `[PBRConst]` / `[BldDedup]` flood** — Q14/Q16/Q20/Q21 still emit at
   the old cadence; expect remaining log volume from these tags on the next run.
10. **`particles_gpu.cpp:835` unguarded `SpriteFlushShield_Capture()`** — only noted
    by the sprite/corona audit; not fixed (outside lane scope).
11. **Final build hygiene (Q65)** — no clean `--fastest` confirmation pass after the
    last edit, and the 45 deleted / 462 dirty paths are uncommitted; no commit was
    made (queue rule 6).
12. **`morning-probe-checklist.md`** — referenced here but not yet written (Q62).

---

objective | Comprehensive overnight run report from real artifacts | findings/contributions: 30/66 queue rows evidenced landed (source mtime + grep), 10 leak audits (40+ fixes across ~35 TUs), ASI 2,889,728 B at 06:54:35Z, 16 rows still open (Q14/Q16/Q20 partial/Q21/Q24/Q25/Q26/Q27/Q30/Q31/Q43/Q59, Q62–Q65 pending), residual risks recorded (`WaterConstReuse`, `particles_gpu.cpp:835`, epoch wrap external consumers, Q11 153 stale `Parsed In` cells) | file:line evidence: `docs/plans/overnight-queue.md:26-29,35-39,60-64,271-294`; `src/core/main_config.cpp:2739-2747,2851`; `src/render/bld_receipts.cpp:6-14,1561`; `src/render/buildingPipe.cpp:2922-2930,4317`; `src/render/vehicle_state.cpp:703-710`; `src/render/texalpha.cpp:84,107-140`; `src/render/coronaShield.cpp:1091-1100,1147`; `src/render/spriteflush_consensus.cpp:419,483`; `src/core/diagnostics.cpp:88,199-204,691,1240`; `src/core/crashhandler.cpp:70,314,736,923-932,1153-1175`; `src/render/pipeline_state.cpp:107-152,436,560-576`; `src/render/statecontract.h:125-128`; `src/render/state_profiles.cpp:7-13`; `src/render/state_txn.cpp:96-235`; `src/render/shadowContract.cpp:284,1061-1084,1707-1722`; `src/render/sunShadow.cpp:525-562`; `src/render/treeWind.cpp:24,181,540`; reports `leak-audit-*.md` (10), `q02/q03/q04/q29/q34/q45/q57`, `ini-key-audit.md`, `legacy-faithful-reverify.md`, `state-sync-extended-audit.md`, `rw-deferred-state.md`, `class-g-splat-gate-code-proof.md`, `run-0608-triage.md`, `run-0608-shadow-analysis.md`, `hang-2026-12-24-060829.md` | status: report written, no other file touched

Fix type: docs | Duration: 2026-12-24T06:55:10Z-2026-12-24T06:56:40Z | Files: docs/reports/overnight-run-report.md

---

## 8. Final-session block — 2026-12-24 09:52Z (late landings + Q65 build)

Lane: doc-writer final reconciliation. Read-only everywhere except
`docs/reports/overnight-run-report.md`, `docs/plans/next-lanes.md`,
`docs/MASTER-TODO.md`. This block supersedes the "still open" cells in §3 and
§7 for the rows named below; §1-§7 are kept as the 06:56Z snapshot and are not
rewritten. Tree / artifact re-grepped 09:52-09:57Z. No game run happened; every
runtime item left is a morning probe MP1-MP14.

### 8.1 Late landings (all after the 09:36Z board/report snapshots)

| row | state | evidence (current tree) |
|---|---|---|
| Q14 | **DONE** | `src/render/bld_receipts.cpp:4-29` — `bldDedupLog` replaced the `++calls % 600` counter with a 5 s `GetTickCount` window (`BLD_DEDUP_WINDOW_MS = 5000`, unsigned wrap-safe delta `:22-23`), silent unless at least one skip counter moved (`:20-21`), counters zeroed on each emitted line (`:29`); decl `bld_receipts.h:51`; file mtime 09:44:22Z; `grep "% 600"` = 0 in `bld_receipts.cpp` |
| Q26 | **DONE** | `src/render/texalpha.cpp:274-283` — CUTOUT arm for an alpha-carrying format with ANY zero-alpha texel (`st.zero > 0 && !allZero && texAlphaFormatCarriesAlpha(fmt)`; all-zero stays OPAQUE; the older binary 0/255 arm is kept first `:271-275`); classifier contract comment `:5-8`, `TexAlpha_ClassName` `:478`; file mtime 09:44:32Z |
| Q24 | **DONE** | `bldSplatTerrainOnly` key: `skygfx.h:906` (field + comment), `main_config.cpp:953` (legacyFaithful zero), `:2401-2405` parse/clamp default 0, `:2681-2682` fresh-INI comment/value, `:2749` `ADD_IF_MISSING` 0, `:2992-2993` clamp, `:3468` save. Gate: `src/render/bld_variants.cpp:170-178` (`terrainOnly` requires `bldSplatResolveSurfaceType`/`bldSplatSurfaceIsTerrain`, null/invalid resolves to 0 = reject); receipt `bldSplatTerrainReceipt` `:44-95` (`[BldSplat] name='%s' detail='%s' tile=%d reason=%s` with `reason=terrainOnly`/`noSurfaceGate`, cap 32/process, one `[BldSplatOvf]` per 5 s), called `:215-217` beside the pre-existing `bldSplatReceipt` `:211`. File mtime 09:44:57Z |
| Q41 | **DONE** (for the now-existing keys) | `src/core/main_config.cpp:953-955` — `applyLegacyFaithfulOverrides` now zeroes `bldSplatTerrainOnly`, `bldTacOpaqueAlphaGuard`, `ededWindEnable` beside `treeAlphaMipBoost`; file mtime 09:48:25Z |
| Q30 | **DONE** | `src/render/buildingPipe.cpp:4545-4560` — `tacOpaqueGuard = config && config->bldTacOpaqueAlphaGuard != 0`, `forceAlways = !tacOpaqueGuard \|\| (tacAlphaCarrying != 1)`; polarity finalized to **1 = gate active, default 1 everywhere** (`main_config.cpp:452-453` clamp, `:954` legacyFaithful forces 0, `:2406-2412` `readint(..., 1)`, `:2683-2684` fresh INI `"1"`, `:2750` `ADD_IF_MISSING` `"1"`, `:2994-2995`, `:3469`; `skygfx.h:909-912`) so the live F2 guard of `class-g-splat-gate-code-proof.md` R2 does not regress; report `docs/reports/q30-building-pbr-guard.md` (09:50Z). `bldTacOpaqueAlphaGuard=0` = pre-F2 bypass unchanged; NULL config treated as 0 at the call site |
| Q43 | **DONE** | `src/core/main_hooks.cpp:133-145` — `myPluginAttach` chains `... && TexDBPluginAttach() && EDEDPluginAttach()`, one `dbglog_first("EDED_attach")` receipt `[EDED] attached=1 ededAtmOffset=0x%X`; `EDEDPluginAttach` idempotence + partial-attach latch `src/rw/extendedplg.cpp:102-137`. WIND consumers gated on `ededWindEnable` (default 0): `src/render/motion_fx.cpp:213-222` (`motionFx_windOwned` returns false when `!config \|\| config->ededWindEnable == 0`), `src/render/buildingPipe.cpp:1951-1956,2351,3796` (PS2/Xbox/PBR callbacks compute `GetDefinedShader` only when enabled, else `DEFAULT`); key at `main_config.cpp:2413-2417,2685-2686,2751,2996-2997,3470`, `skygfx.h:913`; report `docs/reports/q43-eded-wind.md` (09:51Z). `motion_fx.cpp`/`buildingPipe.cpp` mtime 09:51:07Z |
| Q65 | **DONE** | Final `python tools/fast_build.py --fastest` exit 0, 96 unique CSOs, 0 failed, deployed `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,948,608 bytes, mtime 2026-12-24 09:51:42 UTC** (stat re-run by this lane: size and mtime match). See §8.2 |

With Q14/Q24/Q26/Q30/Q41/Q43 closed, every queue row Q01-Q66 now has either
a landed source/doc change or a morning probe; no code row remains open.

### 8.2 Final build evidence (Q65)

- Command: `python tools/fast_build.py --fastest` → **exit 0**, `--shaders`
  **96 unique CSOs, 0 failed** (orchestrator-reported build evidence for the
  09:51Z pass; no persistent Q65 build log is left on disk at 09:52Z, only the
  deployed artifact and the lane reports).
- Deployed artifact (stat verified by this lane at 09:52Z):
  `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,948,608 bytes, mtime
  2026-12-24 09:51:42 UTC** (was 2,934,784 at 09:33:56Z, 2,894,336 at
  07:14:53Z, 2,889,728 at 06:54:35Z).
- `E:` free space at 09:52Z: **3245 MB** (113,939 MB total, 98 % used).
- Working tree: **465 `git status --short` entries = 154 M / 45 D / 266 ??**,
  branch `expIV-work`, HEAD `24d911a`; uncommitted, no commit made (queue rule 6).
- Key strings verified in the deployed ASI (one binary hit each unless noted):
  `LegacySync`, `WfStage`, `StateCoh`, `RadOut`, `AmbFrozen`, `CoronaWhite`,
  `[Preset] applied`, `[CopTrim]`, `[TacClass]`, `[Glass]`, `[VehIVpre]`,
  `[VehIVfault]`, `bldTacOpaqueAlphaGuard`, `bldSplatTerrainOnly`,
  `ededWindEnable`, `treeAlphaMipBoost`, `[EDED]`; `[BldSplat]` = 2 hits
  (`bld_receipts.cpp:1851` legacy line + `bld_variants.cpp` Q24 line).

### 8.3 Hardening / leak-audit suite count (final)

On disk in `docs/reports/`: **22 `leak-audit-*.md` + 3 `hardening-*.md` +
`water-const-reuse-fix.md` = 26 leak/hardening reports** (plus the
long-standing `ini-hardening.md`):

- Overnight 10 (06:45-06:54Z): `postfx-lifecycle`, `env-ibl`, `mirror`, `water`,
  `rw-plugins`, `texdb`, `depth-sunshadow`, `pipelinestate`,
  `diagnostics-crash`, `sprite-corona`.
- Follow-up 4 (06:57-07:41Z): `leak-audit-chars.md`,
  `water-const-reuse-fix.md`, `hardening-particles-gpu.md`,
  `hardening-postfx-fx-passes.md`, `hardening-building-group.md` (07:41Z).
- Second wave 11 (07:38-09:34Z): `forwardplus`, `pipeline-shaders-lights`,
  `core-hooks`, `postfx-colour-iv`, `postfx-smaa-luma-ibl`, `extras-entities`,
  `postfx-pipe-atmos-temporal`, `postfx-rad-ssao`, `postfx-receipts`,
  `vehicle-render`, `neo`.
- Late reports folded here: `q43-eded-wind.md` (09:51Z),
  `q30-building-pbr-guard.md` (09:50Z), `q59-cso-collision.md` (06:57Z).

Completion note (user workflow): the leak / refcount / hardening pass is
**complete as a static + compile-time suite** over the touched TUs — every
lane's report records refcount/AddRef balance, fault-path Release ownership,
SEH fencing, null guards and state save/restore for its scope; the earlier
out-of-scope residuals `WaterConstReuse` (`water-const-reuse-fix.md`),
`particles_gpu` O1 (`hardening-particles-gpu.md`), `postfx_fx_passes`
viewport/scissor (`hardening-postfx-fx-passes.md`) and `chars_*`
(`leak-audit-chars.md`) are fixed. **No runtime leak/refcount observation
exists for any fix** — the new `__try/__finally` cleanup, `d3d9device` change
paths and the lock/unlock fences have not fired in a live process; that stays
a morning-probe item (MP11/MP12), not a code debt.

### 8.4 What remains for the morning probes (MP1-MP14 only)

Per `docs/reports/morning-probe-checklist.md` (Q62; 16-stage schedule, 14
decision tables T1-T14, safety protocol S1-S5). **No open code row is left**;
the only non-code items are:

| item | state |
|---|---|
| INI docs debt (Q11/board row 93) | open, documentation only: 186 parsed-but-undocumented keys, all 153 `Parsed In` cells name `config.cpp`/`main.cpp` wrongly (`ini-key-audit.md`) |
| epoch-wrap external pins (board row 94) | open audit item: `buildingPipe.cpp`/`main_scene.cpp` store the same 32-bit epoch as `pipeline_state.cpp`; collision only after a 2^32-bump wrap (`leak-audit-pipelinestate.md` F1) |
| teardown/detach residuals (board row 95) | open, documented intentional or no-API: `main.cpp` `DLL_PROCESS_DETACH` has no `diag_shutdown()`, `normalmap_shutdown` cannot unregister rpnormmap plugins, `DNInstance_default` VB-create-fail decl leak, 15 shaders without IDR = pre-existing build skip |
| EDED/WIND default off | `ededWindEnable=0` default (and forced 0 under `legacyFaithful`); `[EDED] attached=1` should print once at plugin attach, but WIND sway only appears after the user sets `ededWindEnable=1` — do not read "no WIND sway" as a failure at default |
| Q65 | **done** (see §8.2) |

Checklist caveat for the morning reader: the 06:55Z tree-state table inside
`morning-probe-checklist.md` still says `bldSplatTerrainOnly`/`bldTacOpaqueAlphaGuard`
are 0 hits and "key absent -> NOT RUN". Both keys are now **present**: Q24
default 0 (arm B = set `=1`), Q30 default **1** (gate live). That file was not
edited by this lane (outside the three-file write scope).

### 8.5 Known residuals by file (final, non-blocking)

| file | residual |
|---|---|
| `src/rw/extendedplg.cpp` | `s_ededAttachFailed` latch leaves `ededAtmOffset = 0` after a stream-registration failure; RW cannot unregister `0xEDED`, by design (`:96-100`); `EDEDPluginWrite` uses `0x7ECB30` via a TU-local pointer |
| `src/render/motion_fx.cpp` | WIND ownership is inert at `ededWindEnable=0` (`:219`); `TreeWind_UploadWindExt` wiring unchanged |
| `src/render/bld_variants.cpp` | `bldSplatReceipt` (`:211`) still logs the hardcoded `reason=detailMaps+detail(noSurfaceGate)` string; the authoritative Q24 reason is in the separate `[BldSplat] name= detail= tile= reason=` line (`:69,90-91`); cosmetic duplicate tag only |
| `src/render/bld_receipts.cpp` | `bldDedupLog` first window emits on the first skip (no blind delay); skips between the 5 s boundary and the next counter move are held until the window expires (`:20-27`) |
| `src/render/buildingPipe.cpp` | `bldTacOpaqueAlphaGuard` NULL config path treats the guard as 0 (off); `kBlackMassBisect` harness still compiled in, default false; external epoch consumer (row 94) |
| `src/core/main_scene.cpp` | 32-bit epoch consumer (row 94) |
| `src/core/main.cpp` | `DLL_PROCESS_DETACH` has no `diag_shutdown()` (row 95; OS reclaims) |
| `src/rw/normalmap.cpp` | `normalmap_shutdown` cannot unregister rpnormmap plugins (no teardown API) (row 95) |
| `src/rw/defaultFuncs.cpp` | `DNInstance_default` VB-create-fail decl leak (row 95) |
| `src/render/water_upload.cpp` | fixed (`water-const-reuse-fix.md`); no residual |
| `docs/INI Configuration.md`, `docs/Backwards Compatibility.md` | Q11 debt (row 93) |
| `docs/reports/morning-probe-checklist.md` | 06:55Z tree-state table predates Q24/Q26/Q30/Q43 landings (see caveat above) |
| `docs/plans/overnight-queue.md` | status cells were not updated by lanes (all `[ ]`); this block and `next-lanes.md` hold the final status |
| working tree | 465 uncommitted paths (154 M / 45 D / 266 ??), branch `expIV-work`, HEAD `24d911a`; no commit made |

Everything visual/runtime that was listed in §7 #1-#12 is unchanged in
substance: still unproven at runtime, now owned by MP1-MP14. `[LogVol]`
volume on the reduced-log build is MP11; class-G magenta wall is MP2/MP3;
`bldSplatTerrainOnly=1` arm is MP3 arm B; `bldTacOpaqueAlphaGuard` is read
from `[BldTAC] forceALWAYS=` in the same run; tree foliage is MP4; shadows
bias/contract are MP5/MP6.

objective | Final-session reconciliation of the late overnight landings + Q65 build | findings/contributions: Q14/Q24/Q26/Q30/Q41/Q43/Q65 closed with source handles; hardening suite = 26 leak/hardening reports (22 leak-audit + 3 hardening + water-const) + reports `q43-eded-wind.md`, `q30-building-pbr-guard.md`, `q59-cso-collision.md`; final build exit 0 / 96 unique CSOs 0 failed / ASI 2,948,608 B @ 2026-12-24 09:51:42Z / E: free 3245 MB / 465 git entries (154 M / 45 D / 266 ??) / 18 key strings verified in the ASI; remaining = morning probes MP1-MP14 + non-code items (INI docs debt, epoch-wrap pins, teardown rows, EDED/WIND default off) | file:line evidence: `src/render/bld_receipts.cpp:4-29`; `src/render/bld_receipts.h:51`; `src/render/texalpha.cpp:5-8,100-104,271-283,478`; `src/core/main_config.cpp:452-455,953-955,2401-2417,2681-2686,2749-2751,2992-2997,3468-3470`; `src/skygfx.h:906,909,913`; `src/render/bld_variants.cpp:44-95,170-178,211,215-217`; `src/render/buildingPipe.cpp:1951-1956,2351,3796,4545-4560`; `src/render/motion_fx.cpp:213-222`; `src/core/main_hooks.cpp:133-145`; `src/rw/extendedplg.cpp:96-137`; reports `q43-eded-wind.md`, `q30-building-pbr-guard.md`, `q59-cso-collision.md`, `hardening-building-group.md`, 22 `leak-audit-*.md`, `morning-probe-checklist.md` | status: report block appended; next-lanes/MASTER-TODO refreshed by the same lane

Fix type: docs | Duration: 2026-12-24T09:51:30Z-2026-12-24T09:53:30Z | Files: docs/reports/overnight-run-report.md, docs/plans/next-lanes.md, docs/MASTER-TODO.md

---

## 9. Late-night block — 2026-12-26 00:10 UTC (landings 2026-12-25 23:00 – 2026-12-26 00:10 UTC)

Lane: docs fold. Read-only everywhere except `docs/MASTER-TODO.md`,
`docs/plans/next-lanes.md`, `docs/plans/overnight-queue.md`,
`docs/reports/morning-probe-checklist.md`, this file. §1-§8 are kept as written
(they describe the 2026-12-24 night and the 23:40Z slice). **No game run
happened in this slice**; every runtime claim is UNVERIFIED.

### 9.1 Deployed artifact

`E:/games/gtasa_skygfx_plus/skygfx.asi` = **2,756,608 bytes, mtime 2026-12-26
00:02:30 UTC** (stat by this lane 00:0x UTC; previous 2,739,712 B @
2026-12-25 23:37:32Z). **Final reconcile is pending the native-menu U6/U8
lane** — re-stat and re-fold if the bytes move again.

### 9.2 Landed in this slice (report per item)

| area | landing | evidence |
|---|---|---|
| Foliage chroma / speckle | `texAlphaVerdict` restores `TAC_FADED` for genuinely soft-alpha textures (binary masks ≤2 % fringe stay `CUTOUT`); TreeAlpha bind gate per material; `[TreeAlphaBind] … psBind=1`; `[TreeAlphaGate]`, `[TreeAlphaMip]`/`[TreeAlphaCfg]` reachable again | `src/render/texalpha.cpp`, `src/render/treeWind.cpp:501,719,724,831`, `src/render/buildingPipe.cpp`; `docs/reports/foliage-chroma-speckle-fix.md` |
| Preset row 14 `doglare` 0 | `doglare` 1 → 0 (additive `CVehicle::DoSunGlare`, `zen=0`, was the clipped yellow core + magenta fringe); IV PC index 12 intact | `src/core/presets_table.cpp` row 14; `src/core/main_lights.cpp:69`; `foliage-chroma-speckle-fix.md` §0.2 |
| CAR_GTAIV vehicle | `case CAR_GTAIV` → `CustomPipeRenderCB_EnvPBR` (modern PBR) + PS2 fallback | `src/render/vehiclePipe.cpp:4830,4839,4843`; `vehicle-reflections-iv-fix.md` |
| Vehicle reflections / lights | `[VehRefl] envBound=1 s1ok=1` (`:4061`), `[VehGlassRefl] glass=1 envBound=1` (`:3102`), `[VehAmbient]`/`[VehSun]` (`vehicle_specular.cpp:249,389`) | `vehicle-reflections-polish.md`, `vehicle-lighting-consistency.md`, `latest-fixes-verification.md` |
| HeightFog analytic + night floor | `[HeightFog] depth src=none` (`postfx_atmos.cpp:67`), `maxFog` 0.15, `[Tonemap] night floor SKIP` (`postfx_colourfilter_modern.cpp:506`) skipped for interior/cutscene/`sceneLuma<=0` | `interior-washout-fix.md`, `heightfog-mosaic-fix.md` |
| Cutscene light dirty flag + residuals | `[PedLight] … rw=1 … saved=… out=…` (`chars_ambient.cpp:403`); `ambOverridden` set before `chars_PedAmbientEnter` + SEH fence; dual-pass legs restored | `cutscene-whiteout-lightfix.md`, `cutscene-light-residuals.md`, `ped-lighting-pipeline-audit.md` |
| Shadow decal min-state | `[DecalFix] … forced=1 mask=0x… after blend=…` (`shadowContract.cpp:2861`) + `[DecalState]` pass-entry snapshot (`:2612,2693`); class-B blobs = 3-layer render-state desync | `shadow-blob-fix.md`, `shadow-art-director-pass.md` |
| Water art pass | `[Water] depthValid=1 src=prepass` (`waterPipe.cpp:397`), `[WaterDraw] vp/dsrc` (`:621`); **caveat**: `depthValid=1` is the quarter-res prepass alias (PBR meshes only, far-clear 1.0 = partial coverage) | `water-art-director-pass.md`, `water-high-altitude-fix.md` |
| Menu parity + radar | `[NativeMenu] simplified categories=7 sections=30 tools=7` (`menu_native.cpp:4866,4914`); `[UISkin] radar hook installed addr=…` + `[UISkin] radar draw mode=square src=mask\|interior_map` (`radar_hooks.cpp:166,404,436`) | `menu-parity-audit.md`, `radar-map-fix.md` |
| R17/R19/R20 wiring | `race_progress/rewards/gate` `.h+.cpp` in `build/skygfx.vcxproj:187-200,325-338` + `.filters` (XML_OK, 0 dups) wired in `Race_InstallHooks`/`Race_Shutdown`/`RaceCore_FinishRace`; `[Race] progress record`, `[Race] gate blocked`, `[Race] gate probe … status=unproven` | `race-R17-R20-wiring.md`; `src/race/race_core.cpp:64-132`, `race_gate.cpp:159,172` |
| MCLA R27 remap tool | `tools/race/remap_routes.py` (new, clean-room, stdlib only): probe/apply/selftest; 103 races → `K:\art\mcla_extract\race_pack_sa` (208 files); axis swap only, every race `placed=false`; blockers `class_mask_empty=103`, no district placement table, 64 caps, axis sign ambiguity | `mcla-R27-remap.md:1-16,86-108,144-167` |
| State-core leak audit | `state_txn.cpp` 3 hardening fixes (COM state-block ref leak on faulting Apply/Capture, …) + `pipeline_state.cpp` 1 guard + 3 null-out guards | `leak-audit-state-core.md` |
| Sprite flush residual | `FlushDraw blend=0/zen=0` rows = pre-repair snapshots in `SpriteFlushIndexedDraw_hook` (probe → receipt → `spriteFlushReapplyConsensus`) | `sprite-flush-residual.md` |
| Log-flood residual pass | logging-only change-gated + 60 s heartbeat gates (`pipeline_transform.cpp`, `vehicle_state.cpp`, `fp_upload.cpp`) | `log-flood-residual-pass.md` |
| main.cpp hardening | H1 `diag_shutdown()` wired as last detach action; H2 `chars_shutdown`/`normalmap_shutdown` skipped when `lpReserved != NULL`; H3 log-path zero-init/filename `.` search/bounded append; H4 version probe via `SafeReadableSpan()`; H5 `config &&` guards; H6 `s_detachDone` latch | `hardening-main-cpp.md`; `src/core/main.cpp` |

### 9.3 Still open

- **Native menu U6/U8 lane in flight** — final ASI reconcile pending.
- **MCLA R27 blockers**: `class_mask_empty=103`, no district placement table,
  64 caps, axis sign / metres-per-unit unresolved.
- **Docs sync** of these reports into `docs/INI Configuration.md` and program docs.
- **User runtime verification**: cutscene/whiteout, foliage (A13 greps), water
  `src=prepass` caveat, `[Race]` progress/reward/gate, preset-14 visuals — new
  greps appended as §7 of `docs/reports/morning-probe-checklist.md`.
- Race R07/R08/R09/R10/R11, W12 polish tracker, expansion X1+ unchanged.

objective | Append-only fold of the 2026-12-25 23:00 – 2026-12-26 00:10 UTC landings into the tracker docs | findings/contributions: preset 14 `doglare` 0, foliage `TAC_FADED` + per-material `TreeAlphaBind` (`psBind=1`), CAR_GTAIV modern EnvPBR, `[VehRefl]`/`[VehGlassRefl]`/`[VehAmbient]`, HeightFog analytic + night-floor SKIP, cutscene light + residuals, `[DecalFix]`/`[DecalState]`, water art pass (`[Water] src=prepass` caveat), menu parity + radar, R17/R19/R20 wired into build, MCLA R27 remap tool (103 races → `race_pack_sa`, blockers), state-core leak audit, sprite-flush/log-flood residuals, main.cpp hardening H1-H6; ASI 2,756,608 B @ 2026-12-26 00:02:30Z; A1-A13 probe greps appended | file:line evidence: `src/core/presets_table.cpp` row 14; `src/render/texalpha.cpp`, `treeWind.cpp:501,719,724,831`; `vehiclePipe.cpp:3102,4061,4830`; `vehicle_specular.cpp:249,389`; `postfx_atmos.cpp:67,107,153`; `postfx_colourfilter_modern.cpp:506`; `chars_ambient.cpp:403`; `shadowContract.cpp:2612,2693,2861`; `waterPipe.cpp:397,621`; `menu_native.cpp:4866,4914`; `menu_sections.cpp:187`; `radar_hooks.cpp:166,404,436`; `build/skygfx.vcxproj:187-200,325-338`; `race_core.cpp:64-132`; `race_gate.cpp:159,172`; reports `foliage-chroma-speckle-fix.md`, `cutscene-light-residuals.md`, `shadow-art-director-pass.md`, `water-art-director-pass.md`, `race-R17-R20-wiring.md`, `mcla-R27-remap.md`, `leak-audit-state-core.md`, `sprite-flush-residual.md`, `log-flood-residual-pass.md`, `hardening-main-cpp.md`, `latest-fixes-verification.md` | status: block appended; no source/build/shaders edited

Fix type: docs | Duration: 2026-12-26T00:02:00Z-2026-12-26T00:10:00Z | Files: docs/reports/overnight-run-report.md, docs/MASTER-TODO.md, docs/plans/next-lanes.md, docs/plans/overnight-queue.md, docs/reports/morning-probe-checklist.md
