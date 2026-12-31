# Master findings map — stabilization campaign (Dec 22–25, 2026)

Sources (read): `docs/reports/overnight-run-report.md`, `morning-probe-checklist.md`, `iv-preset-defect-map.md`, `iv-mode-rework-plan.md`, `iv-vehicle-crash-analysis.md`, `iv-vehicle-black-body-analysis.md`, `iv-building-black-analysis.md`, `ped-gray-iv-analysis.md`, `class-b-shadow-blob-analysis.md`, `class-g-chroma-noise-analysis.md`, `shadow-black-analysis.md`, `rw-deferred-state.md`, `whiteout-timeline.md`, `whiteout-2346-rootcause.md`, `night-glow-band-analysis.md`, `sparkle-dots-iv-analysis.md`, `angel-sparkle-dots.md`, `cop-cyan-trim-analysis.md`, `tree-edge-speckle-analysis.md`, `foliage-art-direction-mission.md`, `motion-blur-threshold-analysis.md`, `state-sync-extended-audit.md`, `leak-audit-*.md` (22), `hardening-*.md` (3), `water-const-reuse-fix.md`, `docs/plans/next-lanes.md`, `docs/MASTER-TODO.md`. No code/INI edited.

## 1. One-line timeline (campaign)

- **2026-12-22**: crash/whiteout/black-mass triage begins; RW deferred-state + state-contract doctrine captured (`rw-deferred-state.md`, `whiteout-timeline.md`, `shadow-black-analysis.md`).
- **2026-12-23**: IV mode/preset split audited; shadow composite/state-sync receipts hardened; motion blur/whiteout receipt work; tree/corona/trim analyses.
- **2026-12-24 06:10–07:15Z (overnight queue Q01–Q66)**: IV rework audit fixes, log-flood cuts, watchdog/crash hardening, Q50–Q53 state-sync bias columns, 10 leak audits + follow-up hardening, build 2,894,336 B (`overnight-run-report.md`).
- **2026-12-24 09:36–09:52Z (final pass)**: Q14/Q24/Q26/Q30/Q41/Q43 closed, 11 more leak/hardening reports, Q65 final build green (`--fastest`, 96 CSOs, 0 failed), ASI **2,948,608 B @ 2026-12-24 09:51:42Z**; no game run (`overnight-run-report.md` §8, `MASTER-TODO.md`, `next-lanes.md`).
- **2026-12-25 (role map recorded)**: DeepSeek v4.1 = lead programmers (code); MiMo 3.6 Pro (MiMo-V2.6-Pro) = senior art director (art); GLM = scaffolding/organising/HR; orchestrator = guide/patching.

## 2. Master defect table

