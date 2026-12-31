# Dedupe architecture audit — why duplicates exist and how to consolidate

Snapshot: 2026-12-26 00:22 UTC, working tree `C:\Dev\shaisse_hub\skygfx_plus`
(branch `expIV-work`). Written: `docs/reports/dedupe-architecture-audit.md`
only — no source, shader, INI or build file touched. Quiet-window rule held.

Sources read: `docs/reports/dead-source-inventory.md` (2026-12-24 snapshot),
`docs/plans/code-split-map.md`, `docs/plans/next-lanes.md`,
`docs/reports/overnight-run-report.md`, `docs/reports/master-findings-map.md`,
`docs/reports/leak-audit-coverage-map.md`, live `skygfx_dbg.log` tag census,
and a re-verification grep pass over `src/` (the dead-source inventory is
already stale in places — see §0.3).

---

## 0. Why do we have duplicates of anything — one page

### 0.1 The five root causes (every duplicate in §2 traces to one)

1. **Look-fidelity layering (intentional parallel implementations).**
   The project is a *faithful look port*: PS2, Xbox, Mobile, Leeds, GTAIV, Neo
   and Modern-PBR are each a re-implementation of a different original
   renderer. Each has its own render callback
   (`vehiclePipe.cpp:547/1118/1318/1650/1862/2422/4452`, dispatch `:4762-4841`;
   `buildingPipe.cpp:1842/2302/...`). These are *not* copy-paste debt — they
   are the product. Deduping them destroys parity. Rule: **KEEP-FROZEN**.

2. **Emergency-fix wrappers over unclear ownership.** When a defect needed a
   fast fix (black shadow blobs, magenta walls, whiteout, stage-0 combine
   leaks), lanes added a reconcile/guard layer on top of the state stack
   instead of fixing the owning layer — because the owning layer lived inside
   monoliths. Result: `LegacySync` raw-state reads
   (`shadowContract.cpp:1637-1862`), L3 pins/alpha-exit restores
   (`pipeline_state.cpp:107-152`), `bldTacOpaqueAlphaGuard`, sampler re-assert
   guards (`bld_material.cpp:310`). Each is defensible; together they are four
   state-reconciliation dialects. Rule: **MERGE after the probe campaign**, one
   state doctrine.

3. **Split-wave residue + parallel-lane copy-paste.** The code-split program
   (`code-split-map.md`) correctly moved whole functions into role TUs, but
   the 10-agent swarm model means two lanes that both needed a helper each
   wrote one. Documented example: `TonemapLUT.hlsl:31-35` states its operator
   stages are *"copied verbatim from TonemapPass.hlsl … If TonemapPass changes,
   this file must follow (no shared …)"*. Same pattern in receipt trios,
   menu formatters (`MenuCore_FormatImGui/FormatNative/FormatDefault`,
   `menu_core.cpp:430/509/536`) and light-upload variants.

4. **Compatibility shims kept for users or callers.** INI aliases survive
   renames: `sunGlare`→field `doglare` (`main_config.cpp:1685-1686`,
   `skygfx.h:332` pinned asm offset), `stochasticTexturing`→`stochastic`
   (`:1544-1545`), `ivMode`→`ivGradeEnable`, `[GTAIV]` legacy keys consumed
   then normalised to `-1` (`:2052-2070`). Inert stubs survive so consumers
   compile: `DepthHook_*` (`depthhook.h:8`), `ModeManager_*`
   (`debugmenu_ui.cpp:1916-1936`). Rule: **DOC-ONLY / KEEP** — deleting an
   alias breaks user INI files; deleting a stub breaks compile.

5. **Board and docs drift.** Each wave writes new reports instead of updating
   old ones, so `next-lanes.md` (1,971 lines) carries rows that "predates
   several refactors" (`dead-source-inventory.md:9-12`), and
   `dead-source-inventory.md` itself is now stale (§0.3). `tools/` accreted
   overlapping build entry points (`fix_build.py` vs `fast_build.py` vs
   `build.bat` vs `compile_shaders.bat`). Rule: **DOC-ONLY consolidation**, and
   always grep before quoting a report row.

### 0.2 What duplication costs

- **Maintenance risk**: the verbatim-copy pairs (Tonemap family, receipt
  contracts) silently diverge; a fix to one arm is a bug in the other.
- **Perception of bloat**: `src/` carries 167+ TUs, 6 state TUs (3,585
  lines), 2,908 lines of lighting/upload code across 5 TUs, 14,879 lines of
  menu code across 8 TUs, 36 postfx TUs.
- **Log volume**: per-draw receipts from *each* duplicated subsystem
  (`[VehiclePBR]` 728, `[PBR-Ambient]` 116, `[WheelSpec]/[VehLight]/[VehBlack]`
  in the current log; the 06:08 run peaked at VehiclePBR 28,190 / CamSwap
  14,247 per the dispatch census) — the log IS the test suite, so this is
  partly intentional, but the emitter code is duplicated per pipeline.
- **Risk of wrong dedupe**: the highest-value-looking merges (callback
  families, IV CSO pair, receipt contracts) are exactly the ones that must
  NOT be merged.

### 0.3 Already cleaned since the 2026-12-24 inventory (do NOT re-do)

