# Grading contrast fix — R1-A (option A) + bounded range control

Date: 2026-12-27. Lane: FINISH-WAVE fix lane, per `docs/reports/grading-tonemap-finish.md`
(§4 proposals, §5 DoD) + `docs/reports/re5-r1-decision.md` (option A) + `docs/reports/
decisive-batch-look.md` (sky ratio 0.74→0.42 regression) + `docs/reports/change-playbook.md`
§4 look-preservation. **No build/deploy, no taskkill, no `E:\games`/INI/config/menu writes**
(game pid 4984 may be running). Write scope honored: 5 source/shader files + this report.

Baseline being corrected (newest batch, 28 shots, `grading-tonemap-finish.md` §1a):
mean **65.6** / p95 **90.9** / std **24.3** / p5 28.8 vs film refs **81.8 / 129.5 / 34.6** /
p5 22.8 — flat + dim, ~20 % under-exposed range, no specular pop ("customs tempenny's car
is basically grey").

---

## 1. Task 1 — R1-A: adaptation direction (option A)

### Root cause (two defects, both confirmed in-tree)

- **Defect B (inverted sign).** `AdaptDirection` semantics: `dir=+1` estimate rising = image
  BRIGHTENING = **dark** adaptation; `dir=-1` image DIMMING = **light** adaptation
  (`postfx_luminance.cpp:405` comment). All three scale tests applied `kAdaptDarkScale=0.5`
  on `dir < 0`, i.e. they halved the LIGHT direction and ran DARK at full speed — the
  reverse of RE5 ("few moments" light, "few seconds" dark; `re5-r1-decision.md:12-16`).
- **Defect A (wrong key source).** The caller passed `exposure` — the CPU mood product
  (`baseExposure*carcols*sun*garage`, `postfx_colourfilter_modern.cpp:486-492`), which in
  auto mode **drops `sceneExposure`** (`if(!autoExposureOn) exposure *= sceneExposure`), so
  the deadband reference tracked sun/garage/carcols, not scene brightness travel
  (`re5-r1-decision.md:7-10`).

### Edits (exact)

| File:line | Edit |
|---|---|
| `src/render/postfx_luminance.cpp:397-411` | Comment block rewritten: direction semantics + R1-A sign history (was :402-404, claimed the opposite of the old code) |
| `src/render/postfx_luminance.cpp:441-443` | `HystereticAdaptSpeed`: `AdaptDirection(...) < 0` → `> 0` (dark = slow) |
| `src/render/postfx_luminance.cpp:470-474, 482` | dt-normalized + `kAdaptDarkScale` comments now name `dir > 0` as dark |
| `src/render/postfx_luminance.cpp:503-504` | `DtNormalizedAdaptSpeed`: `dir < 0` → `dir > 0` (dead caller, kept consistent) |
| `src/render/postfx_luminance.cpp:527-540` | `ComputeCEAdaptSpeeds`: `dir < 0` → `dir > 0`; receipt now prints `lightRate=... darkRate=...` (decision-report clarification, `re5-r1-decision.md:58`) |
| `src/render/postfx_colourfilter_modern.cpp:570-584` | **Defect A fix**: `float adaptKey = exposure * sceneExposure;` passed to `ComputeCEAdaptSpeeds`/`HystereticAdaptSpeed`. Full estimate = the auto=0 exposure and the same product the `RunFrameExposure` fallback uses; rises when the scene darkens (dark, slow), falls when it brightens (light, fast) |
| `shaders/ps/LuminanceAdapt.hlsl:21-33, 93-96` | **c0 layout contract documented** (comment-only): the shader consumes only the *pre-selected* speed (`c0={eyeS,rangeS,0,0}`), never a direction — so the asymmetric pair stays CPU-side and **no 4-coefficient c0 redesign is needed** ("align … if the shader consumes it": it does not). Measured-lum GPU direction stays R2 |
| `src/core/main_config.cpp:1710-1715` | Fresh/missing-key default `tonemapAutoExposure` `legacyIni ? 0 : 1` → **`0`** (decision report §4 item 2; explicit INI value still wins, live INI carries `0` → disk unchanged) |

Formula/constant rationale: kept `kAdaptDarkScale = 0.5f` (no new INI key, per
`re5-r1-decision.md:57`). At `tonemapAdaptSpeed=0.12`: light 1.0/s (tau 1 s), dark 0.5/s
(tau 2 s) = RE5 timing.

**Live behavior proof (auto=0):** every changed executable statement sits behind
`if(autoExposureOn)` (`postfx_colourfilter_modern.cpp:565`) — `AdaptDirection`,
`HystereticAdaptSpeed`, `ComputeCEAdaptSpeeds` have no other call sites (grep: only
`:581/:583` + internal). `RunFrameExposure` is not called, cutscene pin forces
`autoExposureOn=false`, `legacyFaithful` early-returns above. Receipts `[Tonemap-L1] auto=0`,
`[EyeAdapt]` unchanged; no `[LumAudit]`/`dt-adapt` lines on auto=0. Night baseline: untouched
at auto=0 (all night exposure math untouched).

## 2. Task 2 — A4 gate sign check: **VERIFIED CORRECT, NO FIX NEEDED**

- **Gate semantics** (`src/core/weather.cpp:159,198-219`): `gate=0` on entry; every bail-out
  (no config, lf, cutscene, clock outside 08-17, sky luma ≤0.25, chroma >48) leaves gate 0 →
  `g_bldSkyGate=0`. Gate > 0 only for **grey overcast daylight** (sky chroma ≤ 24–48;
  clear cerulean chroma 108 → `gate<0` → break).
- **Consumer** (`postfx_colourfilter_modern.cpp:233-234`): `if(!PostFxCutsceneActive() &&
  g_bldSkyGate > 0.0f) TINT_STRENGTH = 0.35f - 0.20f*g_bldSkyGate;` → on a **clear day
  gate=0, condition false, TINT_STRENGTH stays 0.35 = pre-A4 behavior byte-for-byte**
  (A4 adds only its `[Overcast] A4 CF tint strength=0.350 gate≤0` receipt — the logged line
  is the *disengaged* state, not a firing tint).
- **Direction**: under overcast the tint is *weakened* 0.35→0.15, i.e. blended toward
  neutral. Full tint attenuates blue (`b=0.809` → blue ×0.933 at strength 0.35), so the
  weak-tint direction **reduces** blue darkening — it can never darken a clear cerulean sky,
  and it does not run on clear days at all. A1's lift (`weather.cpp:204-216`) is positive-only
  ("never dimmer").
- The look-audit "day-sky darkening suspect" is the **pre-A4 base tint itself** (vanilla SA
  colorfilter hue at 0.35) — changing that base would break the "clear-day byte-identical to
  pre-A4" requirement, so it was **left untouched** (base-reduction remains grading-report
  §4 #2, unsigned).

## 3. Task 3 — A5 gradeLift re-derived: 0.018 → **0.026**

`postfx_colourfilter_modern.cpp:640-653`: `gradeLift = clouds*0.014f + (1-fog)*0.012f`
(was `0.010/0.008` = 0.018, halved from 0.034 — part of the flat/dim gap).

Rationale: 0.026 sits midway between the shipped 0.018 and the old accepted 0.034, i.e.
it moves **toward** the accepted-night band (VAL lift 0.031–0.035, `change-playbook` §4.1),
never away — night VAL lift goes 0.018 → ~0.026 (old 0.031-0.035). Night-safe mechanism
unchanged: `PostGrade` weights lift by `adaptive` (0 below sceneLuma 0.04) → effective night
lf ≈ 0.011 (old ≈ 0.014, current ≈ 0.008). Cutscene pin `gradeLift=0.012` (`:672`) and
identity-grade `=0` (`:793`) untouched. Range-preserving variant rejected: the lift is
already re-grounded by the range stage's black point in task 4 (subtract-after-lift), which
anchors blacks while the lift feeds mids — both effects without a second custom curve.

## 4. Task 4 — bounded range/contrast control (the user's explicit ask)

### Where

`shaders/include/Tonemap.hlsli` — the only shared post-tonemap stage that receives
`sceneLuma` (both `TonemapPass.hlsl` operator 0 and `TonemapLUT.hlsl` include it; call sites
out of write scope, so the control lives **inside `PostGrade`**, which runs after
Hable+sRGB, before FilmicGrading/blackLift/PivotCurve).

- Constants `kTonemapRangeLo/Hi/Black/Gain = 0.28 / 0.46 / 0.05 / 0.45` —
  `Tonemap.hlsli:310-331` (code constants, no new INI key: live INI keys are out of scope
  and `tonemapCurve*`/`ct` cannot express this — see below).
- Stage `Tonemap.hlsli:378-394`:
  `amt = saturate((sceneLuma-0.28)/(0.46-0.28)); c = (c - 0.05*amt) * (1 + 0.45*amt);`
  (final `saturate` was already there).

### Why a levels stretch and not pivot-0.5 contrast / S-curve

The image sits **entirely below mid-grey** (mean 0.257, p95 0.356). Pivot-0.5 contrast
(`(c-0.5)*ct+0.5`, the existing `ct`) *lowers* both mean and p95 at these levels — it can
only darken. The smoothstep S-curve (`gradeCurve`) also darkens below 0.5. Every level the
film refs gain lives between the black point and ~0.7, so the control pivots **at the black
point**: a linear levels stretch `out=(c-bp)*gain` expands range with constant slope →
**std scales with gain (contrast preserved), no knee, no crush**. It is bounded (amt∈[0,1]
→ bp ≤ 0.05, gain ≤ 1.45, saturate on output) and **exactly identity when amt=0**
(`(c-0)*1 == c` in IEEE fp).

### Constant derivation (forward model from the measured batch)

Downstream of `PostGrade` ≈ luma-neutral FilmicGrading + affine blackLift
(`c*0.985+0.015`) + identity PivotCurve ⇒ `final ≈ 0.985·postgrade + 0.015`. Inverting the
NEW batch: p5 0.0995, mean 0.246, p95 0.346, std 0.0967. Add the A5 lift delta
(0.018→0.026, amplified through S-curve/ct ≈ +0.005/+0.010): p5 0.104, mean 0.256, p95
0.356. Apply `bp=0.05, gain=1.45` → p5 0.078, mean 0.299, p95 0.444, std 0.141 → re-apply
downstream:

| Stat | Now | Predicted | DoD target | Verdict |
|---|---:|---:|---|---|
| mean | 65.6 | **~79** | 75–82 | ✓ |
| p95 | 90.9 | **~115** | 110–129 | ✓ |
| std | 24.3 | **~35** | ≥30 | ✓ |
| p5 | 28.8 | **~24** | 14–33 | ✓ (blacks anchored, not crushed) |
| crush <30.6 | ~4 % day | est. 6–8 % | <10 % | ✓ watch |
| sky luma | 76 | ~93 (brightened) | ≥105 refs | partial — never dimmed; sky lane owns the rest |

### Night / cutscene / interior safety (identity by construction)

`amt` gates on **sceneLuma**: night 0.02–0.15, dawn ~0.10, interiors & cutscenes (game zeroes
timecyc ambient+directional → sceneLuma 0) and the identity-grade bypass (CPU forces 0) all
land at `amt=0` → PostGrade output **bit-identical**. Dusk with sun up (sceneLuma 0.548) gets
full strength → predicted dusk mean ~65, p95 ~155: **FLAG dusk A/B** (DoD dusk p95 ≤~150).
Night A/B still required for A5 lift (task 3). Cutscene pins (toe/ct/br/lift/curve) and
`[Tonemap] cutscene exposure pinned` untouched.

### CPU receipt

`postfx_colourfilter_modern.cpp:798-817` — change-only, bucketed per 0.1 amt (A4 pattern),
constants mirrored from the HLSL set with a keep-in-sync contract comment:
`[Contrast] range amt=1.00 bp=0.050 gain=1.45 window=[0.28..0.46] lift=0.026 ct=1.12 sceneLuma=0.510`.

### Why not config keys

`tonemapCurveHighs/Mid` drive `PivotCurve` (c8) at the output — but its high-side gain only
acts **above** the pivot (0.5); p95 0.356 never reaches it, and lows only darken. `ct`
(`c6.y`) pivots at 0.5 (darkens this image). Both live INI values (0/0/0.5, ct≈1.10) are
§4.1 accepted-night keys that must not move without sign-off. Hence bounded code constants.

## 5. Contraindications honored (task 5)

Sky not dimmed (stage only brightens ≥0.28 sceneLuma; A1 lift untouched); no GTA settings
read/written; `tonemapOperator=0` Hable path untouched; auto-exposure NOT re-enabled live
(default → 0, live key unchanged); no INI/config/menu file edited; no
VehiclePBR/buildingPipe/other-postfx file touched; BurleyDiffuse not wired; A4 gate left
as-is after verification.

## 6. Validation (run this session; no build/deploy)

```
$ cmd //c zs_grading_check.bat   # cl /Zs, VS2022 x86 (vcvars32), Release|Win32
                                 # defines+includes copied from build\skygfx.vcxproj
postfx_luminance.cpp             -> CL_EXIT=0
postfx_colourfilter_modern.cpp   -> CL_EXIT=0   (only pre-existing skygfx.h:2 C4005)
main_config.cpp                  -> CL_EXIT=0
$ python tools/fast_build.py --check-shaders
  Validating 113 shader entry points with 16 workers...
  113 passed, 0 failed            -> All shaders valid (LuminanceAdapt.hlsl +
                                     Tonemap.hlsli changes recompile; CSO re-embed
                                     happens on the next full build, not this lane)
```

Skipped by instruction: `tools/fast_build.py` build/deploy, `taskkill`, any `E:\games`/INI
write (game pid 4984 may be running) → runtime receipts below need the next launch.

### Expected receipts after the next build+launch

- `[Contrast] range amt=... bp=... gain=... window=[0.28..0.46] lift=0.026 ct=... sceneLuma=...`
  (change-only; bucket 0 once at night/interior/cutscene).
- `[Tonemap] VAL ... lift=0.026 ...` (was 0.018; `ct` unchanged 1.10-1.12).
- `[Tonemap-L1] auto=0`, `[EyeAdapt] ...` unchanged, **no** `[LumAudit]`/`dt-adapt` on live
  auto=0; `[Tonemap] cutscene exposure pinned` unchanged; `[Overcast] A4 CF tint
  strength=0.350 gate≤0` on clear days (unchanged).
- Dormant auto=1 (only if INI flipped): `[Tonemap] dt-adapt CE: ... lightRate=1.00/s
  darkRate=0.50/s rangeRate=4.00/s ... dir=+1` when walking into darkness (slow),
  `dir=-1` when brightening (fast) — direction now also flips on interior/night entry
  (`adaptKey` includes `sceneExposure`).

### Night-regression / re-tune flags

1. **Night A/B required** for A5 lift (VAL lift 0.018 → ~0.026, moves toward the old
   accepted 0.031–0.035; effective night `lf` ≈ 0.011 vs old 0.014). Range control itself
   is identity at night by construction — verify `[Contrast] amt=0.00` at night.
2. **Dusk A/B required**: dusk sceneLuma 0.548 → full range strength; predicted dusk mean
   ~65 / p95 ~155 (watch DoD p95 ≤~150). Mitigation if it overshoots: raise
   `kTonemapRangeHi` (0.46 → 0.55) or lower `kTonemapRangeGain` — single constants.
3. **P0-radiosity confound**: constants were derived from the P0-broken batch (flatness is
   partly that bug). After the radiosity repair relaunch, re-measure; if mean/p95 overshoot,
   walk `kTonemapRangeGain` 0.45 → 0.35 before touching anything else.
4. Crush/day and clip85 after the stretch are estimates (6–8 %, <1 %) — confirm on the
   DoD capture set; the stretch maps final ≥~0.66 to clipped white (sun disc/speculars).
5. Not moved (needs separate sign-off): §4.1 night keys, `TINT_STRENGTH` base 0.35,
   `tonemapCurve*`, YCbCr row.

Fix type: tonemap/contrast finish (R1-A + range control) | Duration: ~55m | Files: shaders/include/Tonemap.hlsli, shaders/ps/LuminanceAdapt.hlsl, src/render/postfx_luminance.cpp, src/render/postfx_colourfilter_modern.cpp, src/core/main_config.cpp, docs/reports/grading-contrast-fix.md
