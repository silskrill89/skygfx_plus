# Intro cutscene flashing-lights fix — consolidated acceptance checklist + automated checker

**Lane:** verification/tooling (read-only on `src/`, `shaders/`, INI, game dir; no build, no process kill).
**Artifacts written:** `tools/intro_flash_check.py` (new, stdlib-only; PIL not required),
`docs/reports/intro-flash-acceptance.md` (this file).
**Source plans consolidated:**
`intro-flash-log-forensics.md`, `intro-flash-postfx-plan.md`, `intro-flash-lighting-plan.md`,
`intro-flash-render-state-plan.md`, `intro-flash-shader-pixel-plan.md`.
**Pre-fix baseline logs:** `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (03:59:11 session, intro
03:59:34.353–04:00:20.789) and `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-26_032657.log`
(02:14:04–02:15:39 whiteout run, cutscene 02:14:23.228–02:14:42.914).

---

## 0. TL;DR — gate for the next run

1. Orchestrator builds + deploys, relaunches, plays through the intro (prolog1 → prolog3) once.
2. Run **`python tools/intro_flash_check.py --strict`** (default live log, rotation-aware; add
   `--from HH:MM:SS --to HH:MM:SS` for the intro window or `--log <archive>` if the log rotated).
   Exit 0 = no critical FAIL (22 checks total; 19 critical, 3 optional/informational).
3. Run the existing corroborators:
   - `python tools/live_correlate.py --once --since-minutes 10`
   - `python tools/perf_log_analyze.py --log E:\games\gtasa_skygfx_plus\skygfx_dbg.log --top 15`
4. Orchestrator-only build gate: `python tools/fast_build.py --check-shaders` → **113 pass / 0 fail**
   (if any HLSL touched: 113 compiled / 0 fail; no HLSL edit ⇒ trivially preserved).
5. Visual sign-off: user confirms steady intro; `live_correlate` shot set shows no luminance/tint pop
   within a shot and no letterbox black-level step (shader-pixel plan §5.1–5.3).

Pre-fix, the checker reports **15 critical FAILs** on the live 03:59 window and **8 critical FAILs**
on the 02:14 archive — every known failure class from the 5 reports is detected (§4).

---

## 1. `tools/intro_flash_check.py` — usage and check table

### CLI

```
python tools/intro_flash_check.py [--log PATH] [--from HH:MM:SS] [--to HH:MM:SS] [--json] [--strict]
```

- `--log` default `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`. Rotation-aware: if the default log
  has no cutscene evidence in `[--from,--to]`, rotated siblings `skygfx_dbg_*.log` are scanned
  (verified: `--from 02:14:04 --to 02:15:39` auto-selects `skygfx_dbg_2026-12-26_032657.log`).
  An archive path can also be passed directly to `--log`.
- `--from/--to` filter parsed log timestamps; `--to` is inclusive of the whole named second.
  Windows are detected inside the filtered range only.
- `--json` prints a machine-readable object (windows, checks `{id,category,critical,status,observed}`,
  summary, exit_code); no table.
- `--strict` returns exit code 1 when any **critical** check is FAIL; without `--strict` exit is 0
  (checker still prints FAILs). Missing log → exit 2.
- Cutscene window detection: cutscene evidence = any line containing `cutscene=1`
  (`[Tonemap]`, `[BloomInfo]`, `[PedDirect]`, `[PtLightDiag]`, `[CutsceneLight]`, …) plus
  `[SysDump] … cut=1`. Evidence clusters merge across gaps ≤ 3 s; clusters with < 2 samples or
  < 1 s span are discarded. Window end = next `[SysDump] … cut=0` within 4 s of last evidence,
  else last evidence + 3 s. Shots split at a `cut=0` SysDump between evidence samples (or
  evidence gap > 4 s); gap interval = window minus shots (boundary gap-frame leak zone).
  Live 03:59 log → 1 window, 46.65 s, shots 03:59:34.353–03:59:57.030 and
  03:59:57.419–04:00:20.999 (gap 03:59:57.030–57.419). Archive 02:14 → 1 window
  02:14:23.228–02:14:42.914 (19.69 s; post-cutscene gameplay fog/MB/WfStage at 43.9+ correctly
  excluded).

### Check list (22 checks)

| # | Check id | Crit | What it verifies | PASS condition (next run) |
|---|----------|------|------------------|---------------------------|
| 1 | `light.sysdump_cutscene` | yes | `[SysDump]` during `cut=1`: pAmb/pDir not zero/alternating, `pDirF` not 0 (forensics F3) | `zero_pAmb=0 zero_pDir=0 pDirF0=0 lit_flips<=1` |
| 2 | `light.peddirect` | yes | `[PedDirect]` col/frameAt churn; `[PedDirectSum] suppressed` (forensics F1, lighting §5.1/2) | `distinct_col<=2`, `heading_flips=0`, `col_flips<3`, no rapid-pair churn, `suppressed<=1000` (target 0) |
| 3 | `light.pedfillperf` | yes | `[PedFillPerf]` flagW/colW/dirW/frameSwap (lighting §5.3) | `flagW=0`, `colW=0`, `dirW=0`, `frameSwap=0` (flagW ≤5 % spans tolerated only if ≤50) |
| 4 | `light.pipelights` | yes | `[PipeLights]` dir0/col0 stable, no zero-dir upload, anyNaN/anyZero | `zero_dir=0 anyZero=0 anyNaN=0 col_flips<3 dir_flips<3` (lighting §5.5) |
| 5 | `light.vehambient_vehsun` | yes | `[VehAmbient]` final/sun and `[VehSun]` col stability (sign-change oscillation count) | `osc=0` for final/sun/VehSun col; no `used=zero`; `used=pin` or `live` accepted |
| 6 | `light.ambfrozen` | yes | `[AmbFrozen]` same-tick `drop→obs` pairs and drop/obs alternation (forensics F2, render-state P0) | `same_tick_drop_obs=0`, drop↔obs pairs < 2; WARN if 32-line cap hit |
| 7 | `light.pedambientsum` | yes | `[PedAmbientSum]` flips/uniqOut per 2 s window (lighting §5.4, render-state §5.2) | `flips=0`, `uniqOut=1` in every window (FAIL if max_flips>2 or uniqOut>2 or ≥2 windows with flips) |
| 8 | `light.cutscenelight_receipt` | yes | new `[CutsceneLight]` + `[CutsceneLightSum]` present and bounded (lighting §4.1/§5.2) | both ≥1; `[CutsceneLight]` ≤16 per window; summary rate ≤ 1/5 s |
| 9 | `light.cutscenegate_receipt` | no | optional `[CutsceneGate]` / `[Tonemap] cutscene exposure pinned` / `[PostFX-Gate]` | present → PASS; absent → WARN only |
| 10 | `postfx.exposure_const` | yes | `[Tonemap] VAL exp/toe/br/ct/curve/lift`, `[BloomInfo] exp/sceneExp`, `[Tonemap-L1] exp` across intro (postfx P1/P2/P4, forensics F4) | single constant exp (expected pinned **1.000**), grade distinct=1; no 0.898↔0.472 step; constant non-1.0 → WARN; one documented shot cut accepted only with `cutscene policy`/`cutscene exposure pinned` receipt |
| 11 | `postfx.pass_receipts` | yes | `[PostFX] DrawHeightFog:` / `DrawIVGrade:` / `[MBOut]` / `fx_bloom_extract/composite`/`bloom_mip created` / `DrawSSAO_Overhaul composite`/`InitSSAOResources: start` / `[PostFX] Radiosity:` or `[RadOut] path!=skip` / `DrawVelocityBuffer: texture created` (postfx P0/P1/P2/P5, render-state P1/P2) | all counters **0** during cutscene window (shots + boundary gap); gap counts shown as `(gapN)` |
| 12 | `postfx.godrays` | yes | `[PostFX] DrawGodRays:` draw receipt (not the `DrawGodRays enter` pre-gate noise) | `draw_receipts=0` |
| 13 | `postfx.clip_trim` | no | `cutscene clip trim` dead-code expectation (postfx P1 deletes it; render-state P3/shaders P-2 may revive with hysteresis) | 0 lines → PASS; if revived, trim values must not alternate (FAIL if >1 distinct value); clamp count reported |
| 14 | `postfx.wfstage` | yes | `[WfStage] stage=` / `[WfStageFirst]` cutscene waves (forensics §4, postfx §5) | `stage_lines=0`, `first=0` (armed=1 allowed) |
| 15 | `state.coronadepth` | yes | every `[CoronaDepthExit]` is `OK`, no `DRIFT` | `bad=0` (all OK) |
| 16 | `state.coronablend` | yes | `[CoronaBlend]` identical additive state | all lines identical `blend=1 src=2 dst=2` |
| 17 | `state.cloudshield` | yes | `[CloudShield] captured dev zfunc=8 zen=0 -> canonical` count (render-state P4 lane 5) | `captured_dev_zfunc8_zen0=0` |
| 18 | `state.flushdraw_classE` | yes | `[FlushDraw]` Class-E recipe (`blend=0` + `cop=3` + `ca2=0`, shader-pixel B-3 / corona-square) | `classE=0` |
| 19 | `state.cmp2_post` | yes | `[CMP2-POST]` with `zen=0 zf=8` (pre-`pend(` device state) | `zen0_zf8=0` |
| 20 | `state.fxalphagate` | no | `[FxAlphaGate] DEFER tag=PostFx.exit` repair receipts conform | all DEFER lines tagged `PostFx.exit`; 0 lines → WARN only |
| 21 | `state.flushshieldreapply` | yes | `[FlushShieldReapply]` bounded (shader-pixel §5.6: ≤5 per 60 s; pre-fix 47/46 s) | `count<=5` and rate ≤5/min for ≥3 lines |
| 22 | `errors.crash` | yes | `CRASH`/`FAULT`/`[PROBE]` markers; `[VEH] code=0x…` Renewed120 watchdog lines ignored but counted separately; `[HANG]` info | `CRASH/FAULT=0`; `PROBE` nonzero code = 0 (`TERM code=0x00000000` clean shutdown counted separately) |

**Checker exit semantics:** `--strict` non-zero only on critical FAIL; e.g. `postfx.clip_trim`,
`light.cutscenegate_receipt`, `state.fxalphagate` never block.

**Cross-plan conflict to reconcile (orchestrator):**
- Radiosity: render-state plan P2 **gates radiosity off in cutscene** (`[RadOut] path=skip reason=cutscene`);
  postfx plan P5 says **leave it running initially**. Check 11 currently requires 0 radiosity
  receipts in the window (matches the task's "no radiosity pass receipts during cutscene windows").
  If P5 is chosen, expect a FAIL on `postfx.pass_receipts` for `[PostFX] Radiosity:`/`[RadOut] path=PS`
  in-shot and document the exception.
- Clip trim: postfx plan P1 **deletes** `cutscene clip trim` + `cutscene exposure clamp`;
  render-state P3 and shader-pixel P-2 describe reviving/slewing the trim. Check 13 accepts
  removed (0 lines) or present-but-stable; check 10 will FAIL if reviving the trim produces an
  exposure/tint step.
- Sticky cutscene gate hold: postfx plan P0 uses 30 frames (~0.5–1 s), render-state P1 uses 750 ms;
  both suppress `[PostFX-Gate]`-class leaks. Checker only tests receipt effects, not the constant.

---

## 2. Per-lane expected receipts and values (next run)

### A. PostFX / exposure / grade (postfx plan P0–P5, P4 receipts)

| Receipt | Where | Expected next-run value | Rollback sign |
|---|---|---|---|
| `[Tonemap] cutscene policy: fixed exp=<x> (timecyc+histogram ignored)` | modern.cpp P1 branch, edge-triggered on sticky rise | once per cutscene entry, exp **1.000** default (`tonemapCutsceneExposure`) | absent while intro still runs ⇒ P1 not active / no-op |
| `[Tonemap] cutscene policy HOLD gap=<n>` | modern.cpp `:235` area, throttled | present at subscene boundary (~03:59:57), small count | missing at gap ⇒ sticky gate not holding |
| `[Tonemap] cutscene tint slew: r/g/b a->b` | modern.cpp P3, throttled | optional; only when tint target changes | tint pops at shot boundary |
| `[PostFX] DrawHeightFog skip: cutscene-sticky` | atmos.cpp `:130`, throttled | present across boundary gap | missing + `[PostFX] DrawHeightFog:` draw receipt ⇒ gap leak |
| `[Tonemap] VAL exp=… toe=… br=… ct=… lift=… curve=…` | existing, `:605` | constant across whole intro: `exp≈1.000` (or all `0.898` if alternative policy), `toe=0.28 ct=1.15 br=0.070 lift=0.012 curve=0.20` | any `0.898↔0.472` step, grade distinct >1 |
| `[BloomInfo] cutscene=1 … exp=X sceneExp=Y … passRuns=0` | existing | every cutscene line `sceneExp=1.000`, `exp` constant; first-frame `exp=0.000/sceneExp=0.000` artifact tolerated (counted `artifacts=1`) | `sceneExp=0.530`/`exp=0.472` era returns |
| `[Tonemap] cutscene exposure clamp` / `cutscene clip trim` | modern.cpp | **absent** if P1 deleted them (dead code); if P3 revived clamp/trim: trim in `[0.80,1.0]`, at most 2 changes/shot, never alternating | clamp/trim toggling A-B-A-B; `preP99`-driven per-sample trim pump |
| `[PostFX] DrawIVGrade:` / `MBOut` / `fx_bloom_*` / SSAO / `[PostFX] Radiosity` / `[RadOut] path=PS` | various | **0 during cutscene window including gap**; expected replacements: `[RadOut] path=skip reason=cutscene`, `[WfStage]` stage lines 0, `DrawHeightFog` draw 0 | any receipt at boundary gap (03:59:57.4-equivalent) |
| `[FX] TonemapLUT enable: operator=2` | existing | constant (no operator swap) | operator change mid-cutscene |
| `[Tonemap-C5]` / skip receipts (shader-pixel P-0.1–P-0.3) | modern.cpp / ivgrade | if landed: `ColorFilter skip=0`, `IVGrade drop=0`, `trim` ≤1.0, bounded ≤6 lines/s | skip=1 frame ⇒ −4–8× dark frame |
| `[CutTrim]` / `[Tonemap-CutTrim]` (shader-pixel P-2.5) | modern.cpp | ≤2 changes per shot, trim ∈ [0.80,1.0] | trim alternation (run `analyze_cj_flicker.py --alt-min 3` → 0 flags) |

### B. Lighting / FFP / ped spans (lighting plan P0–P3, forensics F1–F3)

| Receipt | Expected next-run value | Rollback sign |
|---|---|---|
| `[CutsceneLight]` (new, cap 16 change lines) | present during cutscene; `col=(0.498,0.498,0.498)` class (0.5× game scalar, **never 0.996/1.0 raise**), `dir` = bracket vertical indoors / clock-sun outdoors (one family per shot), `flags=1`, `amb=(0.150…)`, `writer=` proves choke point | missing entirely (P0 not implemented) ⇒ check 8 FAIL; col=0.996 ⇒ **whiteout regression** |
| `[CutsceneLightSum]` (new, ~1/10 s) | `stateChanges=0` on ≥95 % frames, small `writes=`, `gate` closed outside cutscene | stateChanges high / writes per span churn |
| `[PedDirect]` (cap 128, unchanged) | ≤2 distinct col (start/end drift only), 1 heading family, no rapid 1–4 ms flips; `[PedDirectSum] suppressed=0` (cap 128) | any 0.498↔0.996 / vertical↔sun alternation; `suppressed` 100k+ returns |
| `[PedFillPerf]` | `colW=0 flagW=0 dirW=0 frameSwap=0` (spans can be large) | flagW 35–71 % of spans returns |
| `[PedAmbientSum]` | every 2 s window `flips=0 uniqOut=1` (including 04:00:00 regime change) | `flips=9/49`, `uniqOut=6` returns |
| `[PedAmbPin]` (cap 32, unchanged, archive gameplay proof) | bounded; intro 0 expected unless pin engages; gameplay archive still repairs `devPre` flips | unbounded growth or gate misfire outside cutscene |
| `[VehSig]`-class / `[VehSun]` | `used=pin` with canonical col on every sample (or `live` constant); **not** `used=live` alternating 0.996↔0.370/0.498 | `used=live` col oscillation, `used=zero` |
| `[VehAmbient]` | `final`/`sun` stable per shot (±0.02), no 0.426↔0.274 / 0.383↔0.246; `[VehAmbientSum]` if added shows `holdDrops` | same-tick fluctuation returns (check 5 osc ≥2) |
| `[PipeLights]` | `dir0/col0` constant across 1 s samples (modulo smooth drift), `anyNaN=0 anyZero=0`, no zero `dir0` on first sample | col/dir alternation ≥3 |
| `[SysDump]` cut=1 samples | `pAmb`/`pDir` never `(0,0,0)`, `pDirF=0x1` always, lit sequence flips ≤1 | zero samples (5–9 pre-fix) / `pDirF=0x0` |
| `[AmbFrozen]` | no same-tick `drop→obs`; new `[AmbCut]`/summary with `holdDrops>0` if dips suppressed; cap resource if raised | drop→obs pairs return (same tick) |
| `[PedLight] ctx=cutscene-default` | canonical fields; 10 s throttle unchanged | over-lit whiteout on cutscene props |

### C. Render-state / ambient latch / postfx gate / corona-depth (render-state plan P0–P4)

| Receipt | Expected next-run value | Rollback sign |
|---|---|---|
| `[AmbFrozen]` | no same-tick drop→obs; `kCutsceneAmbDipHoldMs` (500 ms suggested) → quiet flips during hold; cap/summary covers full intro (no 32-line exhaustion before end) | 0.426↔0.274 same tick returns |
| `[PedAmbientSum]` / `[VehAmbient]` | `flips=0`, `uniqOut=1`; VehAmbient stable within shot | oscillation returns |
| `[PostFX-Gate] cutscene=1 holdMs=…` (new) | edge receipts only (entry/exit), no per-frame spam; hold spans the `cut=0` gap (~0.39 s measured) | missing + boundary leak receipts (`DrawHeightFog:`, `DrawIVGrade:`, `MBOut`, bloom mips, SSAO composite, velocity tex) |
| `[PostFX-Gate] suppressedAtBoundary=…` | optional bounded count when a gated pass is suppressed at the gap | suppressed=0 while leak receipts exist |
| `[RadOut] path=skip reason=cutscene` | present bounded during cutscene; gameplay `path=PS` resumes after | `[PostFX] Radiosity:`/`[RadOut] path=PS` inside cutscene |
| `[RadAOC]` | in cutscene: `aoRas=0x0 c2.x=0.000` (never stale `aoRas=1920x1080 c2.x=0.500`) | stale AO 1920x1080 in cutscene |
| `[CloudShield]` | `captured dev zfunc=8 zen=0` count **0** in cutscene | still >0 ⇒ depth-leak source unfixed |
| `[FlushDraw]` | 0 Class-E recipe lines (`blend=0`, `cop=3`, `ca2=0`) | square-corner corona recipe returns |
| `[SfFlushCorona]` | pre/post canonical (`zen=1 zf=4 ok=1`), quiet flushes repaired | `ok=0` or `zen=0 zf=8` post |
| `[SfFlushAddSum]` | `fail=0` every summary | any `fail>0` |
| `[SfFlushFail]` (new escalation) | absent (only arms on regression) | present ⇒ real flush failure |
| `[CoronaDepthExit]` | all `OK`, `replayed` / capture shown; 0 `DRIFT` | any DRIFT/FAIL |
| `[CoronaBlend]` | all identical `blend=1 src=2 dst=2` (additive) | value flips |
| `[CMP2-POST]` | `zen=0 zf=8` count **0** in cutscene (canonical depth restored at post-draw) | >0 pre-fix 40 |
| `[FxAlphaGate] DEFER tag=PostFx.exit` | unchanged/conforming (repair receipt, bounded); non-PostFx.exit DEFER unexpected | other tags ⇒ alpha leak |
| `[FlushShieldReapply]` | ≤5 per 60 s (pre-fix 47/46 s) | churn returns (>5/60 s) |
| `[FlushDraw3L]` | cross-layer mismatch count drops; no `dev≠rw=drv` churn on shadow/corona paths | mismatch burst |

### D. Shader/constant contracts (shader-pixel plan P-0–P-4, P-5 validation)

| Receipt / check | Expected next-run value | Rollback sign |
|---|---|---|
| `[Tonemap-C5] exp=… sceneExp=… trim=… base=… garage=… lf=0 run=1` (if P-0.1 landed) | constant `exp/sceneExp` inside shot; `run=1` every frame; bounded 1 line/2 s | `c5.x≈0.07`, or `run=0` single-frame skip |
| ColourFilter/IVGrade skip receipts (P-0.2/P-0.3) | `skippedFrames=0` in cutscene (except intended cutscene skips) | one-frame untonemapped / `frame copy failed` drop |
| `[FX] TonemapLUT operator change` / operator receipt | constant `operator=2` all lines; no swap to 0 | per-frame tone-curve swap |
| `[RESET] invalidated ps=N rt=N tex=N` (P-3.7) | present after device reset (`gen=1/2` before intro); no stale-handle frame | reset followed by single-frame skip/pop |
| `[GlassConst]` / renamed `c22/c23` (P-3.3) | glass draw has its own registers (no c22/c23 alias); `[Glass]` receipt unchanged volume | vehicle/window flicker when glass follows vehicle draw |
| `[LX] latched=%d reason=cutscene_start` (P-3.9) | present at cutscene start if landed; `lf=0` live | mid-cutscene INI/menu apply flipping untonemapped frame |
| `[CamSwap]` | 14 samples/run; used to reset trim/rate-limiter | missing on camera cuts (trim chases across shots) |
| `--check-shaders` | **113 pass / 0 fail** (validation set); if HLSL edited, **113 compiled / 0 fail** and `/Fc` diffs confined to named instructions | any failure or changed shader count ≠113 |
| `legacyFaithful=1` run | byte-identical vanilla frame; no new writes/receipts beyond optional `[CutsceneLight] gate=lf` | new receipts/writes in lf mode |
| `tonemapOperator=0` run | operator-0 parity with pre-change `TonemapPass` | mismatch |
| `ivGradeMask=0` / `ivGradeEnable=0` run | `[IVGrade] applied=0`, no `DrawIVGrade:` body | early-out moved after `EnsureIVGradePS` |
| `[PostFX] ColourFilter_Modern` / `grading` | grading/tint steady within shot (slew-limited rgb; alpha fade untouched) | gray↔warm tint step at shot boundary |
| `preMean`/`preP99` series (BloomInfo) | within a shot `max(preMean)/min(preMean) ≤ 2.0`; no `preMean < 0.5 × neighbours ±1 s`; no `preP99<0.10` black frame between normal frames | 7.8× collapse pair (03:58:47→48) recurs |
| Letterbox bar (screenshots) | constant ±1 level per shot | 2→11 step recurs |
| Trim loop (if revived) | `[Tonemap-CutTrim]` ≤2 changes/shot, trim ∈ [0.80,1.0]; `analyze_cj_flicker --alt-min 3` → 0 flags | A-B-A-B trigger alternation |
| Device authority | `[FlushShieldReapply]` ≤5/60 s; no `[FlushDraw] s0(cop=3 …) blend=0` Class-E | churn returns |

---

## 3. Verification commands (exact)

```bash
# 0) syntax check of the checker itself (done in this lane)
python -m py_compile tools/intro_flash_check.py

# 1) acceptance checker on the fresh run (default log, rotation-aware)
python tools/intro_flash_check.py --strict
# or with explicit intro window / archive:
python tools/intro_flash_check.py --log E:/games/gtasa_skygfx_plus/skygfx_dbg.log --from 03:59:11 --to 04:00:20 --strict
python tools/intro_flash_check.py --log E:/games/gtasa_skygfx_plus/skygfx_dbg_2026-12-26_032657.log --from 02:14:04 --to 02:15:39 --strict
python tools/intro_flash_check.py --json --strict > acceptance.json

# 2) screenshot ↔ log correlation (new intro shots)
python tools/live_correlate.py --once --since-minutes 10

# 3) performance / flood / cadence view of the same log
python tools/perf_log_analyze.py --log E:\games\gtasa_skygfx_plus\skygfx_dbg.log --top 15

# 4) orchestrator-only build gate (NOT run in this lane)
python tools/fast_build.py --check-shaders

# 5) supplementary alternation report (forensics tool, existing)
python tools/analyze_cj_flicker.py --log E:/games/gtasa_skygfx_plus/skygfx_dbg.log --from <HH:MM:SS> --to <HH:MM:SS> --alt-min 4
```

---

## 4. Checker validation on pre-fix logs (executed in this lane)

### 4.1 Live log — 03:59:11 → 04:00:20 intro (known-bad baseline)

Command:
```
python tools/intro_flash_check.py --log E:/games/gtasa_skygfx_plus/skygfx_dbg.log --from 03:59:11 --to 04:00:20 --strict
```
Output summary: `windows: 1 — W0 03:59:34.353 .. 04:00:20.999 (46.65s, shots=2:
03:59:34.353..03:59:57.030, 03:59:57.419..04:00:20.999, evidence=162)`.
`Summary: 22 checks: PASS=6 WARN=1 FAIL=15 (critical FAIL=15)`, strict `EXIT=1`.

Detected known failures (all match the reports):

| Check | Status | Observed (pre-fix) |
|---|---|---|
| `light.sysdump_cutscene` | FAIL | `cut=1 samples=23 zero_pAmb=9 zero_pDir=9 pDirF0=1 lit_flips=14 pAmb=[0.00..0.43] pDir=[0.00..1.00]` (forensics §1/§3b, F3) |
| `light.peddirect` | FAIL | `samples=128 distinct_col=9 col_flips=74 heading_flips=28 heading_uniq=9 col=[0.354..1.000] PedDirectSum=suppressed=194175` (forensics F1/§2a, lighting §2) |
| `light.pedfillperf` | FAIL | `samples=5 max_spans=150972 max_flagW=106687 (71%) colW=0 dirW=0 frameSwap=0` (lighting §2.1) |
| `light.pipelights` | FAIL | `samples=45 distinct_col=11 col_flips=19 dir_flips=25 zero_dir=1 anyZero=0 anyNaN=0 col=[0.355..1.000]` (forensics §3b) |
| `light.vehambient_vehsun` | FAIL | `VehAmbient n=30 final=[0.150..0.426] osc=26 sun=[0.319..0.996] osc=16; VehSun n=32 col=[0.355..0.996] osc=17 used_live=32` (forensics §2a, render-state §2 row1) |
| `light.ambfrozen` | FAIL | `n=26 same_tick_drop_obs=7 drop_obs_pairs=8 obs_drop_pairs=9 src_flips=17` (forensics F2, render-state §2 row1) |
| `light.pedambientsum` | FAIL | `samples=18 max_flips=49 windows_with_flips=3 max_uniqOut=6` (render-state §2 row1) |
| `light.cutscenelight_receipt` | FAIL | `CutsceneLight=0 CutsceneLightSum=0 MISSING` (expected new receipts absent pre-fix) |
| `light.cutscenegate_receipt` | WARN | `CutsceneGate=0 exposure_pinned=0 PostFX-Gate=0 absent (optional)` |
| `postfx.exposure_const` | FAIL | `samples=8 distinct_exp=0.472,0.898,0.900 range=[0.472..0.900] steps=1 grade_distinct=1 artifacts=1` — catches the **0.898→0.472 exposure step** (postfx §1/RC1, forensics §1c) |
| `postfx.pass_receipts` | FAIL | `heightfog=1(gap1) ivgrade=1(gap1) mbout=1(gap1) bloom=6(gap6) ssao=3(gap3) radiosity=10 velocity=1(gap1)` — catches **gap-frame leak** at 03:59:57.3–.4 + in-shot radiosity (postfx RC5/RC8, render-state §2 row2/3) |
| `postfx.godrays` | PASS | `draw_receipts=0 enter_noise=1` |
| `postfx.clip_trim` | PASS | `cutscene_clip_trim=0 cutscene_exposure_clamp=3` (dead-code expectation) |
| `postfx.wfstage` | FAIL | `stage_lines=11 first=1 armed=1` (gap-frame wave at 03:59:57.413) |
| `state.coronadepth` | PASS | `n=24 ok=24 bad=0` |
| `state.coronablend` | PASS | `n=24 distinct=1 values=1/2/2` |
| `state.cloudshield` | FAIL | `total=5 captured_dev_zfunc8_zen0=5` (render-state §2 row4) |
| `state.flushdraw_classE` | FAIL | `FlushDraw=9 classE_recipe=1` (03:59:56.546, shader-pixel B-3) |
| `state.cmp2_post` | FAIL | `CMP2-POST=40 zen0_zf8=40` (render-state §2 row4) |
| `state.fxalphagate` | PASS | `FxAlphaGate=5 DEFER=5 PostFx.exit=5 other_tags=0` |
| `state.flushshieldreapply` | FAIL | `count=47 window=46.6s rate=60.5/min` (shader-pixel B-2/§5.6) |
| `errors.crash` | PASS | `CRASH/FAULT=0 PROBE_fault=0 external_VEH_watchdog=0 HANG=0` |

### 4.2 Archive — 02:14 whiteout run (`skygfx_dbg_2026-12-26_032657.log`)

Command:
```
python tools/intro_flash_check.py --log E:/games/gtasa_skygfx_plus/skygfx_dbg_2026-12-26_032657.log --from 02:14:04 --to 02:15:39 --strict
```
Output summary: `windows: 1 — W0 02:14:23.228 .. 02:14:42.914 (19.69s, shots=1, evidence=61)`.
`Summary: 22 checks: PASS=11 WARN=3 FAIL=8 (critical FAIL=8)`, strict `EXIT=1`.

Detected known failures:
- `light.sysdump_cutscene` FAIL: `cut=1 samples=13 zero_pAmb=5 zero_pDir=5 lit_flips=9 pAmb=[0.00..0.15] pDir=[0.00..0.52]`.
- `light.peddirect` FAIL: `samples=128 distinct_col=3 col_flips=24 heading_flips=8 rapid_pairs=25 col=[0.498..0.996] PedDirectSum=absent` — catches the 112–128 receipts in ~264 ms (forensics §0/§2a).
- `light.pipelights` FAIL: `samples=18 distinct_col=3 col_flips=2 dir_flips=7 zero_dir=1`.
- `light.cutscenelight_receipt` FAIL (missing new receipts), `light.cutscenegate_receipt` WARN.
- `postfx.exposure_const` WARN: `distinct_exp=0.898,0.900 range=[0.898..0.900]` — whiteout run is exposure-constant in-window (the 0.898↔0.472 step is the live run); WARN flags "steady but not pinned 1.000".
- `postfx.pass_receipts` FAIL: `radiosity=4` in-cutscene (render-state §2 row3; gameplay fog/WfStage after cut=0 at 02:14:42.914 excluded correctly).
- `state.cloudshield` FAIL: `captured_dev_zfunc8_zen0=2` in-window (8 in file).
- `state.cmp2_post` FAIL: `CMP2-POST=26 zen0_zf8=26` in-window (53 in file).
- `state.flushshieldreapply` FAIL: `count=4 window=19.7s rate=12.2/min`.
- `errors.crash` PASS: `PROBE_clean=2 probe_install=1 external_VEH_watchdog=0` (archive ends with clean `[PROBE] TERM code=0x00000000`; the AV archive `…_021404.log` is a different file and is not the validated 02:14 whiteout run).
- Also WARN `light.pedfillperf` (no `[PedFillPerf]` receipts in window — that receipt family didn't exist yet in the 02:14 build).
- `light.ambfrozen` PASS in-window (`n=2`, no drops in 02:14:23–42); the 0.773→0.181 drop noted in forensics for the 02:14 run happens with the 32-line cap / later lines outside this window bound (still caught by `30-s`/whole-log scanning if `--from/--to` is omitted).

### 4.3 JSON / rotation / positive-path checks (executed)

- `python tools/intro_flash_check.py --from 02:14:04 --to 02:15:39 --json --strict` → auto-selected
  rotated archive (`note: default log has no cutscene evidence in window; using rotated …_032657.log`),
  JSON parsed, final `summary={'total':22,'pass':11,'warn':3,'fail':8,'critical_fail':8}`, exit 1.
- `python tools/intro_flash_check.py --from 03:59:11 --to 04:00:20 --json` (no `--strict`) → exit 0,
  JSON valid, same 22 checks.
- Synthetic all-PASS log (temp dir, not in repo): `Summary: 22 checks: PASS=22 WARN=0 FAIL=0`, exit 0
  → thresholds are satisfiable (no contradictory checks).
- External watchdog separation verified on live lines 04:44–04:50 (377 `[VEH] code=0x…` lines →
  `external_VEH_watchdog=377(ignored)`, `CRASH/FAULT=0`, status WARN not FAIL).

---

## 5. Pre-fix baseline counts (for delta review)

| Metric | Live 03:59 window (46.65 s) | Archive 02:14 window (19.69 s) |
|---|---|---|
| `[SysDump] cut=1` samples / zero pAmb / zero pDir / pDirF=0 / lit flips | 23 / 9 / 9 / 1 / 14 | 13 / 5 / 5 / 0 / 9 |
| `[PedDirect]` lines | 128 (cap) | 128 (cap, 264 ms burst, 25 rapid pairs) |
| `[PedDirect]` distinct col / heading flips / col flips | 9 / 28 / 74 (0.354–1.000) | 3 / 8 / 24 (0.498–0.996) |
| `[PedDirectSum]` | suppressed=194175 cap=128 | absent |
| `[PedFillPerf]` | 5 samples; max spans 150972, flagW 106687 (71 %) | 0 samples |
| `[PipeLights]` | 45 samples; col flips 19, dir flips 25, zero dir 1 | 18 samples; col flips 2, dir flips 7, zero dir 1 |
| `[VehAmbient]` | 30; final osc 26 (0.150–0.426), sun osc 16 (0.319–0.996) | 1 |
| `[VehSun]` | 32; col osc 17 (0.355–0.996), all `used=live` | 5; osc 0 |
| `[AmbFrozen]` | 26 in window (32 cap); same-tick drop→obs 7; drop↔obs pairs 17 flips | 2 in window (32 cap file) |
| `[PedAmbientSum]` | 18; max flips 49, 3 windows >0, max uniqOut 6 | 8; max flips 0, uniqOut 1 |
| `[Tonemap] VAL/BloomInfo exp` | 0.898 (shot A) → 0.472 (shot B); also 0.900 Tonemap-L1; artifact 0.000/0.000 ×1 | 0.898/0.900 constant; artifact ×1 |
| `cutscene exposure clamp` / `cutscene clip trim` | 3 / 0 | 2 / 0 |
| Pass receipts (cutscene window) | heightfog 1(gap), ivgrade 1(gap), mbout 1(gap), bloom 6(gap), ssao 3(gap), radiosity 10, velocity 1(gap) | radiosity 4 |
| `[WfStage] stage=` / `[WfStageFirst]` | 11 / 1 (gap 03:59:57.413) | 0 / 0 (armed 1; waves after 42.914) |
| `[CloudShield]` dirty `zfunc=8 zen=0` | 5 / total 5 | 2 / total 8 file |
| `[FlushDraw]` / Class-E | 9 / 1 | 0 / 0 in window (22 file) |
| `[CMP2-POST]` / `zen=0 zf=8` | 40 / 40 | 26 / 26 (53 file) |
| `[FxAlphaGate]` DEFER PostFx.exit | 5 / 5 | 2 / 2 |
| `[FlushShieldReapply]` | 47 (60.5/min) | 4 (12.2/min; 80 file) |
| `[CoronaDepthExit]` OK / bad | 24 / 0 | 10 / 0 |
| `[CoronaBlend]` distinct | 1 (1/2/2) | 1 (1/2/2) |
| `[CutsceneLight]` / `[CutsceneLightSum]` | 0 / 0 | 0 / 0 |
| Crash/fault markers | 0 | 0 (clean PROBE TERM 0x0 ×2, install ×1) |

---

## 6. Rollback signs (what to revert if the next run regresses)

| Fix area | Rollback trigger | Knob / revert |
|---|---|---|
| Sticky cutscene gate (postfx P0 / render-state P1) | gameplay post-effects stay off or pop-in >1 s after cutscene end; `[PostFX-Gate]` hold leaks into gameplay receipts | reduce hold (30 frames → 15 / 750 ms → 500 ms); keep menu/pause checks separate |
| Fixed cutscene exposure (P1) | exterior intro shots too bright/dark relative to authored look (was 0.472, now ~0.898/1.0) | `tonemapCutsceneExposure` (1.0 default; try 0.85); stability independent of constant |
| Grade pins / tint slew (P2/P3) | tint fade intentionally faster than 0.5 s; grade looks flat | raise slew 0.02→0.05/frame; grade constants are one block |
| Ambient dip-hold (render-state P0) | intentional cutscene fade darkening delayed up to hold ms; held value keeps surfaces brighter | shorten `kCutsceneAmbDipHoldMs` 500→250 ms; never lower `pbrAmbientFloor`/VanillaGuard |
| Radiosity gate (render-state P2) | intro loses wanted additive glow; AO gate stale if enabled | keep off in cutscene; if required run `aoStrength=0` fixed params, never stale AO; never touch composite math |
| Canonical cutscene light (lighting P0–P2) | peds too dark vs brightest per-entity frame; scorched look change; gate misfire affecting gameplay | `cutsceneLightFmult` (0.5 default; 0.0–1.0); exempt scorched path; gate on fresh `CCutsceneMgr__ms_running` 0xB5F851; `legacyFaithful` no-op; **never re-raise col to 0.996** (whiteout) |
| Clip trim / shader floor (shader-pixel P-1/P-2) | trim limit cycle returns or exposure ramps on camera cuts; dark frame at floor | hysteresis + dt step; trim range [0.80,1.0] (or delete trim per postfx P1); shader floor change is bit-exact for legal uploads |
| Depth/sprite hardening (render-state P4) | cloud sky cards rejected / HeatHaze depth semantics broken; `[SfFlushFail]` appears | scope canonical depth to world-sprite exits + deferred atlas, keep cloud authored depth and `0x701FE9` screen-space; never disable shields |
| If **any** regression: crash `CRASH/FAULT`/PROBE nonzero, or `errors.crash` FAIL | revert last lane, rebuild, re-run checker | — |

---

## 7. Build / reconcile checklist for orchestrator

1. [ ] Confirm which lanes were actually implemented (grep source for receipt strings):
       `CutsceneLight`, `CutsceneLightSum`, `CutsceneGate`, `cutscene exposure pinned`,
       `cutscene policy`, `PostFX-Gate`, `RadOut] path=skip reason=cutscene`, `AmbCut`/`VehAmbientSum`,
       `SfFlushFail`, `Tonemap-C5`, `Tonemap-CutTrim`.
       Checker expects `[CutsceneLight]` + `[CutsceneLightSum]` for critical check 8 (missing ⇒ FAIL).
2. [ ] Resolve the radiosity decision: render-state P2 gate (checker passes) vs postfx P5 leave running
       (check 11 reports `radiosity=N` FAIL in-shot — document as accepted exception or apply P2).
3. [ ] Resolve clip-trim naming: deleted (`postfx P1`) vs revived with hysteresis (`render-state P3`/
       `shader P-2`); ensure only one owner; if revived, `postfx.exposure_const` must still be constant.
4. [ ] Build: `python tools/fast_build.py` (or `--fastest`); deploy `skygfx.asi`; confirm size/mtime.
       Keep no-HLSL-change path: `python tools/fast_build.py --check-shaders` → **113 pass / 0 fail**.
       If HLSL edited: 113 compiled / 0 fail + `/Fc` diffs per shader-pixel §4.6(2); confirm
       `TonemapLUT` operator-0 parity and `GodRays`/`DOFChain`/`VehiclePBR_Modern` untouched.
5. [ ] Runtime: launch, play a new game through prolog1 → prolog3 (or full intro). Capture ≥10
       screenshots per cutscene segment (forensics F8 / shader-pixel §5.1).
6. [ ] Run `python tools/intro_flash_check.py --strict` on the fresh log; capture `--json` as artifact.
       Require exit 0 (critical FAIL=0); review any WARNs (cutscenegate optional, steady-but-not-1.0 exp,
       FxAlphaGate 0 lines, AmbFrozen cap hit).
7. [ ] Run `python tools/live_correlate.py --once --since-minutes 10` and
       `python tools/perf_log_analyze.py --log … --top 15`; check screenshots/series per shader-pixel §5.
8. [ ] Regression runs: `legacyFaithful=1` (F12) and `tonemapOperator=0` (shader-pixel §4.6(4),(5));
       post-cutscene gameplay `[Tonemap] VAL/toe/curve`, `[PedAmbPin]`, `[PedDirect]` burst gate match the
       03:26–03:47 archive; `ivGradeEnable=0`/`ivGradeMask=0` early-out behavior.
9. [ ] Confirm receipt caps: `[CutsceneLight]` ≤16 per window + summary; `[AmbFrozen]`/`[VehAmbient]`
       caps don't exhaust before end (raise cutscene-window caps if noted); `[PedDirect]` ≤128,
       `[PedAmbPin]` ≤32 unchanged.
10. [ ] User visual sign-off: steady intro, no flashing between shots, no whiteout; record final log
        window + archive name in the delivery note.

---

Fix type: tooling+verify | Duration: 2026-12-26 04:58:00–05:10:00 UTC | Files: tools/intro_flash_check.py, docs/reports/intro-flash-acceptance.md
