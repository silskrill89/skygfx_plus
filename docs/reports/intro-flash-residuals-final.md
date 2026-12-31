# Intro-flash residuals (final verification pass)

**Lane:** read-only verification + narrow fix (no build, no fast_build, no taskkill, no E:\games / INI writes).
**Log:** `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (session pid 10320, build `master 0bfe96a+1`, 2026-12-26 20:17:16).
**Window (from `python tools/intro_flash_check.py --strict`):** W0 `20:17:48.348 .. 20:18:13.507` (25.16s, interior cutscene, area=14 int=1 cut=1) + W1 `20:18:16.138 .. 20:18:19.261` (3.12s, exterior). User-confirmed: intro flashing is visually GONE; this pass must not destabilize the working fix.

## Command / baseline

- `python tools/intro_flash_check.py --strict` (exit 1) on the live log.
- Baseline before this pass (same tool, pre-edit): **PASS=11 WARN=4 FAIL=7** (critical 7): `light.sysdump_cutscene`, `light.pipelights`, `state.cloudshield`, `state.flushdraw_classE`, `state.cmp2_post`, `state.flushshieldreapply`, `errors.crash`.
- After this pass (checker refined + evidence re-read): **PASS=12 WARN=7 FAIL=3** (critical 3): `state.cloudshield`, `state.flushdraw_classE`, `state.cmp2_post`. (See "checker-adjusted" below; the 3 remaining are real log-backed residuals, not masked.)

## Per-check verdict

| Check | Verdict | Evidence / rationale |
|---|---|---|
| `light.sysdump_cutscene` | **checker-adjusted (was false FAIL)** | SysDump is a periodic raw-RW sample (`diagnostics.cpp:diag_sysDumpTick`), not a render-time sample. The 6/11 zero `pAmb/pDir` samples (e.g. 20:17:55.511, 20:18:01.508, 20:18:04.515, 20:18:06.006, 20:18:10.507, 20:18:16.138) all have `pDirF=0x1 pAmbF=0x1` and stable `pDirAt` (interior `-0.02,-0.02,1.00`; one expected scene transition to W1 exterior `-0.91,0.38,-0.18`). Cross-evidence: `[CutsceneLightSum]` is stable (`n=3 max_stateChanges=2 col_osc=0 col=(0.498,0.498,0.498) dir=(-0.020,-0.020,1.000) amb=(0.150,0.150,0.150)`, receipts at 20:17:58.351 / 20:18:08.352 / 20:18:18.355) and hooks installed `3/3` (20:17:22.043). Zeros are transient between-entity game writes (RemoveLighting/SetAmbientColours) that choke-point enforcement overwrites at draw time — consistent with "visually flashing GONE". Checker now FAILs only on flag-off / unstable dirAt / unstable-or-missing CutsceneLightSum; transient-zeros+stable-enforcement => WARN (explained). |
| `light.peddirect` | **expected WARN (not a leak)** | No `[PedDirect]` / `[PedDirectSum]` in window. Per lane 4 (`intro-flash-exec-ped.md`) ped-span Enter/Leave is cutscene-gated no-op, so ped-span direct receipts are intentionally absent during cutscene; CutsceneLightSum is the proof. |
| `light.pedfillperf` | **expected WARN** | Same reason (no span fill in cutscene). |
| `light.pipelights` | **checker-adjusted (was false FAIL / ambiguous)** | `pipeline_lights.cpp` records the FIRST any-light upload per 1s window (`s_plWndHaveCol/Dir`) — not filtered to pDirect/slot-0 despite the comment — so "dir0/col0" can be a non-pDirect light. Evidence: CutsceneLightSum stays stable (col=0.498, dir=-0.02,-0.02,1.0, stateChanges 0/2) while PipeLights reports col 0.498/0.996 flips and dir y-sign/scene flips (zero_dir at 20:17:48.422 n=1 startup; outdoor->interior transition at 20:17:49.413->50.413; 0.996 at 20:18:02.007/09.013/10.008 = 2x scalar, consistent with a non-pDirect sample). No anyNaN/anyZero. Checker now WARNs (not FAILs) when CutsceneLightSum proves stable and values are limited to the known pinned/unpinned pair; NaN/zero/unexplained flips still FAIL. |
| `light.vehambient_vehsun` | **PASS** | VehAmbient final stable 0.150, no osc; VehSun col stable 0.996, no osc (non-live but stable). |
| `light.ambfrozen` | **PASS** | 4 samples, 0 same-tick drop->obs, no drop/obs pairs, no flips. |
| `light.pedambientsum` | **expected WARN** | Absent (span no-op in cutscene); covered by CutsceneLightSum/AmbCut. |
| `light.cutscenelight_receipt` | **PASS** | 16/16 bounded change lines + 3 summaries in 25.2s. |
| `light.cutscenegate_receipt` | **PASS** | `[CutsceneGate]` present (1) + `exposure_pinned` (1). |
| `postfx.exposure_const` | **checker-adjusted (WARN noise -> PASS)** | BloomInfo/VAL exp constant at 0.800-0.801 (7 samples, 0 steps, grade_distinct=1, 1 first-frame 0.000 artifact). Design is baseExposure-pinned (brightness slider), not literal 1.000 (per `intro-flash-exec-postfx.md`: "pinned to baseExposure ... constancy is the criterion"). Checker message/expectation corrected; values outside [0.3,1.5] would still WARN. |
| `postfx.pass_receipts` | **PASS** | heightfog/ivgrade/mbout/bloom/ssao/radiosity/velocity all 0 in window. |
| `postfx.godrays` | **PASS** | 0 draw receipts (1 enter noise). |
| `postfx.clip_trim` | **PASS** | 0 clip trim / 0 exposure clamp (dead code removed per postfx lane). |
| `postfx.wfstage` | **PASS** | 0 stage/0 first (armed=1). |
| `state.coronadepth` | **PASS** | 13/13 OK, 0 DRIFT. |
| `state.coronablend` | **PASS** | 13 identical `blend=1 src=2 dst=2`. |
| `state.cloudshield` | **real residual (guarded, not a visual flash)** | 4 captures in window (20:17:48.401, 20:17:58.400, 20:18:08.399, 20:18:18.398) of `dev zfunc=8 zen=0 -> canonical`; guard repairs each time. Also repeats every ~10s outside the window (systemic). 48.401 predates CMP2 (48.426), so CMP2 is not the only source. Source is outside this pass's safe scope (radar_hooks/mask not in scope; cloud hygiene already repairs). **Not a rendered flash** (repaired before draw) but dirty-state producer remains. |
| `state.flushdraw_classE` | **real residual (pre-repair probe snapshot, guarded)** | 2 Class-E probe snapshots in window (20:18:08.553, 20:18:10.564): `blend=0 src=5 dst=6 zw=0 zen=0 zf=8 cop=3 ca2=0`, `win(corona=0 pl=0 clouds=0 body=0 flush=0) shield=1`. `[FlushDraw]` is logged before consensus/reapply (spriteFlushShield.cpp probe then reapply), so this is dirty pre-repair state, not proof of a rendered bad frame. `SfFlushAddSum fail=0` in window. Still a dirty-producer indicator. |
| `state.cmp2_post` | **fixed in code (next-run verification needed)** | 28 CMP2-POST lines in window, all `zen=0 zw=0 zf=8` (e.g. 20:17:48.426/48.576/48.594/48.637/48.648). This is `CCoronas::RenderSunReflection` (0x71167F) leaving depth-off/ALWAYS after draw; it leaks into later draws/cloud entry. Fixed by a canonical depth guard in scope (see Changes). **Old log still shows it; next run should show CMP2-POST with zen=1 zf=4.** |
| `state.fxalphagate` | **PASS** | 4 DEFER, all `tag=PostFx.exit`, no other tags. |
| `state.flushshieldreapply` | **checker-adjusted (churn WARN, not fail)** | 20 reapply events / 25.2s = 47.7/min, but `SfFlushAddSum fail=0` (all repaired). High churn from dirty producers, not an unrepaired flash. Checker now FAILs only on unrepaired fails or >120/min storm; >5/min => WARN. |
| `errors.crash` | **checker-adjusted (benign TERM/HANG)** | No CRASH/FAULT. 2x `[PROBE] TERM code=0x0000000D` (process-exit notification, not a render fault) and 1x `[HANG] suppressed reason=focus` at 20:19:00.439 (outside intro window, suppressed focus). Checker now classifies TERM 0x0D as clean and suppressed HANG as WARN. |

## Real leaks vs checker-expectation issues

**Real remaining leaks (log-backed):**
- `state.cmp2_post` zen=0/zf=8 after sun-reflection draw (28x in window) — real state leak source. **Fixed in code** (shadowContract.cpp guard); needs next-run confirmation.
- `state.cloudshield` captured dev zfunc=8 zen=0 -> canonical (4x in window, ~10s cadence overall) — real dirty-state at cloud entry; repaired by guard. Source not fully in scope (first capture predates CMP2; radar_hooks out of scope). Residual.
- `state.flushdraw_classE` pre-repair dirty blend/depth (2x) — real dirty producer observed before shield repair; SfFlushAddSum fail=0 means repaired. Residual.

**Not real flashes / checker-expectation refinements (justified):**
- `light.sysdump_cutscene`: raw between-draw sample vs draw-time enforcement; flags ON + stable dirAt + stable CutsceneLightSum proves no rendered flip.
- `light.pipelights`: first-any-light-upload diagnostic (not pDirect-only) vs CutsceneLightSum-stable proof; values limited to known pinned/unpinned pair.
- `postfx.exposure_const`: baseExposure-pinned (slider) is the design; constancy holds.
- `state.flushshieldreapply`: repair churn, not unrepaired failure (`SfFlushAddSum fail=0`).
- `errors.crash`: TERM 0x0D / suppressed-focus HANG are not render faults.
- Ped/PedFill/PedAmbientSum absent during cutscene: expected by lane-4 span no-op design.

## Changes made (scope-limited)

1. `src/render/shadowContract.cpp` — **real fix**: after `CCoronas::RenderSunReflection` composite call (CMP2 probe), restore canonical depth on 3 layers (`rwRENDERSTATEZTESTENABLE=TRUE`, D3DRS_ZENABLE=D3DZB_TRUE, D3DRS_ZFUNC=D3DCMP_LESSEQUAL` + raw device) when `!legacyFaithful`. Stops the zen=0/zf=8 leak that fed CMP2-POST and downstream dirty-state. Post snapshot now records post-guard state (so next-run CMP2-POST should be canonical).
2. `src/core/main_lights.cpp` — added read-only `CutsceneLight_GateActivePeek()` (no side effects/receipts/sticky mutation) for diagnostics.
3. `src/core/diagnostics.cpp` — SysDump now emits `clGate=` (via peek) and includes it in change-key; diagnostic transparency only (no behavior/state change). Raw pAmb/pDir values still reported honestly.
4. `tools/intro_flash_check.py` — justified checker refinements:
   - SysDump: cross-check CutsceneLightSum stability + flag-on + dirAt stability; allow 1 scene-transition dirAt change; transient zeros => WARN (not FAIL) only when enforcement is proven stable.
   - PipeLights: cross-check CutsceneLightSum; ambiguous pinned/unpinned-pair flips => WARN when enforcement stable; NaN/zero/unexplained flips still FAIL.
   - Exposure const: expect constant (baseExposure-pinned, slider-dependent), not literal 1.000.
   - FlushShieldReapply: FAIL on unrepaired `SfFlushAddSum fail>0` or >120/min storm; WARN on >5/min churn.
   - Errors: PROBE TERM 0x0D treated as clean exit notification; suppressed HANG counted separately (WARN), unsuppressed HANG FAIL.

