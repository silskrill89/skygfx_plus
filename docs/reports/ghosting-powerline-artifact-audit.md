# Ghosting + Power-Line Artifact Audit (READ-ONLY)

- Date: 2026-12-27
- Scope: root-cause audit only. No source/shader/INI edits, no build/taskkill, no `E:\games` writes.
- Evidence (log): `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (14,743,420 B, mtime 00:21:54, session pid 15304; timestamps 23:32:24–23:39:17 in-file).
- Evidence (screenshots): newest `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_*.jpg` inspected by mtime (2026-12-27 01:07–01:13, incl. `jMNVGnU4HM`, `3in2CC1yc3`, `ApZgLk08PI`, `NQptzdoMeM`, `F2sJvVuE16`, `teIW0TaMlg`). PIL crops saved for human review: `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\ghost_01_full.jpg`, `ghost_02_center.jpg`, `ghost_03_full.jpg`, `wire_01_fulltop.jpg`, `wire_02_mid.jpg`, `wire_03_upper.jpg`. **Image viewing unavailable in this agent runtime (model has no image input), so pixel-level artifact appearance is inferred from code+log, not visually confirmed.**
- Evidence (config): `E:\games\gtasa_skygfx_plus\skygfx.ini:269-270` (`ssaoTemporalBlend=0.100000`, `ssaoTemporalEnable=0`).

## 1) "Partial weird GREY GHOSTING in places" — root cause (ranked)

### G1 (HIGH, confirmed active in this log) — VCS radiosity trails / Blur_VCS frame persistence
- **What log shows:** `[RadOut] path=VCS lim=80 int=38 res=1 bf_lim=40 bf_comp=127 fb=0514F0C8 clamp=0` repeats every frame window (e.g. `skygfx_dbg.log:3000,3506,3980,4349,4803,5209,5581,5966,6359`; also `[Radiosity_VCS] targets 256x128, composite screen 1920x1080` at `:2491-2492`).
- **Why it ghosts:** `postfx_radiosity_body.cpp:88-93` routes to VCS when `config->vcsTrails && !legacyFaithful` (`Radiosity_VCS` then `Blur_VCS` when `colorFilter==COLORFILTER_VCS`). `postfx_radiosity_vcs.cpp:21-22,132-136` keeps two persistent targets (`vcs_radiosity_target1/2`) across frames (only recreated on size/res change, `:253-277`). Per frame it copies current frame scaled to 256x128 (`:320-334`), applies REVSUBTRACT bright-delta threshold (`:337-342`), then runs 4 blur ping-pong iterations that read previous blurred content and additively accumulate (`:345-387`, `SRCBLEND=ONE/DESTBLEND=ONE`). The blurred result remains in `fb2` and is composited additively **twice** (`:392-407`, comp factor clamped to 127 per draw). This is an intentional trail/afterimage accumulator; moving bright regions leave a decaying veil. `Blur_VCS` (`postfx_radiosity_vcs.cpp:448-599`) adds a second persistence path: it blends current frame with `lastFrameBuffer` (previous frame) at fixed factor 32/255 (`:558-567`) then saves current into `lastFrameBuffer` (`:578-585`) — classic frame-feedback ghost.
- **Why "grey":** additive blurred residue / low-alpha feedback reads as grey/dirty veil (not a hard colored sprite), especially over mid/dark surfaces; two additive composites (`:404-407`) amplify it.
- **Status vs prompt:** prompt states "vcsTrails=0 now live" (user INI toggle). This log proves VCS was ON in the captured session (`lim=80 int=38`). So G1 is either the observed ghost in that session, or recently user-disabled; needs runtime verify on current INI.
- **Fix proposal (file:line, INI-first):**
  - INI/live test (no rebuild): set `vcsTrails=0` (and verify `[RadOut] path=VCS` disappears). If trails desired, lower `trailsIntensity`/`trailsLimit` (both clamped 0..255 in code, `postfx_radiosity_vcs.cpp:227-231`).
  - Code fix option A: when `vcsTrails` is on, add explicit history decay (clear/attenuate `vcs_radiosity_target1/2` each frame before blur, or multiply by decay) in `CPostEffects::Radiosity_VCS` (`postfx_radiosity_vcs.cpp:320-387`).
  - Code fix option B: reset VCS targets/history on camera cut / large camera delta (no current cut invalidation) near `postfx_radiosity_vcs.cpp:253-277`.
  - Code fix option C (Blur_VCS): reduce/remove fixed 32/255 previous-frame blend `postfx_radiosity_vcs.cpp:564-566` or gate behind trails/debug; it is always active in VCS colorfilter path (`postfx_radiosity_body.cpp:91-92`).
- **Risk:** low for INI disable. Medium for code decay changes (changes intended VCS look).

### G2 (MEDIUM) — SMAA temporal resolve history ghosting
- **What log shows:** `[SMAAHist] pass3 vel=1F08BA00 prevDepth=19C1D718 copyFrame=...` (`skygfx_dbg.log:1556,2744,3340,3814,4327,4779,5186,5559,5944,6337`) — temporal pass3 ran with velocity + prevDepth available and saved history.
- **Why it can ghost:** `postfx_smaa_pass.cpp:678-847` runs temporal when shader/prevFrame/velocity available and not paused; `blendStrength = g_smaaHistoryValid ? 0.4f : 1.0f` (`:760`) and `maxHistClamp=1.0` (`:799`) so at rest ~60% history is retained (by design, comment `:751-759`). Shader `shaders/ps/SMAA_Temporal.hlsl:158-166` computes blend floor at `params.x`; `:135-147` increases history retention at screen edges during motion (`edgeScale = 1.0 - 0.35 * radial * vel`). Reprojection uses velocity (`:149-172`) and depth rejection (`:174-206`) but depth rejection is heuristic (`disocclusionThreshold=0.05f`, `postfx_smaa_pass.cpp:814`) and only applies when depth is valid/non-sky; thin/subpixel/high-contrast edges and velocity mismatches can leak history.
- **Status:** active in this log. More likely "edge/object trailing" than a uniform grey veil; could be perceived as grey ghosting around geometry.
- **Fix proposal (file:line, INI-first):**
  - INI/live test: set `velocityBufferEnable=0` to force SMAA pass3 skip and history invalidation (`postfx_smaa_pass.cpp:678,863-868,902`) as an isolation test; or disable SMAA (`smaaEnable=0`) to compare.
  - Code: expose SMAA temporal strength/clamp as INI or raise rest `blendStrength` (e.g. 0.55–0.7) in `postfx_smaa_pass.cpp:760`; reduce edge-history bias in `shaders/ps/SMAA_Temporal.hlsl:145-147`; invalidate history on camera cut/teleport (not currently done except missing-velocity/menu paths, `postfx_smaa_pass.cpp:854-903`).
- **Risk:** medium (changes AA stability/shimmer).

### G3 (LOW for "ghosting", ruled out by config) — SSAO temporal
- **Evidence:** INI `ssaoTemporalEnable=0` (`E:\games\gtasa_skygfx_plus\skygfx.ini:270`). C++ forces temporal weight to 0 when disabled/invalid (`postfx_ssao_overhaul.cpp:332-337`) and disables history bind path (`:296-303`). Shader early-outs: `if (ssaoParams.w <= 0.0) return float4(occlusion, 1.0, 0.0, 1.0);` (`shaders/ps/SSAO_Temporal.hlsl:195-202`).
- **Note (not ghosting):** C++ still swaps history index / marks history valid on `aoOk` even when temporal is disabled (`postfx_ssao_overhaul.cpp:605-611`) — harmless because shader never reads history, but a small wasted-state path.
- **Fix proposal:** none needed for ghosting. Optional cleanup: gate swap on `config->ssaoTemporalEnable` in `postfx_ssao_overhaul.cpp:605-611`.

### G4 (MEDIUM for "grey patches", LOW for "ghosting") — SSAO quarter-res upsample halo
- **Evidence:** SSAO runs (`[PostFX] DrawSSAO_Overhaul ENTER/composite aoOk=1` throughout log, e.g. `:2461-2469,2973-2975`). Quarter-res targets (`:1272` created 1920x1080 prevDepth pair; quarter W/H derived) upsampled via `SSAO_Upsample` (`postfx_ssao_overhaul.cpp:454-508`). Bilateral depth-aware upsample exists, but quarter-res depth + thin geometry can still produce blocky grey halos (static, not motion ghosting).
- **Fix proposal:** INI test lower `ssaoBlurPasses`/radius/strength or disable SSAO to isolate; code-side see P1 below (alpha-cutout depth) which also reduces halos.

## 2) Power lines / thin geometry weird artifact — root cause (ranked)

### P1 (HIGH, code-proven) — Depth prepass writes solid depth for alpha-tested/cutout geometry (no alpha test)
- **What the affected geometry is:** `telewires_law` appears as alpha-carrying cutout in this session (`skygfx_dbg.log` BldTACRoll: `tex='telewires_law' tac=2 matA=255 alphaCarrying=1`, e.g. `:2939,3703,3914,4189,4308,4547,4711`). Fences/chain-link also present (`ahoodfence2*` classified Metal Chain Fence, `:475-492`). These are thin alpha-tested meshes.
- **Why artifact happens:** quarter-res depth prepass is active when SSAO/SMAA/velocity/height-fog consumers are on (`src/render/depthPrepass.cpp:463-467`; SSAO is on in log). `QuarterDepth_Begin` disables alpha test/blend and forces depth write (`depthPrepass.cpp:573-580`: `ALPHATESTENABLE FALSE`, `ALPHABLENDENABLE FALSE`, `ZWRITE TRUE`, `COLORWRITE 0xF`). The prepass pixel shader writes depth only from world position and never samples texture / never discards (`shaders/ps/DepthPrepass.hlsl:66-79`).
- **Where it's drawn:** `src/render/buildingPipe.cpp:4168-4194` runs one prepass per atomic before the main mesh loop. It skips only meshes with no sampleable stage0 texture (`:4180-4184`) and explicitly comments "Alpha/cutout irrelevant to depth (Begin forces alpha test off)" (`:4170-4171`) — this is the bug for cutout wires/fences/foliage cards. It draws full mesh quads (`D3D9Render`) into quarter-res depth.
- **Resulting artifact (expected):** alpha-cutout wire/fence quads become solid rectangular occluders in quarter-res SSAO depth -> SSAO bilateral upsample darkens a blocky/halo region around and through the wire -> grey/blocky outline, thickened look, "weird artifact" around power lines and similar thin cutouts. (Pixel appearance not visually confirmed in-agent; crops saved.)
- **Fix proposal (file:line):**
  - INI/live isolation: `depthPrepassEnable=0` (if honored) or temporarily disable SSAO/SMAA/velocity consumers to stop prepass (`depthPrepass.cpp:463-467` shows prepass also follows SSAO/SMAA/velocityBufferEnable; note disabling only `depthPrepassEnable` is not sufficient when SSAO is on).
  - Code option A (safest): in `buildingPipe.cpp:4173-4186`, skip alpha-cutout meshes during prepass (detect TAC alpha-carrying/cutout, e.g. tac==2/3 or matAlphaCarrying/forceALWAYS from material/texdb classification; same classification used by BldTACRoll). This avoids halos; tradeoff is missing SSAO contact shadow for those cutouts.
  - Code option B: enable alpha test during prepass and bind diffuse + sampler for cutout meshes (requires texture bind + alpha-test state setup in prepass path; more invasive but preserves cutout depth).
  - Code option C: make prepass quarter-res optional / full-res path for high-risk thin geometry (costly).
- **Risk:** A low/medium; B medium (state/texture binding in prepass). Must preserve depth-prepass fail-closed behavior (`depthPrepass.cpp` doctrine).

### P2 (MEDIUM) — SMAA edge handling on subpixel wires
- **Mechanism:** SMAA edge detect/blend (`postfx_smaa_pass.cpp:449-666`, shaders `SMAA_Edge*`/`SMAA_Blend*`) can over-detect or blur thin high-contrast wires, causing shimmer/thickening. This would look like aliasing/edge artifact more than grey halo.
- **Fix proposal:** INI test `smaaEnable=0`; if culprit, consider edge-threshold/preset tuning (SMAA preset/threshold is internal in code path, `postfx_smaa_pass.cpp` around preset params).

### P3 (LOW) — Alpha/blend state drift repair noise (symptom of state churn, not direct wire artifact)
- **Evidence:** `[BUILDING] alpha/blend layer-3 drift repaired ...` appears repeatedly (`skygfx_dbg.log:1525,3099,3204,3281` etc.).
- **Assessment:** repair restores expected state; not a direct cause of ghosting/powerline shape, but indicates blend-state churn around alpha draws. Keep as watch item.

## 3) Documented known/open issues sweep (reports + change-playbook)

| Issue / source | Status | Notes |
|---|---|---|
| Change-playbook §5 regressed classes 1-15 (`docs/reports/change-playbook.md:241-271`) | Mixed (mostly guarded/fixed in code, needs runtime verify per scene) | Guard list is the canonical regression catalog; none should be relaxed without receipts. |
| Ambient oscillation / preset lock / terrainSplat foliage / water slab / sky Z leak / jetpack magenta / cloud black wedges / dawn yellow prelight / IVGrade UV / dark-paint crush / GodRays edge toggle / dead-s9 cloud tileOK / bld_* split includes / vehicle c46-c28 clobber / reset cooldown re-arm (`change-playbook.md:248-263`) | Fixed/guarded in code (per playbook) | Runtime verification still required by §3/§6 when touched. |
| Foliage chroma lane (pink/yellow streaks Red County) (`docs/reports/latest-fixes-verification.md:71-73`) | OPEN (visual-only) | No dedicated receipt yet. |
| Water art lane (`latest-fixes-verification.md:74`) | OPEN | `[WaterDraw]` tuning/fallback watch. |
| Shadow art lane (`latest-fixes-verification.md:75`) | OPEN | decal guard healthy but softness/bias art open. |
| R17/R19/R20 wiring (`latest-fixes-verification.md:76`) | OPEN / pending | Watch menu section counts if landed. |
| MCLA expansion X1+ (`latest-fixes-verification.md:77`) | OPEN / pending | No receipt expected. |
| Receipt deltas noted by latest runbook (`latest-fixes-verification.md:78`) | Needs runtime verify | `[HeightFog] depth src=none` on that build; `[PedLight]`/`[CutsceneHook]`/`[VehAmbient]`/`[WaterDraw]` not exercised in 23:47 log. |
| Magenta wall IV analysis open gaps (`docs/reports/magenta-wall-iv-analysis.md:124-129`) | OPEN / needs runtime verify | Needs `[BldPbrTex]` first-sight for gen_chrome/block2_high/sjmlaeloda999, A/B opaque blend/depth, screenshot-to-log correlation. |
| World W02 beta-research open issues O1-O8 (`docs/reports/world-W02-beta-research.md:249-261`) | OPEN (process/content decisions) | Local audit/provenance/scope/capability blockers; not render-regression bugs. |
| Ghosting (this report G1/G2) | G1 user-toggled off per prompt but ON in audited log; needs runtime verify. G2 active. | Confirm with `vcsTrails=0` and compare. |
| Power-line/cutout SSAO depth artifact (this report P1) | OPEN (code-proven) | Depth prepass alpha-cutout handling missing. |

## 4) Ranked plan (INI-first, per "live INI edits between tests")

| Priority | Test/Fix | INI-first action (live) | Expected receipt/observation | Risk to night baseline (vcsTrails=0 now live, blackLift .015) |
|---:|---|---|---|---|
| 1 | Isolate VCS trail ghosting (G1) | Keep `vcsTrails=0`; confirm no `[RadOut] path=VCS` in log. A/B by temporarily setting `vcsTrails=1` only for comparison. | VCS lines disappear/appear; grey trailing veil should disappear when off. | **None** if kept 0 (matches prompt live state). Turning on reintroduces trails. |
| 2 | Isolate Blur_VCS persistence (G1) | With VCS path off, no action. If using VCS: test `colorFilter` not VCS (if selectable live) to skip `Blur_VCS` (`postfx_radiosity_body.cpp:91-92`). | Whether frame-feedback smear remains. | Low/medium visual change to VCS look only. |
| 3 | Isolate SMAA temporal ghosting (G2) | Live toggle `smaaEnable=0` (A/B), or `velocityBufferEnable=0` to force temporal skip (`postfx_smaa_pass.cpp:863-868`). | Ghosting/trailing edges change; `[SMAAHist]` still logs pass3 entry but temporal path/quality changes; verify pass3 skip log `smaa_p3_no_vel`. | Low; may increase shimmer/aliasing. No effect on blackLift. |
| 4 | Isolate SSAO grey halos (G4/P1 symptom amplifier) | Live toggle `ssaoEnable=0` (and/or reduce SSAO strength/radius/blur passes if exposed) to see if grey patches/halos disappear. | AO darkening removed; power-line halo should reduce if P1 involved. | Medium visual (loses AO). No night-baseline key change except SSAO toggles. |
| 5 | Confirm power-line prepass cause (P1) | No perfect INI-only switch because prepass follows SSAO/SMAA/velocity (`depthPrepass.cpp:463-467`). Best live isolation: disable SSAO+SMAA+velocityBuffer together, then re-enable one by one. | If artifact vanishes only when prepass-driving consumers off, P1 confirmed. | Medium/high visual (disables multiple features). Do not persist. |
| 6 | Code fix after confirm (P1) | N/A (requires build). Implement prepass cutout skip in `buildingPipe.cpp:4173-4186` or alpha-tested prepass variant. | Wires keep shape; SSAO no longer forms solid quad occlusion. | Low if only alpha-cutout meshes skipped; verify foliage/powerline SSAO contact shadow tradeoff. |
| 7 | Code fix after confirm (G2) | N/A. Tune `postfx_smaa_pass.cpp:760,799,814` and/or `SMAA_Temporal.hlsl:145-147`. | Less trailing, acceptable shimmer. | Medium AA quality tradeoff. |

## Evidence notes / constraints
- Did not modify source, shaders, INI, build outputs, or `E:\games`.
- No image-view capability in this agent runtime; screenshots were cropped for human inspection but not visually interpreted here.
- The log contains both SSAO and VCS active; the prompt's "vcsTrails=0 now live" suggests post-log config change — treat G1 as confirmed-in-log, needs-current-runtime-confirmation.

Fix type: analysis (ghosting + powerline artifact audit) | Duration: ~session (read-only audit) | Files: docs/reports/ghosting-powerline-artifact-audit.md
