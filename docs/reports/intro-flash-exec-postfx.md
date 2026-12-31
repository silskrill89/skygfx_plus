# Intro cutscene "crazy flashing lights" — POSTFX lane execution report (permanent fix)

**Lane:** implementation (postfx / exposure / tonemap / grade / radiosity / SSAO-AO)
**Date:** 2026-12-26 | **Duration:** 05:00–05:16 UTC
**Scope written:** exactly the dispatch list (12 postfx TUs + `postfx_internal.h` + this report).
**Build:** NOT run (orchestrator builds once all lanes settle). Syntax check: `cl /Zs /EHsc` with the
project's include set from `build/skygfx.vcxproj` — **all 12 edited TUs pass** (only benign
`C4005 _CRT_SECURE_NO_WARNINGS` redefinition warnings from `skygfx.h:2`; same warning class the real
build emits). No shader, INI, build-system, or `E:\games\gtasa_skygfx_plus\*` writes. `gta_sa.exe`
verified not running before first write (quiet-window check).

---

## 1. Root causes fixed (mapped to `intro-flash-postfx-plan.md` RCs)

| RC | Cause | Fix |
|---|---|---|
| RC1 | Cutscene exposure swung `0.898 ↔ 0.472` per subscene: the "cutscene clamp" bounded only the top of the timecycle reciprocal (`>1.0→1.0`), underexposure (sceneExp 0.530) passed through; carcols/sun/garage dampeners also flicker per frame | **Pinned policy**: in cutscene `sceneExposure ≡ 1.0` and `exposure = baseExposure` (brightness slider only). No sceneLuma heuristic, no dampeners |
| RC2 | Grade shape (toe/curve/br/lift/contrast) derived from `sceneLuma`, re-authored per subscene → toe 0.283→0.55, curve 0.20→0.37, br 0.070→0.000 pops | **Pinned grade constants** in cutscene (exact stable-window VAL set: toe 0.28, ct 1.15, br 0.070, lift 0.012, curve 0.20) |
| RC3 | CF tint rgb re-authored per subscene (rgba (64,64,64)→(99,100,59)/(90,23,11) in one frame) | **CF tint rgb slew-limiter** in cutscene (≤0.02/frame toward raw target; alpha untouched; statics reset outside cutscene) |
| RC4 | `s_cutsceneEvTrim` clip-trim was dead in cutscenes (its `s_pfWfEntry` input was never sampled: `FxWhiteFrameDue` required `!IsGameInMenuOrPaused()` which included the cutscene) | **Removed** (trim + `s_cutsceneEvTrim` + both receipts). Deterministic pin replaces it |
| RC5/RC8 | Gap frames (`CCutsceneMgr__ms_running` false ≥1 frame / ~0.39 s at prolog1→prolog3) ran the whole gameplay pass set (HeightFog n=1/64, IVGrade, MB, SSAO, Bloom, velocity-tex creation, WfStage) for one frame | **Sticky debounced cutscene gate** (`PostFxCutsceneActive`, 750 ms wall-clock hold) as the single source of truth; `IsGameInMenuOrPaused()` now uses it; every named pass gate also references it explicitly |
| RC6 | DrawGodRays could attempt a draw on gap frames (per-shot sun projection additive pop) | Explicit sticky gate |
| RC7 | Radiosity ran the whole cutscene uncapped (4 iterations of the 2048² front buffer), content-adaptive, amplifying every swing; consumed a **stale SSAO AO raster** after the boundary (`[RadAOC] aoRas=1920x1080` while SSAO was skip-gated) | Radiosity (shader/classic/VCS) **gated off in cutscene** (non-lf) + **same-frame AO validity** (`g_ssaoOutputFrameValid`; radiosity refuses the raster unless this frame's SSAO composite validated) |

Menu/pause behavior unchanged (menu/pause terms of `IsGameInMenuOrPaused` untouched).
`legacyFaithful` preserved: every touched gate is either modern-only, or (radiosity) explicitly
`!legacyFaithful`-guarded; `postfx_lf()` early-outs untouched.

---

## 2. Exact edits

### `src/render/postfx_state.cpp` — the gate (one source of truth)
- `PostFxCutsceneActive()`: sticky latch. Engages on raw `CCutsceneMgr__ms_running`; while raw is
  false it holds `kPostFxCsGateHoldMs = 750` ms of **wall-clock** (GetTickCount, wrap-safe) measured
  from the first raw-false frame; clears only when the hold expires (= cutscene truly ended).
  Lazy idempotent refresh: any number of calls per frame cannot drain the hold early; call order
  between passes cannot matter. 750 ms > the measured 0.39 s boundary gap (log 03:59:57.030→.419)
  with margin; the hold overlaps the end fade after a real cutscene.
- `PostFxCutsceneGateUpdate()`: once-per-frame refresh point (called at `ColourFilter_switch` entry)
  + the bounded `[CutsceneGate]` edge/hold receipts. `PostFxCutsceneActive()` itself never logs.
- `IsGameInMenuOrPaused()` cutscene term: raw flag → `PostFxCutsceneActive()`.

### `src/render/postfx_internal.h`
- Declares `PostFxCutsceneActive()` / `PostFxCutsceneGateUpdate()` (seam: postfx_state.cpp) and
  `extern bool g_ssaoOutputFrameValid` (seam: postfx_ssao_overhaul.cpp) with the contracts above.

### `src/render/postfx_colourfilter_switch.cpp`
- `PostFxCutsceneGateUpdate()` at entry (after the config null guard, before any pass gate reads it).
- `g_ssaoOutputFrameValid = false;` at the per-frame invalidation spot (next to `s_pfWfEntry.valid`).

### `src/render/postfx_colourfilter_modern.cpp`
- `isCutscene = PostFxCutsceneActive()` (was raw flag) — keeps clamp/night-guard/pins active through
  boundary frames; `[Tonemap] TC ... cutscene=%d` now reports the latch (field format unchanged).
- Exposure policy (was :300-367): `sceneExposure` computed only when `!isCutscene` (gameplay formula
  bit-identical); in cutscene `sceneExposure = 1.0` and `exposure = baseExposure` (brightness slider
  only). **Deleted**: the top-only `cutscene exposure clamp` block + receipt, and the whole
  `s_cutsceneEvTrim` clip-trim block + receipt. Interior clamp (`isInterior && sceneExposure > 1.0`)
  and the minExpFloor/night-floor/auto-exposure blocks unchanged (night floor already keyed off
  `isCutscene`, now sticky).
- Grade pins after the grade block: in cutscene `toeStrength=0.28, gradeContrast=1.15,
  gradeBrightness=0.070, gradeLift=0.012, gradeCurve=0.20` (the logged stable-window VAL set).
  `blackLift/keyStrength` (config) untouched; `colorFilterEnable=0` identity bypass still overrides.
- CF tint slew (before luma extraction): in cutscene `raw_r/g/b` slew toward their raw target at
  ≤0.02/frame, per-channel statics snap on engage and reset on `!cs`; `a1/a2` alpha untouched
  (fades ride through; one-frame authoring pops absorbed).

### `src/render/postfx_atmos.cpp`
- `DrawHeightFog`: menu/pause gate now also emits the throttled hold-proof receipt when the latch is
  spanning a raw-false gap; the raw `CCutsceneMgr__ms_running` check replaced by
  `PostFxCutsceneActive()` (defence in depth). `DrawGodRays`: explicit
  `IsGameInMenuOrPaused() || PostFxCutsceneActive()`.

### `src/render/postfx_temporal.cpp`
- `DrawVelocityBuffer` + `DrawMotionBlur` gates: explicit `|| PostFxCutsceneActive()` (gap frames
  used to create the velocity texture / run MB for one frame). Local prototype added (this TU does
  not include `postfx_internal.h`; `postfx_temporal.h` is out of scope).

### `src/render/postfx_fx_post.cpp` (4 gates) / `postfx_fx_passes.cpp` (2 gates) /
### `src/render/postfx_ivgrade_draw.cpp` (1 gate)
- Bloom / CA / FilmGrain / FXAA3 / SunShafts / DOF / IVGrade: explicit
  `|| PostFxCutsceneActive()` at each pass gate (self-documenting per site, robust to any future
  central-helper refactor). Runtime cost: one boolean branch.

### `src/render/postfx_ssao_overhaul.cpp`
- New `g_ssaoOutputFrameValid`: cleared as the FIRST statement of `DrawSSAO_Overhaul` (before every
  early return) and at `ColourFilter_switch` entry; set true only when the composite passes
  `aoOk` (upOk AND `ValidateSSAOOutput`). Gate line explicit `|| PostFxCutsceneActive()`.

### `src/render/postfx_radiosity_body.cpp`
- Cutscene gate after the null guards, before the breadcrumb/VCS dispatch:
  `if(!legacyFaithful && PostFxCutsceneActive())` → `[RadPost]` skip receipt (throttled), return.
  Covers shader + classic FF + VCS variants in one place. Under `legacyFaithful` the dispatch is
  byte-identical to before.

### `src/render/postfx_radiosity.cpp`
- `Radiosity_shader` defence gate (same latch; `postfx_lf()` already excludes lf).
- AO gate: `RadiositySSAOOutputRaster()` is consumed only when `g_ssaoOutputFrameValid`, else NULL →
  existing white fail-open (`strength=0`, `lerp(1,ao,0)==1`). `[RadAOC]` receipt reports the same
  gated view (`aoRas=0x0 c2.x=0.000` whenever SSAO did not validate this frame).

### `src/render/postfx_receipts.cpp`
- `FxWhiteFrameDue` cadence term `CCutsceneMgr__ms_running ? 8u : 30u` →
  `PostFxCutsceneActive() ? 8u : 30u` (receipt gate rides the latch). `needClamp` already rides
  `IsGameInMenuOrPaused()` (now sticky) so the bloom input clamp cannot open on gap frames. The
  dead cutscene trim consumer is gone (see modern.cpp); the live pair remains: `[WhiteFrame]` debug
  receipt + DrawBloom input clamp. `postfxDumpDebug`/cadence cost bounds unchanged.

---

## 3. Proof receipts — exact formats (all bounded: edge / change-only / throttled)

| Receipt | Trigger | Format (verbatim) |
|---|---|---|
| `[CutsceneGate] engage` | edge (latch engages) | `[CutsceneGate] engage raw=%d holdMs=%u (sticky cutscene postfx policy on)` |
| `[CutsceneGate] hold` | throttled 2 s (`csgate_hold`), only while raw=0 & latch holds | `[CutsceneGate] hold raw=0 gapMs=%u holdMs=%u (subscene boundary frame suppressed)` |
| `[CutsceneGate] release` | edge (hold expired) | `[CutsceneGate] release raw=0 holdMs=%u (cutscene truly ended, gameplay postfx resume)` |
| `[Tonemap] cutscene exposure pinned` | change-only (engage + any exp change >0.0005) | `[Tonemap] cutscene exposure pinned: exp=%.3f base=%.3f sceneExp=1.000 (timecyc+histogram ignored)` |
| `[Tonemap] cutscene tint slew` | throttled 2 s, only when a slew actually clamps | `[Tonemap] cutscene tint slew: r=%.3f->%.3f g=%.3f->%.3f b=%.3f->%.3f (target pop absorbed)` |
| `[RadPost] path=skip` | throttled 2 s (`radpost_cs`) while gate skips radiosity | `[RadPost] path=skip reason=cutscene-sticky (radiosity held off through cutscene gate)` (body) / `... (Radiosity_shader direct-caller defence)` (defence) |
| `[PostFX] DrawHeightFog skip` | throttled 2 s (`hfog_csgate`), raw=0 & latch hold | `[PostFX] DrawHeightFog skip: cutscene-sticky (raw ms_running=0, latch hold)` |

**Deleted receipts** (code removed): `[Tonemap] cutscene exposure clamp: ...`,
`[Tonemap] cutscene clip trim: ...`.
**Field contracts kept:** `[SysDump]` untouched (not in scope); `[Tonemap] TC/VAL/Tonemap-L1`,
`[BloomInfo]`, `[RadOut]`, `[RadAOC]`, `[WfStage]` key=value field names/formats unchanged
(`tools/live_correlate.py` parses generic `tag` + `k=v`; the new lines are additive under existing
tags `Tonemap`/`PostFX` and the new tag `CutsceneGate`/`RadPost`). Note `[Tonemap] TC ... cutscene=%d`
now prints the sticky latch (1 through boundary gaps) instead of the raw flag — semantics documented
here; format unchanged. `postfx_wfreceipt.cpp` still prints the RAW flags in BloomInfo by design
(its contract is "what the game's flag was") — out of scope, unchanged.

---

## 4. Expected log acceptance greps (next intro run)

1. `grep "\[CutsceneGate\]"` → `engage` at intro start, `hold raw=0 ...` lines at each subscene
   boundary (03:59:57-era) **instead of** pass executions, `release` ~750 ms after the cutscene ends.
2. `grep "\[Tonemap\] VAL exp="` → every line in the intro window identical
   (`exp=1.000` with the default brightness slider 256 — NOTE: this lane's pin is brightness-slider
   only, so the constant is `baseExposure`, not the old 0.898 product; constancy is the criterion).
   `[Tonemap-L1] sceneExp=1.000`, no `0.472` era, no `0.898↔0.472` swing.
3. `grep -c "cutscene exposure clamp\|cutscene clip trim"` → **0** (code removed).
4. `grep "\[Tonemap\] cutscene exposure pinned"` → 1 line per cutscene engage (+ slider changes).
5. Zero `DrawHeightFog:`, `DrawGodRays: sun=`, `DrawIVGrade:`, `MBOut drew=1`, `DrawSSAO_Overhaul
   composite`, `bloom_mip created`, `[WfStage]` emissions between first `engage` and `release`
   (+750 ms). `DrawHeightFog skip: cutscene-sticky` present (throttled) at boundaries.
6. `grep "\[RadPost\]"` → `path=skip reason=cutscene-sticky` through the intro; **no** `[PostFX]
   Radiosity:`, `[RadOut] path=PS`, `[RadOut] path=FF` in the intro window; `[RadAOC]` absent in
   cutscene and `aoRas=... c2.x` non-zero only on frames where SSAO composited (`aoOk=1`).
7. Gameplay regression: post-cutscene `[Tonemap] VAL/toe/curve` match pre-change values for the same
   in-game hour; interior clamp receipt still fires in interiors; garage dampen still applies;
   radiosity `[RadOut] path=PS ...` unchanged outside cutscenes.
8. `legacyFaithful=1` run: byte-identical vanilla frame (no lf-path touched; radiosity gate is
   `!legacyFaithful`-guarded).
9. Shaders: no HLSL changed → `python tools/fast_build.py --check-shaders` must report 113/0
   (orchestrator's build step).

## 5. Validation performed in this lane

- Scope idempotency: grep-verified every touch target before first write; write scope matched the
  dispatch list exactly (13 files + report). Out-of-scope raw-flag consumers
  (`postfx_wfreceipt.cpp:306,318`, `coronaShield.cpp:658`, `postfx_smaa_pass.cpp:666`,
  `postfx_ssao.cpp:360`, `postfx_pipechain.cpp:327`) verified to route through
  `IsGameInMenuOrPaused()` (now sticky) or intentionally report the raw flag; none edited.
- Quiet-window check: `gta_sa.exe` not running before first write (re-verify before deploy).
- Syntax: `cl /Zs /EHsc` over all 12 edited TUs with the vcxproj include set →
  `SYNTAX_OK_ALL_12` (session temp `introflash_syntax_check.bat`). Not compiled to OBJ, not linked,
  not deployed (orchestrator owns builds).

## 6. Out-of-scope residuals (route to owners; NOT blocking)

1. `postfx_wfreceipt.cpp:328` `passRuns` misreads as "bloom off" when it is "cutscene skip" —
   wording/field change is a `postfx_wfreceipt.cpp` (lane not this one) edit; left unchanged to
   protect the receipt contract.
2. `postfx_depth.cpp:151-157` `RadiositySSAOOutputRaster()` still returns the raster
   unconditionally — hardened at the consumers instead (radiosity AO gate + frame-valid stamp), so
   the fix is complete for every live consumer; a future accessor-side guard would be belt+braces.
3. Lighting-side primary flash driver (PBR/ped game-ambient latch oscillation, `[PedAmbientSum]
   flips=49`) is the lighting lane's P0 — this lane only removes the postfx contribution.
4. `postfx_smaa_pass.cpp:666` SMAA temporal condition reads `IsGameInMenuOrPaused()` — already
   sticky via the central helper (verified); explicit `!PostFxCutsceneActive()` left to its lane.

## 7. Risks / tuning knobs

- Fixed cutscene exposure raises exterior subscenes (0.472 → slider base, +0.9 stop vs the old dark
  era). Desired direction (04:00:16 screenshot was dark/flat); if a shot feels hot, the ONE knob is
  the pinned constant in `postfx_colourfilter_modern.cpp` (`exposure = baseExposure`) — never
  reintroduce a per-frame heuristic.
- 750 ms hold after a true cutscene end delays gameplay postfx by ≤750 ms (overlaps the end fade).
  Knob: `kPostFxCsGateHoldMs` in `postfx_state.cpp`; shrink only after `[CutsceneGate] hold` logs
  prove the measured gap is smaller.
- Tint slew (0.02/frame) softens intentional fast rgb fades to ≤0.5 s at 30 fps; alpha fades (the
  real fade channel) untouched. Knob: `kCsTintSlew`.
- Removing the clip trim re-exposes the 12.5% wall clip at intro start in the raw histogram; accepted
  (stability first; pinned policy is ≤1.0 so no over-exposure). Never reintroduce histogram trim.

---

Fix type: permanent fix (postfx cutscene gate + pinned exposure/grade + radiosity/AO gating + receipts) | Duration: 2026-12-26 05:00–05:16 UTC | Files: src/render/postfx_state.cpp, src/render/postfx_internal.h, src/render/postfx_colourfilter_modern.cpp, src/render/postfx_colourfilter_switch.cpp, src/render/postfx_temporal.cpp, src/render/postfx_atmos.cpp, src/render/postfx_fx_post.cpp, src/render/postfx_fx_passes.cpp, src/render/postfx_ssao_overhaul.cpp, src/render/postfx_radiosity.cpp, src/render/postfx_radiosity_body.cpp, src/render/postfx_ivgrade_draw.cpp, src/render/postfx_receipts.cpp, docs/reports/intro-flash-exec-postfx.md