Verified gone from disk this pass: `temporal.cpp/.h`, `SMAA.cpp/.h`,
`EdgeDetection.h`, `normalmap_plugin.cpp`, `menu_inject.cpp/.h`,
`HLSL_hook.cpp/.h`, `test.cpp`, `skygfx_bridge.cpp`, `PC_PlantsMgr*.cpp`,
`ps2_mode/xbox_mode/mobile/pc_patched_mode/custom_mode.cpp`, and the
superseded PostFX receipt trio (`FxEntryFrameIsWhite`/`FxBloomInfoReceipt`/
`FxWhiteFrameReceipt` — 0 hits in `postfx_receipts.cpp/.h`, live socket is
`postfx_wfreceipt.cpp:160` → `postfx_fx_post.cpp:129`). The stale
`#include "temporal.h"` concern is a false positive (grep matches
`postfx_temporal.h`; 0 exact `#include "temporal.h"` remain). The audit below
is against the **current** tree.

---

## 1. Scope framing: three classes

| Class | Meaning | Default action |
|---|---|---|
| **A — Parallel look** | Intentional per-platform implementation of a fidelity target | KEEP-FROZEN (never merge) |
| **B — Historical layer / shim** | Exists for a past reason (emergency fix, compat, lost call site) | MERGE / DELETE / WIRE per row |
| **C — Copy-paste / residue** | Same logic in two places; split-wave or swarm duplication | MERGE (or DELETE if 0 callers) |

---

## 2. Duplicate inventory (32 rows)

Live? = grep/caller verification this pass. Phase = D-wave in §4.
Risk: LOW = no behaviour path; MED = behaviour path with receipts; HIGH = visual parity or state coherence.

