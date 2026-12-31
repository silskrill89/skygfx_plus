# Building ↔ Sky consistency — code fix (A1, A2, A4, A5)

Date: 2026-12-27. Code lane implementing the ranked plan in
`docs/reports/building-sky-consistency.md` (analysis lane, read-only, unchanged).
**Scope: A1, A2, A4, A5 only.** A3 is another lane's file (deferred, see §6).
No INI/config/menu writes (the orchestrator's INI quick wins — `vcsTrails 1→0`,
`tonemapBlackLift 0.02→0.015`, backup `.bak_bldsky_20261227` — were already applied
and are not touched here). No build, no deploy, no `taskkill`, no `E:\games` writes
(game pid 15304 running throughout).

**Path correction:** the lane brief said `src/render/weather.cpp`; the file does not
exist there. The report's ground truth is **`src/core/weather.cpp`** — that is the
file edited.

---

## 1. Root cause recap (from the analysis report)

At in-game 14:50–15:11 the game sits in **weather slot 16 `RAINY_COUNTRYSIDE`**
(`wx=0/16@0.85 → 16/0@0.20`), whose Midday sky is neutral grey
**`skyTop=(80,80,80)`, `skyBot=(70,70,70)`** (`data/timecyc.dat:316,318`) — luma ≈ 0.31,
chroma 0. Four mod-side factors then break the balance against that sky:

1. **Grey source sky** (primary): weather-16 sky is 80/70 with a 10-level gradient;
   postfx multiplies it by ~0.72–0.82 → measured sky luma 57–69.
2. **Ambient never follows the sky down**: weather-16 keeps `Amb_Obj=186` (0.729) and
   `Dir=(255,255,255)`; `ClampAmbientToSky` wants to cut ambient 25–45% but
   `ApplyVanillaGuard` (`pipeline_ambient.cpp`) maxes it straight back to the game's
   object ambient → final ambient 0.65–0.80 vs visible sky ≈ 0.31.
3. **VCS additive veil**: live `vcsTrails=1` composited the blurred frame twice at
   blend 127/255 (~0.9× additive) → mids lifted, contrast flattened. **Now off via
   INI (orchestrator), expected receipt `[PostFX] Radiosity: ff=1 vcs=0 …`.**
4. **Grade lifts**: `tonemapBlackLift=0.02` (floor ≈ 5/255) and
   `PostGrade gradeLift = clouds*0.020 + (1-fog)*0.015 = 0.035`
   (`postfx_colourfilter_modern.cpp:604`) → +8/255 black push; plus the 0.35
   colour-filter tint turning the grey sky olive (`r=.944 g=.962 b=.906`).

Net effect: **building/sky luma ratio 1.15–1.84 in the dark window vs 0.41–0.77 in the
old day refs**. Rule applied throughout: **sky is the reference — lift/chroma the
overcast sky and pull buildings/atmosphere toward it; never dim the sky, never reduce
global exposure.**

## 2. Exact edits

### A1 — overcast-day sky lift + chroma — `src/core/weather.cpp`

| What | Lines |
|---|---|
| Shared gate globals `g_bldSkyGate` / `g_bldSkyRefL` + constants (`kOvercastSkyLMin=0.25`, `kOvercastChromaFull=24`, `kOvercastChromaNone=48`), `CutsceneLight_GateActive` extern, `Weather_SkyLuma`, `Weather_SetChroma` | 98–150 |
| `Weather_OvercastSkyLift()` — gate computation + per-channel lift, single-exit `do{…}while(0)`, change-only `[Overcast] A1` receipt | 152–235 |
| Gate **reset first** in `Weather_Update()` (before every early return: missing timecyc / special colour state / out-of-range weather) | 237–244 |
| Call site: vanilla branch (`altTimecycEnable=0`), **before** `Weather_LogHour` so `[WxHour]`/`[SysDump]` print lifted values | 345–349 (call at **348**) |

Lift transform (positive deltas only, scaled by gate, clamped to 255):

```
skyTop += gate * (+10, +50, +105)     // (80,80,80)   -> (90,130,185)
skyBot += gate * (+35, +55,  +75)     // (70,70,70)   -> (105,125,145)
```

Reference frame (weather-16 Midday) = report A1's target, ≈ +55 % luma, B−R +95 instead
of 0. Applied to the *live* mixed values each frame, e.g. 14:58 `(79,80,83)/(69,71,73)`
→ `(89,130,188)/(104,126,148)` (gate 1.0, chroma 4, refL 0.296).