| Class | Symptom | Root cause (one line) | Fix (file:line) | Verification / evidence | Status |
|---|---|---|---|---|---|
| A (IV identity) | IV preset/mode ownership drift; `[GTAIV]`/`ivMode` shadowed preset | Hard-wired IV mode + alias precedence + derivePipeline ivMode sync | `src/core/main_config.cpp:2739-2747` (Q01 alias ADD_IF_MISSING), `:2851` `[Config] resolved`; `src/render/iv_mode_modular.*`/`iv_mode.cpp` deleted; `ivMode`→`ivGradeEnable` (`iv-mode-rework-plan.md` Waves 1-6) | Build green 2,860,544 B (05:44Z); `overnight-run-report.md` §2.1 Q01-Q10; no live preset-load run | FIXED-UNVERIFIED |
| A (preset apply) | Preset columns not fully applied/reset | Missing `c->preset` reset / incomplete column coverage | `src/core/presets_vanilla.cpp:39` (Q03), `src/core/presets.cpp` (Q02), `src/core/menu_presets.cpp:34-36` (Q05) | Q02/Q03 reports: 24/24, 32/32 columns; source grep | FIXED-UNVERIFIED |
| B (shadow blob/slab) | Pure-black stencil-shadow polygon / dither blobs | Composite alpha healthy (23/255) but device/state drift: volume blend no-op fixed; stored-shadow decal pass (`0x708300/0x70A960`) unsynced + stage-0 alpha/combine/blend drift; RW deferred-state read before flush misled probe | LegacySync + state-contract work: `src/render/shadowContract.cpp:1707-1722` `[CMP2]` pending-paired (Q33), `:2716` LegacySync reconcile, `:284,1061-1084` bias columns (Q53); `src/render/state_txn.cpp:401` flush owner (Q35); `src/render/pipeline_state.cpp:107-152,436,560-576` alpha-exit/flush-pin (Q36); `sunShadow.cpp:525-562` bias helper (Q39) | `class-b-shadow-blob-analysis.md`, `shadow-black-analysis.md`, `rw-deferred-state.md`; compile/static only | FIXED-UNVERIFIED (visual) |
| C (shadow/stored dark) | Stored-shadow / shadow composite darkening drift | RW cache vs device desync; legacy blend/Z/alpha drift outside synced pass | `shadowContract.cpp` LegacySync `[ShadowDark]` receipts (`:955`), `[CMP2-POST]`; `state_profiles.cpp`/`state_txn.cpp` extended sync (Q50-Q53) | `shadow-black-analysis.md`, `state-sync-extended-audit.md`; no runtime A/B | FIXED-UNVERIFIED |
| D (ped gray/white) | IV peds flat gray/white mannequins, textures bound | Stage-0 FFP combine left `SELECTARG2(DIFFUSE)` (texture ignored) after default/dual draw; ped resync repaired bind but not combine | `src/entities/chars_texture.cpp` `chars_pedStage0ForceCombine()` / `chars_PedStage0Resync` (ped-gray report); `src/core/main_scene.cpp` `sceneStage0RestoreCanonical()` after `D3D9RenderDefault_DUAL` | `ped-gray-iv-analysis.md` (log `[CMP2-POST] cop=3 ca2=0`, `[SfStage0]`, `[PedWhite]`); build receipt in report; runtime confirm pending | FIXED-UNVERIFIED |
| E (IV vehicle crash) | Silent vanish on first `[VehIV]` receipt, no dump (`__fastfail`/GS) | `Get*ShaderConstantF` wrote 2 registers (8 floats) into 4-float stack buffers (`vsC19/psC19`) | `src/render/vehiclePipe.cpp` widened c19/c20 readback to `float[8]`, SEH fences `vehIvFencePre/Draw/Fx`, `[VehIVpre/draw/fx/fault]` receipts | `iv-vehicle-crash-analysis.md`; `--fastest` exit 0, ASI 2,865,664 B | VERIFIED (build) / runtime pending |
| F (IV vehicle black body) | LSPD cruiser body near-black; taxi OK | Paint-term starvation: cop P1 black sentinel kept as matCol=0 (IV halving keeps 0), env/IBL/base terms collapse; secondary NaN/Inf FX c22/c23 sparkle risk | `vehiclePipe.cpp` IV surfProps restore + VehBlack gate (`:3727`), CopTrim/envEff handling; `vehicle_specular.cpp` CopTrim/material classify; hardening (`vehicle_state.cpp:835-862` SEH) | `iv-vehicle-black-body-analysis.md`, `iv-preset-defect-map.md`; receipts `[VehBlack]`, `[CopTrim]`, `[IVSurfRestore]`; visual pending | PARTIAL / FIXED-UNVERIFIED |
| G (magenta/chroma wall) | Magenta/pink blocks, sign chroma, NODEPTH blended walls | Mixed: deferred-additive sprite leak promoted alpha sprites; TAC_OPAQUE alpha-carrying surfaces forced `ALWAYS`; detail/splat selection had no surface gate; false receipts/ring starvation hid evidence | `spriteFlushShield.cpp:986-1130` additive reassert narrowed to blend-ON SRCALPHA/INVSRCALPHA exit shape (SP_Faded cloudalpha preserved); `buildingPipe.cpp:948-963` L3 blend pin, `:4545-4560` `bldTacOpaqueAlphaGuard` (Q30, default 1); `bld_variants.cpp:170-178,44-95` `bldSplatTerrainOnly` + receipt (Q24); `bld_receipts.cpp` ring/one-shot fixes (Q25/Q27/Q31/Q14) | `sparkle-dots-iv-analysis.md`, `angel-sparkle-dots.md`, `class-g-chroma-noise-analysis.md`, `class-g-splat-gate-code-proof.md`, `iv-preset-defect-map.md`; static/build proof only | PARTIAL / FIXED-UNVERIFIED |
| G2 (night glow band / square outlines) | Night low-cloud glow dots/square outlines | Quiet flush `0x715EFB` (`CClouds::RenderBottomFromHeight`, cloudmasked, SRCALPHA/INVSRCALPHA) misclassified as deferred additive ONE/ONE | `src/render/spriteFlushShield.cpp` classify `0x715EFB` as `cloudalpha` → `SP_Faded` (keep authored alpha) (`night-glow-band-analysis.md` §3) | `night-glow-band-analysis.md` (exe 0x7154B0/0x715EFB decode + log `[SfFlushAddSum]`); no night run post-fix | FIXED-UNVERIFIED |
| H (tree edge speckle) | Canopy dotted/ring lattice on foliage alpha | Fixed FFP alpha ref 100/255 inside leaf alpha distribution + no mip compensation; TreeAlpha PS unbound at profile 0; FADED blend double-blends fringe | `src/render/treeWind.cpp` receipts/bind/profile logic; `shaders/ps/TreeAlpha.hlsl` + Q28 `treeAlphaMipBoost` (`main_config.cpp:2388-2390,2713,3423`, default 0, legacyFaithful forces 0); sampler/alpha policy in `buildingPipe.cpp` | `tree-edge-speckle-analysis.md`, `foliage-art-direction-mission.md` (`[TreeRoll]`, `[TreeAlpha]`); A/B pending (MP4) | FIXED-UNVERIFIED |
| I (whiteout / tonemap) | Full-frame white/gray wash after cutscene/normal play | Probe shows `in` normal but `out` white (`p99=0.992`) after tonemap; tonemap math cannot produce it from 8-bit input; suspects: post-tonemap lens passes bad stage-0/frontbuffer desync, blend/state leak, bloom-mip-create frame | Receipt/instrumentation plan; `FxFramePass`/frontbuffer mark fixes in tree (per `whiteout-2346-rootcause.md`); pass guards in postfx hardening lanes | `whiteout-timeline.md`, `whiteout-2346-rootcause.md` (`[WhiteFrame]`, `[Tonemap]`, no D3D errors); root cause not runtime-proven closed | OPEN (instrumented) |
| J (motion blur heavy/stuck) | Heavy/full-frame smear at speed | `effectiveStrength`/speed ramp permissive; width-only maxBlurUV anisotropy; fullF=1 on normal frames in bad cases | Motion-blur threshold/early-out analysis + `[MBOut]` receipts (`motion-blur-threshold-analysis.md`, `postfx_temporal.cpp:881+`); next-lanes notes "motion blur fixed" (no dedicated closure report) | `motion-blur-threshold-analysis.md`; visual/receipt confirmation pending (T12/MP visual slate) | FIXED-UNVERIFIED |
| K (cop/taxi cyan trim) | Pale-cyan/cream trim patches on LSPD/taxi | Unpainted near-white non-marker `SURFACE_CAR_BODY` treated as paint; envEff=1 + cyan IBL mirrored on white trim | `src/render/vehiclePipe.cpp` CopTrim classify (paint marker + near-white opaque BODY) → `SURFACE_CAR_MATTE`, `envEff=0`; bounded `[CopTrim]` | `cop-cyan-trim-analysis.md` (asset+log evidence); build 2,866,688 B; visual pending | FIXED-UNVERIFIED |
| L (log flood / FPS collapse) | 54.6 MB/9.3 min, ~710 lines/s, 11 FPS | Per-frame/per-draw receipts (`PedAmbient`, TACveh, VehiclePBR, BldDedup, WallDepth, TreeAlpha) | `src/entities/chars_ambient.cpp:146-157,262-277` (Q12); `treeWind.cpp` dedupe/summaries (Q13); `vehiclePipe.cpp` `vehReceiptGate` (Q19); `vehicle_state.cpp`/`texalpha.cpp` TACveh/PBRConst flood cut v2; `coronaShield.cpp`/`spriteflush_consensus.cpp` (Q22/Q23); `diagnostics.cpp` 16 MB cap + `[LogVol]` (Q15) | `overnight-run-report.md` §2.3/§5; no post-fix volume run | FIXED-UNVERIFIED |
| M (hang false positive / crash handling) | Watchdog hang dumps on unfocused window; post-crash second dump risk | Watchdog treated focus-idle as hang; no fault-seen suppression | `src/core/crashhandler.cpp:70,314,736,923-932,1153-1175,1242` (Q17/Q18, `reason=focus/fault`, `eip/top=`); `diagnostics.cpp` cap/archive (Q15) | `hang-2026-12-24-060829.md`, leak-audit-diagnostics-crash; MP12 pending | FIXED-UNVERIFIED |
| N (state sync / RW deferred) | Render-state drift, stale alpha/bias/stencil proofs | RW 3.6 deferred `pending[]` dirty list not flushed at boundaries; L1/L2/L3 single-writer violations; missing bias/stencil columns | `rw-deferred-state.md` model; `statecontract.h:125-128` `SC_COUNT=32` (Q50); `state_profiles.cpp:7-13` profile table (Q51); `state_txn.cpp:96-235` masked ext capture (Q52); `shadowContract.cpp` bias override + `[CMP2]` pending pair (Q33/Q53); `pipeline_state.cpp` epoch-wrap/device-change invalidation (leak audit) | `state-sync-extended-audit.md`, `rw-deferred-state.md`, overnight-report §2.5/§4; runtime receipts pending (MP5/MP6) | FIXED-UNVERIFIED |
| O (leaks/refcount/fault cleanup) | Handle/refcount/state leaks across render/postfx paths | Missing Release/restore on fault/device-loss/reset paths; unguarded out-ptrs; duplicate attach | 26 leak/hardening reports (see §4) across postfx/env/mirror/water/rw/texdb/depth-sunshadow/pipeline_state/diagnostics/sprite-corona/chars/forwardplus/core-hooks/vehicle/neo/etc. | Static+compile proof per report; no runtime leak observation | FIXED-UNVERIFIED (static suite complete) |