| # | System (class) | What it is | Why it exists (history) | Live? (evidence) | Canonical target | Action | Risk | Phase |
|---|---|---|---|---|---|---|---|---|
| 1 | Vehicle render callbacks ×8 (A) | `…CustomPipeRenderCB_{PS2,Specular,Xbox,leeds,mobile,EnvPBR,Env,Switch}` + `_exe` fallback | Each look is a faithful port of a different upstream renderer; dispatch selects per `CAR_*` | YES — `vehiclePipe.cpp:547,1118,1318,1650,1862,2422,4452,4850`, dispatch `:4762-4841` | The family itself | KEEP-FROZEN | HIGH | never |
| 2 | Building callbacks ×N (A) | `…CustomPipeRenderCB_{PS2,Xbox,PBR,…}` + vanilla WRAPPERs `bldVanillaDN/CB_RenderCB` | Same look-port history; PS2 DN pipe is the SA original path | YES — `buildingPipe.cpp:73-74,1842,2302,2044` | The family itself | KEEP-FROZEN | HIGH | never |
| 3 | `defaultFuncs.cpp` legacy PC-pipe trio (B) | `DNInstance_default:130`, `CCustomBuildingDNPipeline__CreateCustomObjPipe:346`, `CCustomCarEnvMapPipeline__CustomPipeRenderCB:393` | Base skygfx PC-pipe path superseded by the DN/PS2 callbacks | **0 callers** (re-verified this pass) | `buildingPipe.cpp:4797/4834` (`…CreateCustomObjPipe_PS2`), vehicle callbacks row 1 | DELETE | LOW | D-1 |
| 4 | `neo.cpp` `#if 0` D3D8 block (C) | `CustomPipe::CreateRwPipeline:182`, `SetRenderCallback:188`, `setatomicCB:216` | D3D8-era Neo pipe, kept as reference inside `#if 0` | 0 callers (inside `#if 0`, `neo.cpp:155-221`) | `neo_state.h` boundary | DELETE with the `#if 0` block | LOW | D-1 |
| 5 | Neo car pipe vs EnvPBR vs Modern (A/B) | `neoCarpipe`/`neo_env`/`neo_render`/`neo_state` vs `CustomPipeRenderCB_EnvPBR/Env` vs CAR_MODERN PBR | Neo = PS2-style env reflections look; EnvPBR = GTAIV/modern hybrid; Modern = full PBR. Three fidelity targets | YES — dispatch `vehiclePipe.cpp:4814-4836` | All three (distinct looks) | KEEP-FROZEN for look code; MERGE only shared upload prologue | MED | D-5 (shared upload only) |
| 6 | Building variants (B) | `bld_variants.cpp` (330 L) detail/splat/door selection | Was per-variant open-coded selection in the monolith; unified by `building-variants-unified.md` | YES — `bld_variants.cpp:121,138` (stochastic gate), splat gate `:44-95` | `bld_variants.cpp` (already the owner) | KEEP; DOC-ONLY | LOW | D-0 |
| 7 | Excluded/legacy mode TUs (C) | `ps2_mode/xbox_mode/mobile/pc_patched_mode/custom_mode.cpp` + `IVMode_GetPreset` | Pre-preset system "mode" API, superseded by preset rows | Files **already deleted**; `IVMode_GetPreset` (`iv_mode.cpp:134`) + decls `skygfx.h:1683-1698` may remain | `presets_table.cpp` rows | DELETE remaining decls/symbol | LOW | D-2 |
| 8 | State stack 6 TUs (B) | `zstate.cpp` 205 L, `statecontract.cpp` 224 L, `state_profiles.cpp` 426 L, `state_sync.cpp` 190 L, `state_txn.cpp` 593 L, `pipeline_state.cpp` 1,947 L = 3,585 L | Incremental doctrine after state-drift defects (master-findings §4 N): L1 RW cache / L2 driver cache / L3 device, profiles, transactions, sync — each landed as its own fix wave | YES — all 6 compiled (leak-audit-coverage-map §3 P0 #6) | One state module + one doctrine (shadows-module-design M3) | MERGE (post-probe) | HIGH | D-6 |
| 9 | `LegacySync` (B) | Raw-address reads of RW deferred state + reconcile in `shadowContract.cpp:1637-1862` | Emergency wrapper over RW 3.6 `pending[]` dirty-list drift during black-blob campaign | YES — `[LegacySync]`/`[CMP2]` receipts, in flight in runsheets | Absorbed into statecontract at shadow M3 | MERGE (at M3, not before) | HIGH | D-6 |
| 10 | Per-module L1/L2/L3 snapshots (C) | `coronaShield.h:54-57`, `mirror_internal.h:56-58` keep their own 3-layer snapshot structs | Each module copied the snapshot pattern from `pipeline_state` doctrine | YES — compiled | Shared snapshot struct in state header | MERGE | MED | D-6 |
| 11 | `ZState_DisableDepth` (C) | `zstate.cpp:180` | Leftover of the ZState helper family | 0 callers | `ZState_Force` family | DELETE | LOW | D-2 |
| 12 | `stateContractSyncDeviceFromCache` (C) | `state_sync.cpp:34` (reverse of live `stateContractSyncCacheFromDevice`) | Written for a restore direction that was never adopted | 0 callers | `state_sync.cpp` live direction | DELETE or KEEP-INERT | LOW | D-2 |
| 13 | Half-wired CE-01 block path (B) | `stateTxnBeginBlock:93`, `stateTxnSetPass:113` (`state_txn.cpp`) | State-block capture planned for CE-01; `StateContract_ReleaseDeviceBlocks` wired (`postfx_reset.cpp:174`) but no opener | 0 callers | Decide: wire opener or drop | DELETE or WIRE | MED | D-3 |
| 14 | `legacyFaithful` gates (A/B) | Compat flags (`bldLegacyFaithful()`, `treeAlphaMipBoost` forced 0, etc.) | Deliberate byte-identical-legacy lever for bisect/parity | YES — `master-findings-map.md §4` | The gate mechanism itself | KEEP; DOC-ONLY | HIGH | never |
| 15 | Depth publication chain (B) | `depthhook.cpp` inert stub (`DepthHook_Install/Suspend/Restore/ReleaseResources`) vs live `depthPrepass.cpp` vs `postfx_depth.cpp` consumers vs `GetDepthFallbackTex` alias | Original INTZ depth hook removed; stub kept "so every consumer compiles" (`depthhook.h:8`); prepass became the depth source (`depthPrepass.h:1`) | Stub: 0 callers. Live: `DepthHook_IntzGeneration` (`main.cpp:191`, `main_scene.cpp:610`), `DepthHook_Suspend/Restore` called `chars_render.cpp:351,447` | `depthPrepass.cpp` owns publication (`depthPrepass.cpp:41`) | DELETE dead stub API; KEEP live Intz generation + alias; DOC-ONLY the alias chain | MED | D-2 / D-0 |
| 16 | Lighting/upload family (B/C) | `pipeline_lights.cpp` 316 L, `pipeline_ambient.cpp` 836 L, `main_lights.cpp` 449 L, `chars_ambient.cpp` 581 L, `vehicle_specular.cpp` 726 L + per-caller uploads | Split wave gave each consumer its own uploader; each fix wave added a variant (`pipeUploadLightColorForce` vs `…ForcePS`, `bldUploadAmbient`, retired `GetTimecycleAmbientRaw` chain) | YES — call pairs at `buildingPipe.cpp:1931-1932,2409-2410,3795-3796,3821-3822`; `bldUploadAmbient` `bld_material.cpp:777` | One canonical uploader + per-pipe parameter; per-asset ambient (building/vehicle/ped) stays separate | MERGE upload variants; DELETE retired chain | MED | D-5 |
| 17 | Retired ambient chain (B) | `GetTimecycleAmbientRaw:811`, `GetLightsMult:766`, `UpdateTimecycleLighting:773` (`pipeline_ambient.cpp`) | Old timecycle path replaced by per-frame frozen `GameAmbientThisFrame` (next-lanes row 14) | 0 callers (documented RETIRED, `pipeline_ambient.cpp:38-49`) | `PipelineAmbientFrozenGameAmbient` (`:352`) | DELETE | LOW | D-2 |
| 18 | Orphan light helpers (C) | `uploadLightCol` (`vehicle_specular.cpp:17`), `pipeUploadLightDirectionInv` (`pipeline_lights.cpp:313`) | Leftovers of upload refactors | 0 callers (re-verified) | Row 16 canonical uploader | DELETE | LOW | D-2 |
| 19 | PostFX residue (B) | `postfx.cpp` 352 L residue + 36 `postfx*.cpp` TUs | Split program landed 8-module plan partially — only `postfx_temporal.cpp` extracted; rest still owned by residue (`code-split-map.md §3` note) | YES — `postfx.obj` builds (`vcxproj:271`) | Complete role-TU ownership map | MERGE (finish split; no behaviour) | MED | D-8 |
| 20 | PostFX receipt trios (C) | `FxEntryFrameIsWhite/FxBloomInfoReceipt/FxWhiteFrameReceipt` | Copy-paste receipt emitters superseded by `postfx_wfreceipt.cpp` | **Already removed** (0 hits, verified); live `FxPostEntryFrameIsWhite` `postfx_wfreceipt.cpp:160` → `postfx_fx_post.cpp:129` | — | (done) — close Q46/board row | — | done |
| 21 | WfStage/WhiteFrame/BloomInfo emitters (B) | Bounded receipt emitters duplicated across `postfx_colourfilter_switch.cpp:86-97,317,362-393` and `postfx_colourfilter_modern.cpp:64-708` | Whiteout investigation added probes per pass; each lane added its own arm | YES — receipts are the whiteout test suite | One emitter helper per receipt kind; **contract stays** | MERGE emitters only; NEVER touch the contract | MED | D-8 |
| 22 | Menu dual-frontend (B) | Native (`menu_native.cpp` 4,986 L + `menu_native_bridge.cpp` 1,609 L) + ImGui (`debugmenu_ui.cpp` 2,202 L + `menu_settings` 1,975 + `menu_sections` 1,382 + `menu_presets` 1,222 + `menu_rows` 705) over shared `menu_core.cpp` 798 L = 14,879 L | History: native CMenuManager injection (`menu_inject`, now deleted) → ImGui debug menu → native menu revival; `MenuCore`/`MenuNav` factored as shared core | YES — `[NativeMenu] simplified categories=7 sections=30` (`menu_native.cpp:4866,4914`) | One row model, one settings store, two view frontends max | MERGE row/format/section maps; KEEP both frontends until user picks | MED | D-7 |
| 23 | Menu format triplication (C) | `MenuCore_FormatImGui:430`, `MenuCore_FormatDefault:509`, `MenuCore_FormatNative:536` | Two frontends × evolving row kinds produced three formatters | YES — `menu_core.cpp` | One formatter with a target enum | MERGE | LOW-MED | D-7 |
| 24 | `ModeManager_*` inert facade (B) | Stubs `debugmenu_ui.cpp:1916-1936`; 6 decls in `modeManager.h` never defined | Port seam for a mode-ownership system that was replaced by preset rows | Stubs return `MODE_NONE` while menu renders badges | Preset rows (`presets_table.cpp`) | DELETE facade + UI rows (or port — decision) | MED | D-3 |
| 25 | Tonemap operators (C) | `TonemapLUT.hlsl` operator stages "copied verbatim" from `TonemapPass.hlsl` (`TonemapLUT.hlsl:31-35,66`) | LUT tonemap family added later; bit-exact parity required for operator 0; no shared include used | YES — both compiled (IDR_TONEMAPLUT 269; `[Tonemap]` receipts) | Shared `tonemap_common` include, both entry HLSLs include it | MERGE (byte-verified CSO compare) | MED | D-4 |
| 26 | Shader helper overlap (C) | `PBR_Common.hlsl`, `env.hlsli`, `quality.hlsli`, `microfacet.hlsli`, `CommonMath.hlsl`, `colorSpace.hlsl`, `rage_helpers.hlsli`; reflection ops in `env.hlsli` (16 `reflect`) vs `CarPaint_Reflections.hlsl` | Each shader family grew its own helpers; swarm lanes duplicated operators (GGX/fresnel/reflection decode) | YES — all included by live PS/VS | One helper per operator, proven-identical only | MERGE map first (DOC), then proven-identical operators | HIGH | D-4 |
| 27 | Frozen GTAIV CSO pair (A) | `GTAIVVehicle_ps/vs.cso`, `GTAIVBuilding_ps.cso`, `GTAIVForwardPlus_ps/vs.cso`, `Water_IV.cso` — **no HLSL source** (only `GTAIVBuilding_vs.hlsl`, `VehiclePaint_GTAIV.hlsl` exist) | The IV look was delivered as pre-compiled shaders; source never landed in-tree | YES — resources `IDR_GTAIVVEHICLEVS/PS:220-221`, `IDR_GTAIVBUILDINGVS/PS:233-234` | The CSO pair itself | KEEP-FROZEN, never regenerate; DOC-ONLY provenance | HIGH | never |
| 28 | Config alias names (B) | INI `sunGlare`→field `doglare` (`main_config.cpp:1685-1686`; asm-pinned `skygfx.h:332,1080`), `stochasticTexturing`→`stochastic` (`:1544-1545`), `Modern`→PIPELINE_PBR / `GTAV`→PIPELINE_GTA5 (`:1184,1190`) | Rename waves kept old INI keys alive for user configs | YES — parse + persist both names | Field names canonical; keys stay | DOC-ONLY (alias table) | LOW | D-0 |
| 29 | `ivMode`/`[GTAIV]` legacy aliases (B) | `ivMode`→`ivGradeEnable`; `[GTAIV]` four keys consumed then normalised to `-1` (`main_config.cpp:2052-2070`); `derivePipelineFromPipes` sync removed | IV was a "mode", reworked into an ordinary preset row (master-findings §3 A; overnight Q01-Q10) | YES — `[PresetOwn]` receipts `:2070`; `ADD_IF_MISSING` `:2983-2999` | Preset-owned columns | KEEP aliases; DOC-ONLY | MED | D-0 |
| 30 | Dead config keys (B) | `ivSaturation/ivCurves/ivWater/ivShadows/ivPeds/ivWeather`… `[dead]` rows (`menu_settings.cpp:810-840`) — stored, saved, logged, no consumer | IV grade rework orphaned the keys; rows kept for INI round-trip | Parse/persist only; `ini-key-audit.md`: 186 parsed-but-undocumented, 153 wrong `Parsed In` cells | Docs + one owner per key | DELETE rows+parse or DOC-ONLY (decision per key) | LOW-MED | D-3 |
| 31 | Build tools overlap (C) | `tools/fast_build.py` (canonical) vs `fix_build.py`, `build.bat`, `compile_shaders.bat`, `gen_compile_commands.py`, `_archive/` | Build-tool accretion per wave | Yes (all invoked from docs at various ages) | `fast_build.py` | DOC-ONLY then DELETE stale wrappers | LOW | D-0/D-2 |
| 32 | Dead headers + facade seams (B) | `hooks.h`, `PostFXPipeline.h`, `GrassSystem.h`, `building_materials.h` (351 L ARCHIVED), `pipeline_veg.h`, `chars_render.h` (still PRESENT); Shadows_* 20 dormant entry points (`shadows.cpp:3-8`); `DrawProfilerTab` orphan (`menu_sections.cpp:539`); `particles_gpu.cpp` unwired but compiled | Documented seams (M2/M3 shadow migration, BACKPORT-TODO) vs stale leftovers | Headers: 0 includers (inventory §4; re-verified PRESENT on disk). Shadows facade: deliberate | `shadows-module-design.md` M2/M3 | DELETE dead headers; KEEP-INERT shadows facade until M3; decide profiler/GPU-particles | MED | D-1 / D-3 |

---

## 3. Top 10 highest-value cleanups

Ranked by (value = maintenance risk removed × confidence of evidence) / risk.

1. **DELETE the `defaultFuncs.cpp` legacy PC-pipe trio + `neo.cpp` `#if 0` D3D8 block** (rows 3-4). Zero callers re-verified; the live paths are named in-tree. Trivial, removes a whole competing pipe-creation story.
2. **Tonemap family shared include** (row 25). The only row with a *stated* divergence hazard ("If TonemapPass changes, this file must follow"). Extract verbatim stages to `shaders/include/tonemap_common.hlsl`; gate = CSO byte-compare (or float-identical disasm) for operator 0.
3. **DELETE dead headers + orphan symbols** (rows 11-12, 17-18, 32). `hooks.h`, `PostFXPipeline.h`, `GrassSystem.h`, `pipeline_veg.h`, `chars_render.h`, `building_materials.h` archive; `uploadLightCol`, `pipeUploadLightDirectionInv`, `ZState_DisableDepth`, retired ambient trio. Every one 0-caller-verified.
4. **Lighting upload unification** (row 16). Collapse the `Force`/`ForcePS` call pairs (`buildingPipe.cpp:1931-1932` × 4 sites) + `bldUploadAmbient` into one uploader; per-asset ambient stays. Gate: `[PBR-Ambient]`/`[VehAmbient]`/`[VehSun]`/`[PedLight]` receipt parity at defaults + dawn/night A/B.
5. **Menu formatter/section-map merge** (rows 22-23). One formatter, one section registry; the dual frontend can stay until a single UI wins. Gate: menu parity audit + settings round-trip.
6. **Config dead-key + alias table** (rows 28-30). One documented alias table (kills the 186-undocumented-key debt) and a per-key decision on the `[dead]` iv* rows. Zero behaviour change if parse is kept.
7. **State-family consolidation** (rows 8-10, 13) — biggest LOC win (3,585 L → one module) but **only after** the open probe campaign (MP5/MP6 shadow/state probes) and shadow M2/M3 close. Gate: `[CMP2]`/`[LegacySync]`/`[StateCoh]` receipt matrix identical.
8. **Finish the postfx split + receipt emitter merge** (rows 19, 21). Complete the 8-module ownership for the 352-line residue; merge Wf/Stage/Bloom emitters — contract untouched. Gate: `code-split-map.md §5` P+M+D+B proof.
9. **depthhook stub deletion + depth-chain doc** (row 15). Keep `DepthHook_IntzGeneration` and the `g_ssaoDepthTex` alias; delete the never-called `Install/ReleaseResources` stubs and fix the `debugmenu_theme.h:79-87` contract that promises a post-Reset rebuild (`UI_ImGuiCreateDeviceObjects` is 0-caller — WIRE in `postfx_reset.cpp` or delete).
10. **Docs/board consolidation** (rows 31-32 + §0.1.5). Archive superseded runsheets, mark `next-lanes.md` rows with the MERGE→ID convention (`upgrade-ladder.md:50`), point all build docs at `tools/fast_build.py`. Zero risk, stops stale-row false work.

---

## 4. D-wave plan (low risk → high risk, file-disjoint lanes)

Global gate every wave (all must pass before the wave is DONE):

- **G1 grep gate**: every deleted name re-verified 0 callers *in the same pass*
  (comment-stripped), including header-inline and macro reachability.
- **G2 build gate**: `python tools/fast_build.py --rebuild` green, 0 new
  warnings in touched files (orchestrator runs builds — lanes never build).
- **G3 export gate**: `dumpbin /exports` unchanged; ASI size delta recorded.
- **G4 receipt gate**: default-settings smoke; receipt diff empty except
  names/lines the wave is *allowed* to change (declared per lane).
- **G5 INI gate**: no INI key removed without `ADD_IF_MISSING` migration or a
  documented alias; `skygfx_dbg.log` top tags re-censused after each wave.

### D-0 — Docs/ownership freeze (zero code) — parallel-safe

| Lane | Files (write scope) | Work |
|---|---|---|
| D-0a | `docs/reports/dedupe-architecture-audit.md` (this file) | Ownership map + KEEP-FROZEN list |
| D-0b | `docs/plans/next-lanes.md`, `docs/MASTER-TODO.md` | Mark done/stale rows via MERGE→ID; add D-wave rows referencing this file |
| D-0c | `docs/INI Configuration.md` (or a new alias-table report) | Alias table: `sunGlare/doglare`, `stochasticTexturing/stochastic`, `ivMode/ivGradeEnable`, `[GTAIV]` four keys, pipeline name aliases |

Validation: docs-only review; grep cited lines still resolve.

### D-1 — Dead-TU / dead-header DELETE batch (LOW risk, file-disjoint)

Lanes are disjoint by file; can run in parallel (different editors):

| Lane | Files | Work | Gate |
|---|---|---|---|
| D-1a | `src/rw/defaultFuncs.cpp` | Delete the 0-caller legacy PC-pipe trio; keep live wrappers | G1-G3 |
| D-1b | `src/render/neo.cpp` | Delete `#if 0` D3D8 block (neo.cpp:155-221) | G1-G3 |
| D-1c | headers only: `hooks.h`, `PostFXPipeline.h`, `GrassSystem.h`, `pipeline_veg.h`, `chars_render.h` | Delete (0 includers) | G1 |
| D-1d | `src/render/building_materials.h` | Archive-or-delete (351 L self-ARCHIVED) | G1 |
| D-1e | `src/core/modeManager.h` + `debugmenu_ui.cpp` stub block (row 24) | DELETE facade + MODE badge rows (decision gate first) | G1 + menu smoke |

### D-2 — Orphan-symbol DELETE batch (LOW risk, one file per lane)

| Lane | Files | Work |
|---|---|---|
| D-2a | `src/render/vehicle_specular.cpp` | delete `uploadLightCol` |
| D-2b | `src/render/pipeline_lights.cpp` | delete `pipeUploadLightDirectionInv` |
| D-2c | `src/render/zstate.cpp` | delete `ZState_DisableDepth` |
| D-2d | `src/render/pipeline_ambient.cpp` | delete retired trio (row 17) |
| D-2e | `src/render/state_sync.cpp` | delete `stateContractSyncDeviceFromCache` (or keep-inert) |
| D-2f | `src/render/depthhook.cpp` + `depthhook.h` + `skygfx.h` decls | delete dead stub family; keep `DepthHook_IntzGeneration`, Suspend/Restore (called from `chars_render.cpp:351,447`) |
| D-2g | `src/rw/gta.cpp` (row from inventory §7.1) | optional: prune 18 unused SDK wrappers or keep as SDK table (decision) |
| D-2h | `tools/` | archive stale wrappers (`fix_build.py`, `build.bat`, `compile_shaders.bat`) behind `_archive/` — **recommend only; orchestrator decides** |

Each: G1 per symbol, G2 per file, G4.

### D-3 — Decision seams (MED risk, needs orchestrator call)

| Lane | Files | Decision | Gate |
|---|---|---|---|
| D-3a | `state_txn.cpp` | CE-01 block path: wire opener or delete `stateTxnBeginBlock/SetPass` | receipts `[StateCoh]` stable |
| D-3b | `menu_sections.cpp`/`diagnostics.cpp` | `DrawProfilerTab` + `PfDraw/PfBindPS/PfBindVS`: WIRE a Profiler section or delete all | menu smoke |
| D-3c | `particles_gpu.cpp` + vcxproj | wire Init/flush at water-flush hook or exclude TU like temporal was | G2 + config-on smoke |
| D-3d | `menu_settings.cpp` `[dead]` iv* keys | per-key: keep parse for round-trip or delete | G5; `[IVDeadKey]` log parity |
| D-3e | `debugmenu_ui.cpp:1811` `UI_ImGuiCreateDeviceObjects` | WIRE in `postfx_reset.cpp` post-Reset leg or delete + fix `debugmenu_theme.h:79-87` contract | device-reset smoke |

### D-4 — Shader consolidation (MED-HIGH; visual gate)

| Lane | Files | Work | Gate |
|---|---|---|---|
| D-4a | `shaders/ps/TonemapPass.hlsl`, `shaders/ps/TonemapLUT.hlsl`, new `shaders/include/tonemap_common.hlsl` | Extract verbatim shared stages; both entry files include | **CSO byte-compare** pre/post (fxc rebuild both), `[Tonemap]` receipt parity, one white-frame probe |
| D-4b | `shaders/include/{PBR_Common,env,quality,microfacet,CommonMath,colorSpace}.hlsl` | DOC map of duplicated operators first; merge only proven-identical ones in a second pass | CSO compare per touched entry; visual A/B on vehicle + building |
| D-4c | (never) | — | GTAIV frozen CSO pair untouched |

Serial within D-4 (shared files); D-4a first.

### D-5 — Lighting/upload unification (MED; receipts are the gate)

| Lane | Files | Work |
|---|---|---|
| D-5a | `pipeline_lights.cpp`, `pipelinecommon.cpp`, `skygfx.h` decls | one canonical `pipeUploadLightColor/Direction` with Force/ForcePS flags collapsed |
| D-5b | `buildingPipe.cpp` (4 call pairs), `neo_render.cpp:182`, `vehicle_specular.cpp`, `chars_ambient.cpp` | adopt canonical uploader; per-caller copies removed |
| D-5c | `bld_material.cpp:777` `bldUploadAmbient` | keep as the building ambient owner (it is the canonical), document as such |

Gate: G4 with named receipts `[PBR-Ambient] raw/final/game/floor`, `[VehAmbient]`, `[VehSun]`, `[PedLight]` identical at defaults; dawn/night A/B (the row-14 probe); VehiclePBR tag census unchanged.

### D-6 — State consolidation (HIGH; late, serial, after probes)

Precondition: MP5/MP6 (shadow bias/contract) probes closed; shadow M2 done (M2 landed 2026-12-23 per next-lanes row 38 — verify), M3 scope agreed.

| Lane | Files | Work |
|---|---|---|
| D-6a | `statecontract.h/.cpp`, `state_profiles.cpp`, `state_txn.cpp`, `state_sync.cpp`, `state_internal.h` | one state module; profiles+txn+sync inside; single-writer rules documented in one header |
| D-6b | `zstate.cpp/.h` | fold ZState into the state module (it already routes through `pipeL3Set`) |
| D-6c | `coronaShield.h`, `mirror_internal.h` snapshot structs | shared L1/L2/L3 snapshot struct |
| D-6d | `shadowContract.cpp` `LegacySync` | absorb per shadows-module-design M3 — **not before** |
| D-6e | `pipeline_state.cpp` | remains the L3 device owner; dedupe only proven-identical helpers |

Gate: full `[CMP2]`/`[CMP2-POST]`/`[LegacySync]`/`[StateCoh]`/`[ShadowState]` receipt matrix identical on a fixed-corner run (the row-10 M1 matrix); G2-G3; one clean-exit session.

### D-7 — Menu consolidation (MED; UI smoke gate)

| Lane | Files | Work |
|---|---|---|
| D-7a | `menu_core.cpp` | merge the three formatters behind a target enum |
| D-7b | `menu_sections.cpp`, `menu_rows.cpp` | one section/row-kind registry; delete duplicate rows found by `section check` |
| D-7c | `menu_native_bridge.cpp` | reduce to a thin view adapter; no settings logic in the bridge |
| D-7d | `menu_presets.cpp`, `menu_settings.cpp` | preset step/table duplication → one owner (`presets_table.cpp` canonical) |

Gate: menu parity audit rerun; settings round-trip (save/load/compare); 29-section `section check` clean.

### D-8 — PostFX residue completion (MED; split proof)

| Lane | Files | Work |
|---|---|---|
| D-8a | `postfx.cpp` residue (352 L) | finish role-TU extraction per the 8-module plan; P+M+D+B per `code-split-map.md §5` |
| D-8b | `postfx_colourfilter_switch.cpp`, `postfx_colourfilter_modern.cpp`, `postfx_wfreceipt.cpp` | merge WfStage/WhiteFrame/BloomInfo *emitters* into `postfx_wfreceipt.cpp`; **receipt strings/contracts byte-stable** |

Gate: split proof (partition + multiset + dumpbin + build); receipt diff empty (G4 with zero allowed deltas — the contract is the suite).

---

## 5. What must NOT be deduped (freeze list)

| Item | Why frozen | Evidence |
|---|---|---|
| Vehicle/building **look callback families** (PS2/Xbox/Mobile/leeds/Neo/IV/Modern) | They are the fidelity product; each is a faithful port of a different renderer | `vehiclePipe.cpp:4762-4841` dispatch; AGENTS.md pipeline map |
| **Frozen GTAIV CSO pair** (`GTAIVVehicle_ps/vs`, `GTAIVBuilding_ps`, `GTAIVForwardPlus_ps/vs`, `Water_IV`) | No HLSL source in-tree; bytes are the verified IV look | `resources/cso/`, `resources/resource.h:91-108`; only `GTAIVBuilding_vs.hlsl`/`VehiclePaint_GTAIV.hlsl` have source |
| **Receipt contracts** (`[CMP2]`, `[WhiteFrame]`, `[WfStage]`, `[BldBlack]`, `[VehIV]`, `[LegacySync]`, `[StateCoh]`, …) | The log *is* the regression suite; receipts are the only runtime proof (no test harness) | master-findings-map §3; every fix verified by receipt greps |
| **Byte-verified hook sites** (`HookManager::Add` expectedBytes, chained hooks, asm-pinned `Config.doglare` at offset 12) | A "cleanup" of a hook or struct layout breaks the game silently | `skygfx.h:1080` `static_assert(offsetof(Config, doglare) == 12)`; `sa-expansion-asi-plan.md` hook-migration notes |
| **legacyFaithful parity paths** | They are the byte-identical baseline lever for bisect and vanilla parity | `master-findings-map.md §4`; `treeAlphaMipBoost` forced 0 under the gate |
| **`pipeUploadPBR()` c22/c23 contract** | Manual upload is a documented flat/dark-output bug; the uploader is the contract | AGENTS.md critical shader rules |
| **SM3.0 ceilings** | ps_3_0/vs_3_0 only; shared-include refactors must not push instruction counts or sampler counts over the limit | AGENTS.md; `docs/SM3.0 D3D9 Limits and Restrictions.md` |
| **INI compat aliases** (`sunGlare`, `stochasticTexturing`, `ivMode`, `[GTAIV]` keys, `Modern`/`GTAV` names) | User INI files in the wild; `ADD_IF_MISSING` migration only | `main_config.cpp:1544,1685,2052-2070,2983` |
| **Per-asset ambient owners** (`bldUploadAmbient`, vehicle/ped ambient) | Different data paths (timecycle vs paint vs skin) — only the *upload mechanism* duplicates, not the ownership | `bld_material.cpp:777`, `chars_ambient.cpp`, `vehicle_specular.cpp` |
| **Shadow facade M2/M3 seam** (`Shadows_*` dormant set) | Deliberate migration seam; deleting mid-migration loses the plan | `shadows.cpp:3-8`, `shadows-module-design.md` |

---

## 6. Suggested board rows (for the orchestrator)

1. **D-wave register**: one `next-lanes.md` row per D-wave (D-0…D-8), each citing this file's lane table; lanes file-disjoint per §4.
2. **Wave order enforced**: D-0 → D-1/D-2 (parallel) → D-3 (decisions) → D-4 → D-5 → D-7/D-8 → D-6 last (after probes).
3. **Do not schedule D-6 before MP5/MP6 close** and shadow M3 scope is agreed; state work during the black-mass probe campaign invalidates its evidence.
4. Every delete lane must paste its G1 grep output into the wave report (the
   2026-12-24 inventory going stale in 2 days is the cautionary tale).

---

## 7. Method / reproducibility

- Every "0 callers" claim was re-verified in the 2026-12-26 pass with
  comment-aware grep over `src/`; the `dead-source-inventory.md` (2026-12-24)
  line numbers are cited only where they still resolve — §0.3 lists the rows
  that have since landed.
- Line counts are `wc -l` this pass: `postfx.cpp` 352, state family 3,585,
  lighting family 2,908, menu family 14,879; 36 `postfx*.cpp` TUs on disk.
- Log tag census from `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (current
  run) plus the dispatch-supplied 06:08-run census (VehiclePBR 28,190 /
  CamSwap 14,247 / WheelSpec 2,229 / VehLight 2,192 / VehBlack 2,179 /
  PBR-Ambient 1,412).
- `docs/reports/merge-duplicates.md` does not exist (checked) — this document
  is the first merge/dedupe master.

objective | answer "why duplicates exist" (5 root causes: look-fidelity layering, emergency-fix wrappers, split-wave/swarm copy-paste, compat shims, board drift) + 32-row inventory + top-10 cleanups + phased D-0…D-8 plan with freeze list; verified several dead-source rows already landed (§0.3) so no stale re-work was scheduled | file:line evidence: `vehiclePipe.cpp:547,1118,1318,1650,1862,2422,4452,4762-4841,4850`; `buildingPipe.cpp:73-74,1842,2302,1931-1932,2409-2410,3795-3796,3821-3822`; `defaultFuncs.cpp:130,346,393` (0 callers); `neo.cpp:155-221`; `shadowContract.cpp:1637-1862`; `pipeline_state.cpp:107-152`; state family 3,585 L (`zstate.cpp` 205/statecontract 224/state_profiles 426/state_sync 190/state_txn 593/pipeline_state 1,947); `coronaShield.h:54-57`, `mirror_internal.h:56-58`; `depthhook.h:8`, `depthPrepass.cpp:41`, `chars_render.cpp:342,351,447`, `main_scene.cpp:610`; `pipeline_ambient.cpp:38-49,352,766,773,811`; `vehicle_specular.cpp:17`; `pipeline_lights.cpp:313`; `postfx.cpp` 352 L + 36 TUs; `postfx_wfreceipt.cpp:160`→`postfx_fx_post.cpp:129` (trio removed, 0 hits); `menu_core.cpp:430,509,536`; menu family 14,879 L; `TonemapLUT.hlsl:31-35,66`; frozen CSO `resources/resource.h:91-108`; `main_config.cpp:1544-1545,1685-1686,1184,1190,2052-2070,2983-2999`; `menu_settings.cpp:810-840`; `skygfx.h:332,1080` | status: docs written, no source touched

Fix type: docs | Duration: 2026-12-26T00:15:00Z-2026-12-26T00:32:00Z | Files: docs/reports/dedupe-architecture-audit.md