### A2 — overcast-day ambient cap toward the sky — `src/render/pipeline_ambient.cpp`

| What | Lines |
|---|---|
| `extern g_bldSkyGate / g_bldSkyRefL`, `kOvercastAmbCap = 1.25f`, `CapAmbientToOvercastSky()` | 200–254 (cap fn at **228–254**) |
| Call in `GetTimecycleAmbientPBR()` as the **last stage**, after the `pbrAmbientFloor` block, before `AmbientSanitizeFinal(out,"5")` (so `[AmbChain] … final=` shows the capped value) | **1093** |

`cap = 1.25 × g_bldSkyRefL` (PRE-lift sky luminance, so the A1 lift cannot loosen it);
the cut `k = cap/ambL` is scaled by the gate strength so the weather-16→0 blend ramps it
off instead of popping. Non-finite guard (`k>0 && k<=1`) before use.

### A4 — overcast-neutral colour-filter tint — `src/render/postfx_colourfilter_modern.cpp`

| What | Lines |
|---|---|
| `extern float g_bldSkyGate;` (file scope, above the function) | 108–112 |
| `TINT_STRENGTH = 0.35f` → `0.35 - 0.20*gate` when `!PostFxCutsceneActive() && gate>0` (0.35 → **0.15** at full gate) + change-only bucketed `[Overcast] A4` receipt | 224–243 (edit at **233–243**) |

### A5 — halve the PostGrade cloud/fog lift — `src/render/postfx_colourfilter_modern.cpp`

| What | Line |
|---|---|
| `gradeLift = clouds*0.020 + (1-fogFactor)*0.015` → **`clouds*0.010 + (1-fogFactor)*0.008`** (0.035 → 0.0179 at `clouds=1.00`) + rationale comment | **637** (comment 630–636) |

## 3. Gating logic (one shared contract)

`Weather_OvercastSkyLift()` computes the gate **every frame from the game's own
`m_CurrentColours`** (`CTimeCycle::CalcColoursForPoint` rewrites them each frame before
`RenderScene_before` → `Weather_Update()`, `main_scene.cpp:551`) and publishes:

* `g_bldSkyGate` (0…1) — overcast-day **strength**, computed **before** the lift;
* `g_bldSkyRefL` (0…1) — **pre-lift** sky luminance (Rec.709), the sky reference A2 caps against.

Both are consumed by A2 and A4 (declared `extern` in those TUs; write scope = these files,
no header edits).

Gate conditions (all must hold, else `gate = 0` and every consumer is bit-identical):

| # | Condition | Blocks |
|---|---|---|
| 1 | `config != NULL && !config->legacyFaithful` | legacy path |
| 2 | `!CutsceneLight_GateActive()` (project gate, raw `CCutsceneMgr` + sticky hold, folds false under `legacyFaithful`) | intro/cutscene pins |
| 3 | clock `08:00–17:59` (`CClock__ms_nGameClockHours` 8…17) | night, dawn, dusk |
| 4 | `refL > 0.25` (pre-lift sky luma) | night sky (~0.01), black interior sets |
| 5 | chroma = `max-min` of skyTop/skyBot, ramp `gate = (48−chroma)/24` → 1 at ≤24, **0 at ≥48** | blue weather 0 (chroma 108+) |

Notes:
* Chroma window: the report specifies "max-min < ~24". Measured chroma over the actual
  problem window is 21 / 4 / 14 / **32** (14:50 / 14:58 / 15:04 / 15:11), so a hard 24
  would have skipped the 15:11 frame. Full strength at ≤24 (report value), **linear fade
  to zero by 48** — covers the whole dark window, leaves 15:45 blue (108) at exactly 0,
  and removes any pop at the weather-16→0 boundary.
* The gate is reset at the top of `Weather_Update()` **before** every early return, so a
  special-colour-state / missing-timecyc / bad-weather frame can never leave a stale gate
  engaged into a night frame.
* Idempotency: the lift is always re-derived from fresh vanilla values. If a frame ever
  saw the lifted copy (chroma ≥ 95), condition 5 would switch the gate **off** rather than
  compound it.
* `altTimecycEnable=1` never reaches the vanilla branch → gate stays 0 → A1/A2/A4 all off.
* `autoExposure=0` untouched; no exposure, tonemap-op, curve, fog, bloom or GTA-data
  changes anywhere in this lane.