## 3. Per-defect evidence chain (how it worked)

### A. IV preset/mode identity
- **Evidence chain:** `iv-rework-audit.md` found dual ownership (`ivMode` + `[GTAIV]` aliases + derivePipeline sync) and menu snapshot hazards. Overnight Q01/Q05-Q10/Q02-Q04 closed alias precedence, preset row completeness, INI doc citations, and added `[Config] resolved` receipt (`main_config.cpp:2851`).
- **Mechanism:** GTA IV becomes an ordinary preset row (bp=2 vp=9 cf=7 grade=1); `ivMode` renamed to grade enable (`ivGradeEnable`); `[GTAIV]` keys migrate to normal fields then normalise to inert `-1`; `derivePipelineFromPipes` no longer re-syncs mode. Result: selecting IV preset applies columns like any other preset; no façade/snapshot.

### B/C. Shadow black blob / composite darkening
- **Evidence chain:** `shadow-black-analysis.md` decoded exe composite (`0x711519-0x7116D8`, alpha from vertex colour only, 50*strength>>8). `class-b-shadow-blob-analysis.md` showed `[CMP2]` alpha healthy (19-39/255) but probe read pre-flush RW-deferred state; volume blend became no-op while stored-shadow decal passes (`0x708300/0x70A960`) and stage-0 alpha combine remained unsynced suspects.
- **Mechanism:** Fix is not "raise alpha" but restore correct blend/combine/state ownership. RW deferred flush + LegacySync reconcile (`shadowContract.cpp`) + L3 pin/alpha-exit restore (`pipeline_state.cpp`, `state_txn.cpp`) prevent stale ZERO/ONE or SELECTARG2/combine leaks from making composite/decal draws opaque black. Runtime still unproven.