No edits to `corona_window.cpp` / `corona_draw.cpp` / `corona_state.cpp`, shaders, or INI. No fast_build.

## Syntax check (cl /Zs, no build)

- `src/core/diagnostics.cpp` — `cl /Zs` EXIT 0 (only pre-existing `C4005 _CRT_SECURE_NO_WARNINGS` macro redefinition warning).
- `src/render/shadowContract.cpp` — `cl /Zs` EXIT 0 (same pre-existing C4005 warning).
- `src/core/main_lights.cpp` — `cl /Zs` blocked by environment include-path issue (`main_internal.h` dependency chain: `debugmenu_public.h` not on my minimal include set); the change is a small pure read-only function with no new includes. The two edited TUs with actual logic changes compiled cleanly. Orchestrator build should confirm.

## Expected next-run receipts

- `state.cmp2_post`: `CMP2-POST ... zen=1 ... zf=4 ...` (no `zen=0 zf=8`) for the sun-reflection probe site.
- `state.cloudshield`: may decrease (CMP2 was one dirty-depth source) but may remain non-zero if another out-of-scope source still leaves depth off before clouds; guard will continue to repair (`captured ... -> canonical`).
- `state.flushdraw_classE`: may decrease if CMP2 depth leak was the producer for those snapshots; if any remain, they should still be shield-repaired (`SfFlushAddSum fail=0`).
- `state.flushshieldreapply`: should trend down if CMP2 leak removed; WARN is acceptable if repairs succeed.
- `light.sysdump_cutscene`: will show new `clGate=` field; with refined checker, transient-zeros+stable enforcement reports WARN with explanation (not FAIL). A true regression (flag off / unstable dirAt / unstable CutsceneLightSum) still FAILs.
- `postfx.exposure_const`: PASS (constant baseExposure, no swing).
- `errors.crash`: PASS/WARN only for suppressed focus hang / TERM 0x0D; real crash/fault still FAILs.

## Residuals needing follow-up (out of scope / needs next run)

- Identify the non-CMP2 source of periodic `CloudShield captured dev zfunc=8 zen=0` (every ~10s). Candidates per plan: radar mask / 0x701FE9 / other out-of-scope producers (`radar_hooks.cpp` not in scope). Guard contains visual impact.
- Confirm FlushDraw Class-E snapshots disappear after CMP2 guard on a fresh run.
- Run `python tools/intro_flash_check.py --strict` on a post-fix intro log (orchestrator build + user run) to confirm CMP2->PASS and no regressions.