* A5 is **not** gated (per the report's A5 row) — see §5.

## 4. Expected receipts

| Receipt | Before | Expected after |
|---|---|---|
| `[Overcast] A1 sky lift gate=… refL=… chroma=… -> tcSkyTop=(…) tcSkyBot=(…)` | n/a (new, change-only, bucketed by 0.1 of gate) | `gate=1.00 refL=0.296 chroma=4 -> tcSkyTop=(89,130,188) tcSkyBot=(104,126,148)` at 14:58; `gate=0.00` line once when it disengages |
| `[WxHour] vanilla … tcSkyTop=(…) tcSkyBot=(…)` / `[SysDump]` in 14:50–15:11 | `(78,85,99)/(64,77,89)` → `(79,80,83)/(69,71,73)` | raised to ~`(89–90,130–135,188–204)` / ~`(104,126,148)`; **15:45 blue window unchanged `(70,107,178)/(44,105,165)`** |
| `[Overcast] A2 ambient cap k=… gate=… skyL=… ambL=… -> (…)` | n/a (new, throttled `bldsky_cap`, only while a cut applies) | `k≈0.47 gate=1.00 skyL=0.296 ambL=0.78 -> (≈0.37,…)`; final ambient **0.37–0.39** (report target 0.38–0.42) vs current 0.65–0.80 |
| `[PBR-Ambient] src … -> (…)` / `[AmbChain] … final=` | final tracks `game` (0.65–0.80) | raw `src` unchanged (game ambient still 0.729) but `final` stops tracking `game`; blue-sky 15:45 `final` **unchanged** |
| `[Overcast] A4 CF tint strength=… gate=… cutscene=…` | n/a (new, change-only) | `strength=0.150 gate=1.00 cutscene=0` on overcast day; `strength=0.350 gate=0.00` everywhere else |
| `[PostFX] ColourFilter_Modern grading: r=… tint=…` | `r=.944 g=.962 b=.906 tint=0.4` | `tint=0.2` on overcast (hue blend near neutral → grey sky stays blue-grey, not olive) |
| `[Tonemap] VAL … bl=… lift=…` | `bl=0.0200 … lift=0.035` | **`bl=0.0150`** (INI, orchestrator) **`lift=0.018`** (0.0179 exact; report's ~0.017) |
| `[PostFX] Radiosity: ff=1 vcs=0 …` + `[RadOut] path=PS` (INI) | `vcs=1 … path=VCS bf_comp=127` | `vcs=0`, `path=VCS bf_comp=127` line gone |
| `[BldDraw] pbr_cb … amb=(…)` | ≈0.65–0.80 | ≈0.37–0.39 on overcast day, unchanged on blue/night |

**Screenshot targets (ROI method of report §1):** overcast sky luma 57–69 → **≥75–85**
(projected ≈90–100: lifted tc luma ≈124 × the measured 0.72–0.82 postfx multiplier),
R−B negative (blue-grey); building mids 80–106 → **~60–90**, **bld/sky ≤ ~1.1** on this
build, converging to the **0.41–0.77** old-ref ratio once deferred A3 (§6) lands;
15:45/15:53 blue window **±5 luma, same R−B**; night batch unchanged (§5).

## 5. Night-safety / identity proof

* **A1**: conditions 1–5 all fail at night (clock outside 8–17; night sky luma ≈ 0.01 <
  0.25). Every bail-out leaves `gate = 0`, so `tc.skyTop/skyBot` are never written —
  the vanilla branch executes exactly the pre-A1 instruction sequence plus a
  `gate=0` early-out. Reset at `Weather_Update` entry (243–244) covers the early-return
  frames too. **Night / weather 0 / cutscene / `legacyFaithful` / alt-timecyc: bit-identical.**
* **A2**: first statement is `if(!(g_bldSkyGate > 0.0f)) return;` — at night the function
  returns before touching `c`, so `GetTimecycleAmbientPBR()` output is **bit-identical**
  to before. Interior is double-exempt (`AmbientIsInterior()` + interior colour sets fail
  `refL > 0.25`). Also inert on blue weather 0 (gate 0) and in `legacyFaithful`
  (`buildingPipe.cpp:549` skips `GetTimecycleAmbientPBR` entirely).
* **A4**: with `gate == 0` or a cutscene active the line never runs → `TINT_STRENGTH`
  stays the literal `0.35f` and the arithmetic after it is byte-for-byte the old path.
  `legacyFaithful` never reaches it (`postfx_lf()` early return at the top of
  `ColourFilter_Modern`). The cutscene CF-tint slew/pin block above is untouched.
* **A5 (not gated — by design, report row A5):**
  * cutscene: `if(isCutscene)` pins `gradeLift = 0.012f` **after** the assignment → intro frames bit-identical;
  * identity bypass (`colorFilterEnable=0`): `gradeLift = 0.0f` later → untouched;
  * `legacyFaithful`: `postfx_lf()` returns before this code → untouched;
  * night: `PostGrade` scales lift by `adaptive = saturate((sceneLuma-0.04)/0.26)`
    (`Tonemap.hlsli:336,341`) ≈ 0.04 at `sceneLuma≈0.05` → lf 0.00133 → 0.00068,
    Δ ≈ 0.00065 linear ≈ **0.17/255 at black — below one LSB**;
  * dusk (`sceneLuma≈0.15`, adaptive ≈ 0.42): lf 0.0147 → 0.0075, ≈ **2/255 at black
    only**, highlight/midtone terms unchanged (lift acts as `c + lf*(1−c)`);
  * still must be eyeballed in the accepted night + dusk batch (report's own caveat).
* **Never dim the sky / never reduce exposure:** A1's six deltas are strictly positive
  and clamped to 255 — sky luma can only rise. Nothing in this lane touches exposure,
  `tonemapOperator`, curves, fog, bloom, `Dir`, `Amb_Obj` or GTA data. A2 lowers **ambient
  only**, on the gated overcast-day frame, as the report's intended building-side pull.
* **Radiosity VCS-off path intact:** no radiosity file was touched; `vcsTrails=0` is an
  INI change and `[PostFX] Radiosity: … vcs=0` remains the expected receipt.

## 6. Deferred / out of scope

* **A3 — `shaders/vs/buildingPBRVS.hlsl:116` overcast live-sun attenuation: NOT TOUCHED
  (owned by a running lane).** Deferred follow-up. Until it lands, weather-16's
  `Dir=(255,255,255)` still adds up to +1.0 direct on sun-facing facades on top of the
  now-capped ~0.37 ambient, so the building/sky ratio is expected to reach **≤ ~1.1**
  rather than the full 0.41–0.77 old-ref band; A2+A3 were always meant to be paired.
* **A6 — dead `BurleyDiffuse` (`VehiclePBR_Modern.hlsl:1164`): deliberately NOT wired**
  (report: it would *brighten* buildings — the opposite of the need).
* A7/A8, and all INI keys, untouched.

## 7. Validation (run this session; no build/deploy)

```
$ cmd //c bldsky_check.bat      # cl /Zs, VS2022 x86 (vcvars32), Release|Win32
                                # include set + defines copied from build\skygfx.vcxproj
=== cl /Zs (VS2022 x86, Release-Win32 include set from build\skygfx.vcxproj) ===
weather.cpp
..\src\skygfx.h(2): warning C4005: '_CRT_SECURE_NO_WARNINGS': macro redefinition
pipeline_ambient.cpp
..\src\skygfx.h(2): warning C4005: '_CRT_SECURE_NO_WARNINGS': macro redefinition
postfx_colourfilter_modern.cpp
..\src\skygfx.h(2): warning C4005: '_CRT_SECURE_NO_WARNINGS': macro redefinition
CL_EXIT=0

$ python tools/fast_build.py --check-shaders
  Validating 113 shader entry points with 16 workers...
  113 passed, 0 failed    (2.76s)   → All shaders valid
```

* `cl /Zs`: **0 errors, CL_EXIT=0** on all three edited TUs. The only warnings are the
  pre-existing `C4005` redefinition (`skygfx.h:2` also defines
  `_CRT_SECURE_NO_WARNINGS`, which the project already passes on the command line) —
  present before this change, unrelated to it. `/Zs` writes no `.obj`.
* Shader validation: **113 passed / 0 failed** — expected (this lane touches no HLSL).
* Skipped by instruction: `tools/fast_build.py` build/deploy, `taskkill`, any
  `E:\games` write (game running, pid 15304). Runtime receipts in §4 therefore need the
  next build + the report §5d capture route (14:50–15:11, 15:45–15:53, accepted night).

Fix type: code fix (A1/A2/A4/A5, analysis-plan implementation) | Duration: ~1 code lane session | Files: src/core/weather.cpp, src/render/pipeline_ambient.cpp, src/render/postfx_colourfilter_modern.cpp, docs/reports/building-sky-code-fix.md