### D. Ped gray/white mannequins
- **Evidence chain:** `[CMP2-POST]` showed live stage0 `cop=3 ca2=0 aop=3 aa2=0` (SELECTARG2/DIFFUSE). `[PedWhite]`/`[SkinMat]` proved texture bound; `[DefCB]` showed no pixel shader (FFP path) — so combine discarded texture.
- **Mechanism:** `chars_pedStage0ForceCombine()` forces canonical MODULATE(TEXTURE,DIFFUSE) for color+alpha via RW cache + raw D3D9 on diff; `sceneStage0RestoreCanonical()` restores after untextured dual draw. Gated by `legacyFaithful`/`pedTexResync`, preserving bisect lever.

### E. IV vehicle silent vanish (crash)
- **Evidence chain:** last line `[VehIV] n=0 ...` then silence, no `[VehIVpost]`, no VEH/minidump. Code read showed `GetVertexShaderConstantF(19, vsC19, 2)` writing 8 floats into `float[4]`.
- **Mechanism:** Stack corruption tripped `/GS` `__fastfail` (bypasses VEH). Fix widens buffers to `float[8]` (c19+c20 pair) and logs real c20. SEH fences (`vehIvFencePre/Draw/Fx`) contain future faults and emit `[VehIVfault]`.

### F. IV vehicle black body
- **Evidence chain:** `[VehBlack]` showed `matCol=(0,0,0) base=0.003` on copcarla P1/grunge panels; taxi white markers survived. `[CopTrim]`/paint-marker classification separated trim from body paint.
- **Mechanism:** Black sentinel/marker misclassification starves paint term (`out = tex * lit * matCol`). Fix direction/landed guards: preserve real surfProps for non-marker near-white trim, force `envEff=0` for trim matte route, restore IV surfProps, SEH-guard texture-size probe, finite guards for FX params. Residual: true cop P1 black-sentinel policy/IBL bind still needs runtime probe.

### G. Magenta wall / sparkle dots
- **Evidence chain:** `[FlushDraw]`/`[SfFlushAddSum]` showed quiet-window alpha/FVF sprites forced to additive ONE/ONE; `[WallDepth]`/`[BldTACRoll]` showed NODEPTH/TAC_OPAQUE alpha-carrying paths; class-G proof excluded splat R1 for named materials but CPU surface gate was absent.
- **Mechanism:** Additive reassert now only triggers for blend-ON + SRCALPHA/INVSRCALPHA + ADD exit-restore shape, so alpha sprites keep alpha blend. L3 blend pin keeps device ALPHABLENDENABLE aligned to cache for opaque TAC_OPAQUE. `bldTacOpaqueAlphaGuard` (default 1) prevents alpha-carrying opaque surfaces from using ALWAYS test; `bldSplatTerrainOnly` gates splat/detail to terrain when enabled.

### G2. Night cloud glow band
- **Evidence chain:** Exe decode identified `0x715EFB` as `CClouds::RenderBottomFromHeight` flush (cloudmasked, authored SRCALPHA/INVSRCALPHA, ZWRITE off). Log showed same caller forced to ONE/ONE by deferred additive reassert.
- **Mechanism:** Classify that caller as `cloudalpha`/`SP_Faded` so authored alpha blend is preserved; additive ONE/ONE remains for real additive producers.

### H. Tree edge speckle
- **Evidence chain:** `[TreeRoll]` showed `at=5@100`, `fmt=21`, `lv=1`, `smp=3/3/2/0.00`, `psBind=0` (TreeAlpha unbound), foliage alpha means straddling ref 100/255.
- **Mechanism:** Fixed ref clips soft alpha fringe into lattice. `treeAlphaMipBoost`/profile path provides mip-aware effective ref (`effRef = ref / min(1 + k*mip, max)`), default off for byte-identical baseline; receipt tags prove bind/profile/ref decisions.

### I. Whiteout
- **Evidence chain:** `[WhiteFrame]` probes: input normal, output white; tonemap ACES2.0 with logged exposure cannot map 8-bit input to out p99 0.992. HeightFog/SSSA/IVGrade off; GodRays bounded/additive; motion blur average; CA/Grain/post-tonemap frontbuffer path suspect.
- **Mechanism:** Likely post-tonemap lens/frontbuffer/state bind desync (unbound stage0 white texel or wrong RT) rather than tonemap math. Current tree adds FxFramePass/receipt instrumentation; no runtime closure.

### J. Motion blur
- **Evidence chain:** receipts/logs showed high linear velocity + fullF=1 producing heavy blur; shader/C++ early-outs too permissive and width-only UV clamp anisotropic.
- **Mechanism:** Raise/shape early-outs by effective pixel blur and make clamp isotropic in pixel space; `[MBOut]` receipts expose drew/skip/strength/camPx for verification.

### K. Cop cyan trim
- **Evidence chain:** DFF/material evidence: cop/taxi trim is literal-white non-marker over `vehiclegeneric256`; paint markers only P1/P2. Log showed white matCol trim routed as body.
- **Mechanism:** Classify raw colour via `VehShaders_ClassifyPaintMarker`; only BODY marker is paint. Opaque near-white non-marker BODY becomes `SURFACE_CAR_MATTE` with `envEff=0`, removing cyan env mirror while preserving real paint panels.

### L. Log flood
- **Evidence chain:** `run-0608-triage.md` census: 405k lines/9.3 min, PedAmbient 54.9%.
- **Mechanism:** Replace per-frame/per-draw prints with transition/on-change/first-N/summary windows (`GetTickCount` 2-10 s), plus 16 MB cap and `[LogVol]` telemetry. Runtime volume reduction still unmeasured.

### M. Watchdog/crash
- **Evidence chain:** hang dump during WinMain idle when unfocused (`hang-2026-12-24-060829.md`).
- **Mechanism:** Watchdog suppresses focus-idle hangs (`reason=focus`) and post-fault second dumps (`reason=fault`), records `eip/top` for real hangs; dump handles/SEH fenced.

### N. RW deferred state / sync
- **Evidence chain:** `rw-deferred-state.md` documented `pending[]`/dirty-list and pre-flush probe hazard; state-sync audit identified missing bias/stencil columns.
- **Mechanism:** Single flush owner (`stateTxnEnd`/resync), pending-paired receipts, extended SC columns (bias 30/31, `SC_COUNT=32`) captured/applied via profile table + masked side table; epoch-wrap/device-change invalidates stale L3 proofs.

### O. Leak/refcount hardening
- **Evidence chain:** 26 audit/hardening reports over postfx/env/mirror/water/rw/texdb/depth/sunshadow/pipeline_state/diagnostics/sprite/corona/chars/forwardplus/core-hooks/vehicle/neo.
- **Mechanism:** AddRef/Release balance, `__finally`/SEH ownership for COM surfaces/textures, null/out-param guards, idempotent attach latches, reset/device-loss cleanup, and state restore. Static+compile complete; no runtime leak observation.

## 4. Cross-cutting mechanisms

- **RW 3.6 deferred dirty list + L1/L2/L3 doctrine:** RW queues render-state writes in `pending[]` and flushes before draw (`rw-deferred-state.md`). L1=RW cache, L2=shadow/contract, L3=device. Rules: single writer per moment; do not trust pre-flush device reads as authored state; flush at owned boundaries (`state_txn.cpp`), then pin/restore via profiles (`state_profiles.cpp`, `pipeline_state.cpp`).
- **LegacySync:** Reconciles legacy RW state before/after sensitive passes (shadow composite, alpha exit) and emits `[LegacySync]`/`[CMP2]` receipts; prevents stale cache/device split from surviving pass boundaries.
- **Stage-0 combine / SELECTARG2 leaks:** FFP stage-0 combine can ignore texture (`SELECTARG2 DIFFUSE`) while texture is bound — invisible to PS paths but fatal for fixed-function peds/default draws. Fixes force canonical MODULATE and restore after untextured draws.
- **Additive vs normal-alpha sprite blending:** Deferred/quiet sprite flushes can inherit wrong blend. Safe rule: reassert additive only for known additive producers or exact exit-restore normal-alpha shape; cloud-bottom `0x715EFB` must remain `SP_Faded` (SRCALPHA/INVSRCALPHA).
- **Tonemap/whiteout:** Output white can come from post-tonemap/fullscreen lens pass state (stage0 bind/frontbuffer/RT mismatch) even when tonemap input is normal; probes must compare `in` vs `out` and stage receipts.
- **IV as ordinary preset:** IV is not a mode. Preset row owns pipes/filter/grade columns; aliases migrate legacy keys but do not override preset-owned columns (`[PresetOwn]`).
- **legacyFaithful:** Compatibility gate that forces old behavior/zeros new levers (e.g. `treeAlphaMipBoost`, splat/TAC/eded/wind guards). New fixes must preserve byte-identical default/legacy paths and be explicitly gated.

## 5. Still open

- **Morning probes MP1–MP14 not run** (no game run in overnight/final window): MP1 IV preset load/round-trip, MP2 class-G chroma arms, MP3 magenta receipts + `bldSplatTerrainOnly`, MP4 tree alpha A/B, MP5/MP6 shadow bias/contract, MP7 sunShadow A/B, MP8 block-grid, MP9 white capture, MP10 Renewed120 gate, MP11 log volume/FPS, MP12 hang suppression, MP13 corona cone, MP14 yellow markers (`morning-probe-checklist.md`).
- **Runtime-unverified fixes:** all rows marked FIXED-UNVERIFIED in §2 (ped combine, IV crash-in-wild, black body, sparkle/magenta, night band, tree speckle, whiteout path, motion blur, cop trim, log-volume reduction, watchdog, state-sync columns, leak hardening).
- **Sparkle-dots residual:** primary deferred-additive promotion narrowed; secondary risks remain (IV FX env/spec null-bind/additive state, corona depth persistence) per `sparkle-dots-iv-analysis.md` / `angel-sparkle-dots.md`.
- **Docs/runtime residuals:** INI key-audit debt (186 parsed-but-undocumented, 153 wrong `Parsed In` cells, `ini-key-audit.md`/MASTER-TODO row 93); epoch-wrap external consumers (`buildingPipe.cpp`/`main_scene.cpp`) row 94; detach/teardown residuals row 95; `morning-probe-checklist.md` tree-state table predates Q24/Q26/Q30/Q43 landings (caveat in overnight-report §8.4).
- **No code row open** per `next-lanes.md`/`MASTER-TODO.md` at 09:52Z; remaining work is probes + non-code debt.

## 6. Contradictions / notes

- **Resolved by time:** `overnight-run-report.md` §3 lists Q14/Q24/Q26/Q30/Q41/Q43/Q65 open at 06:55Z, but §8 (09:52Z) marks them DONE with source/file:line evidence. Final board/MASTER-TODO agree with §8.
- **Stale checklist snapshot:** `morning-probe-checklist.md` §5 says `bldSplatTerrainOnly`/`bldTacOpaqueAlphaGuard` 0 hits at 06:55Z; later reports/code show them present (Q24 default 0, Q30 default 1). Checklist itself warns to grep before probing.
- **Status language:** many reports say "Fix/FIXED" after build/static proof but no in-game run; this map marks them FIXED-UNVERIFIED unless runtime evidence exists.
- **Motion blur:** `next-lanes.md` notes "motion blur fixed" but no dedicated closure report; analysis report remains docs-only candidates — treat as FIXED-UNVERIFIED.

## 7. Role map (recorded 2026-12-25)

- DeepSeek v4.1 = lead programmers (code).
- MiMo 3.6 Pro (MiMo-V2.6-Pro) = senior art director (art).
- GLM = scaffolding / organising / HR department.
- Orchestrator = guide / patching between.