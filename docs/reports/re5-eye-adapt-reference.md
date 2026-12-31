# Resident Evil 5 eye adaptation — reference analysis and mapping to our remaining eye-adaptation fixes

**Lane:** read-only research (web + local code). **No source, shader, INI, or E:\games writes.** Only this report was created.
**Date:** 2026-12-27.
**User directive (verbatim):** "resdident evil 5 did mast4rfuly in eye adpataioon and mixing goign from datk do brihgty avaulate how they did it and mathc htat aprpach for anyting els ehtat stil neds fixing, tha thsoudl be al lthepieces lefrt to fill out to ac ,moilsh our task"

**Bottom line**

RE5's good feel does **not** come from an exotic eye-adaptation curve. It comes from four simpler choices that work together:

1. **Relative-luminance tonemapping in an LDR buffer**: RE5's console path (MT Framework 1.4) deliberately renders into an RGB888 LDR target, measures the **average luminance of previous displayed frames**, and dynamically normalises/tone-maps HDR lighting into LDR. High-luminance pixels are identified *relative to that average* (article example: above ~240/255) for bloom. This is the Half-Life 2 family of pseudo-HDR, not FP16 HDR. [S1][S2][S4]
2. **Deliberate delayed adaptation, asymmetric in feel**: RE5's producer describes walking from bright sun into a dark hut and being unable to see for **"a few seconds"** until the eyes adapt; the press preview describes stepping from dark interior into sun as tough to see for **"a few moments"** and "never too overwhelming". Dark adaptation is the longer, gameplay-relevant half. [S5][S6][S7]
3. **Authored, spatially blended lighting instead of binary zone switches**: RE5 uses designer-placed environment-light probes (9-coefficient SH, 3rd order) with influence ranges, interpolates SH coefficients between adjacent probes when an object is between them, and has an outdoor global cubemap (sky above, ground bounce below). Per-location bloom/shadow/lightmap tuning is done by designers ("designer-correct lighting", not physically-correct lighting). [S3]
4. **Authored presentation of cuts and transitions**: all RE5 cinematics are real-time and Capcom explicitly turns effects on/off/tweaks them per director; the game is a 30 fps target with door/loading transitions that hide some area changes. [S3][S8][S15]

Our code already contains the **right raw material** — a CE-style 8x8 log-luminance measure, 1x1 ping-pong adapted luminance, dt-normalised exponential adaptation, a sticky cutscene pin, and recent zone/overcast easings — but:

- **live gameplay is `tonemapAutoExposure=0`**, so frame-luminance adaptation is completely off; the only live "eye adaptation" is a **symmetric 3.0/s (tau 0.33 s), 150 ms-dwell** zone ease on interior/shelter exposure and the 0.65 garage dampen;
- the dormant `auto=1` path has a **direction/source bug**: its "dark adaptation half-rate" is keyed on the CPU exposure product, which (a) in auto mode excludes the timecycle scene exposure, and (b) decreases when the scene gets brighter — so it actually slows **light adaptation / image dimming**, the reverse of RE5, and does not track measured luminance;
- RE5's **relative threshold / bloom coupling** and **interior dark-adaptation** are missing; our live path only clamps interior exposure down (`min(ext, 1.0)`), never adapts up toward a measured dark-scene target.

The ranked fix path is in **Part C**: fix the direction/source and split dark/light rates first (R1), then A/B measured auto exposure INI-only (R2), then make zone-edge adaptation asymmetric/slower on entering dark (R3), then address interior adaptation (R4), bloom coupling (R5), and cutscene/teleport history re-seeding (R6). Cutscene pins and `legacyFaithful` remain untouched by every recommendation.

---

## PART A — RE5 research: what Capcom actually did

### A1. Engine / pipeline facts

- RE5 uses **MT Framework 1.4**; Xbox 360 runs 720p/30 fps with variable AA (4x → 2x → off), PS3 uses variable frame rate/triple buffer and variable MSAA. [S8][S3]
- RE5's console HDR is **pseudo-HDR on an RGB888 LDR buffer**, chosen to match PS3 even though Xbox 360 could use 7e3 FP10. It is explicitly called a **relative luminance range method** (相対輝度レンジ手法) in Capcom's technical interview: previous displayed frames' average luminance is used to dynamically tone-map HDR information while rendering to LDR. Example given: if the system holds average luminance 100.0 and the shader produces 100.0, output 1/100 = 1.0; after landing in LDR 0–255, values above a threshold (example "240 or above") are treated as highlights for bloom/glare. [S1]
- The same Game Watch technical series says **Lost Planet 2 uses basically the same relative-luminance method as RE5** (PS3 RGB888; 360 RGB10), and describes it as the technique Half-Life 2 popularised in 2004. [S2]
- The earlier **Lost Planet** PC options article gives the MT Framework HDR ladder concretely: **HIGH = FP16-64bit buffer (real HDR), MEDIUM = RGB10A2 integer, LOW = RGBA8888 ordinary LDR buffer with pseudo-HDR** — `0–127` normal range and `128–255` treated as high luminance, giving roughly 2x dynamic range at half resolution (mach bands are the tradeoff). This is LP1, not RE5, but it documents the MT Framework relative-LDR idea and why LOW/console-RE5 deliberately chose LDR. [S4]
- **PC RE5** has a hidden `[GRAPHICS] HDR=LOW/HIGH` config key. Default is LOW; Capcom's config documentation says default LOW and does not recommend changing it, with HIGH causing some visual detail errors. Community reports say HIGH improves post-processing/lighting visibly at roughly a **30% frame-rate cost**, and can produce black outlines with AA. The public record does **not** document the exact internals of RE5 PC `HDR=HIGH` (whether it is FP16 or a heavier LDR path), so I do not claim it is FP16; the canonical published RE5 reference is the console/LOW relative-LDR path. [S9][S10][S11][S12]

**Consequence for us:** our pipeline is also LDR between passes (`pRasterFrontBuffer` A8R8G8B8; highlights already clipped before the tonemap — see `docs/reports/cryengine-postfx.md:51-55` and `docs/reports/ce386-tonemap-backport.md:51-55`). That is **not** a blocker to the RE5-style approach: RE5's console path is an LDR relative-luminance design. We should not chase CE EV100/FP16 HDR or PC `HDR=HIGH` equivalents as the eye-adaptation fix.

### A2. Measurement, curve, speeds, clamps — what is public vs inferred

| Question | Public RE5 evidence | Status / note |
|---|---|---|
| What is measured? | "Average luminance information of displayed frames so far" (それまでの表示フレームの平均輝度情報) used to dynamically tone-map into LDR. [S1][S2] | **Verified at the concept level.** Public coverage does **not** say arithmetic mean vs log mean vs histogram. |
| Histogram or downsample? | No RE5-specific public source found. HL2 (the explicitly named lineage) used an incremental histogram + occlusion query and time-averaging; simpler implementations downsample to 1x1. [S13][S14] | **Unverified for RE5.** Do not claim RE5 uses a histogram. For our LDR path, the existing 8x8 log-mean is at least as robust as a mean and needs no compute. |
| Curve | No public Capcom formula. The article describes dynamic tonemapping with delay; RE5 is a 30 fps console game. | **Unverified.** The family (Source/HL2, CE, our CE backport) uses a temporal exponential/EMA toward the measured/target value; first-order exponential is the defensible reference pattern. |
| Dark→bright speed | Dark interior → sun: "tough to see for a few moments until your 'eyes' adjust, yet it never seemed too overwhelming". [S6] | **Qualitative:** short recovery ("few moments"). |
| Bright→dark speed | Bright sun → dark hut: "it will take a few seconds to adjust to the dark before you can see what's actually inside"; "those few seconds where you can't see ... really fans the fires of panic". [S5] (also quoted in [S7]) | **Qualitative:** longer, intentional blindness; the gameplay-relevant half. |
| Review/player timing | PC review: "taking a couple seconds to get used to it, and vice versa." [S7] | Community perception; consistent with "few seconds/few moments" at 30 fps. |
| Exact rates / time constants | Not publicly disclosed. | **Unknown.** Reasonable mapping from "few seconds" vs "few moments" is tau ~1.5–2.0 s dark, ~0.5–1.0 s light (see Part C tuning table). |
| Clamp / exposure range | No public RE5 constants. Relative luminance normalisation itself is the range control; PC `HDR=LOW/HIGH` is the option ladder. [S1][S9] | **Unknown**; our `[minE..maxE]` clamp is an implementation choice, not a RE5 constant. |
| Bloom threshold | Article example: values above ~240/255 after relative normalisation are treated as high luminance for bloom/glare. [S1] | **Illustrative example**, not confirmed as exact RE5 constant. The principle — threshold relative to the adapted luminance — is the verified part. |
| Flashing / pumping avoidance | Deliberate delayed adaptation + authored lighting volumes + authored cutscenes + 30 fps + door/loading transitions. [S1][S3][S5][S8][S15] | No public evidence of a special histogram/deadband "anti-flash" algorithm beyond authored content and slow adaptation. Our dwell/hysteresis is an additional stabiliser, not a copy of RE5. |

### A3. Zone / interior-exterior mixing in RE5

RE5 does not expose a single global "interior/exterior" boolean as its main lighting solution. The Game Watch technical interview (後編) describes:

- **Designer-placed environment light (ambient) probes**: cubemaps precomputed with dynamic/static light (including bounce), stored at runtime as **9 SH coefficients (3rd order)** and evaluated directly in the pixel shader (Ramamoorthi irradiance method; ~10 instructions). [S3]
- **Influence ranges / volumes** around each probe; objects inside get that probe's ambient. Areas without a local probe use a **global outdoor cubemap** (sky light from above, ground bounce from below). [S3]
- **Adjacent-probe blending**: when a 3D object sits between two adjacent environment cubemaps, the runtime interpolates the two probes' **SH coefficients** and evaluates the interpolated SH. This is spatial continuous mixing, not a hard switch. [S3]
- **Per-location authored tuning**: designers place static lights, set ambient ranges, and tune things like **"how bloom comes out when looking out from a hut"**. The team explicitly preferred "lighting that looks right from a designer's viewpoint" over physically-correct lighting; lightmap brightness was tuned in Maya; shadow areas are lit by ambient rather than pure black (separate shadow masks for opaque/translucent). [S3]
- **Overcast / weather and time**: RE5's lighting is authored per area and time; there is no public claim of a global auto-exposure zone system. The relative-luminance adaptation handles the frame brightness; designers handle the scene's intended look.

This is the most important structural lesson for our **zone-mixing** fixes: RE5's transitions are smooth because light is **spatially blended** (SH probes, influence volumes) and **authored per place**, not because a single exposure flag snaps. Our `A1/A2/A4/A5` overcast gates and the recent `zone-eye-adapt-garage` / `interior_shadows` / `pipeline_ambient` / `vehicle_specular` easings are the same *principle* (authored state + ramped blend), but they are state-machine flags/blends, not spatial SH probes.

### A4. Cutscenes and transitions

- Digital Foundry: every cinematic except the intro movie is real-time in-engine; Capcom "has full control of the camera" and effects are "manually turned on and off and tweaked according to the director's taste". [S8]
- The 2016 remaster changes lighting/gamma and dials back bloom/light intensity in a few scenes — again authored per scene, not a global auto-exposure re-tune. [S16]
- RE5 is a 30 fps console game with frequent door/loading transitions; community discussion notes these help hide area changes. This is a caveat when comparing our seamless SA streaming tunnels/garages to RE5's authored transitions. [S15]

**Cutscene implication:** our sticky cutscene pin (`exposure = baseExposure`, grade constants pinned, tint slew, auto disabled) is philosophically **aligned with RE5**: cutscenes are director/authored, not adaptive. Do not weaken it to make auto exposure run in cutscenes.

### A5. What "the RE5 approach" means as a concrete reference pattern

| Component | RE5 reference pattern | Our implementation analogue |
|---|---|---|
| Measurement | Previous displayed frames' average luminance; LDR relative normalisation | 8x8 log-geometric mean + 1x1 ping-pong EMA (`LuminanceReduce.hlsl`, `LuminanceAdapt.hlsl`) |
| Target | Relative tone-map normalised by adapted average; highlights identified relative to it | `autoExp = clamp(key/adaptedLum, minE, maxE)`; Hable/operator; timecycle colour retained |
| Dark adaptation | Slow ("few seconds" blind); gameplay-relevant | Needs slower rate on **measured lum decreasing** (currently wrong/absent) |
| Light adaptation | Faster ("few moments", not overwhelming) | Needs faster rate on **measured lum increasing** (currently wrong/absent) |
| Clamp | Relative range; authored; no public constants | `tonemapMinExposure` .15 floor active; `[minE..maxE]` auto window dormant with auto=0 |
| Zone mixing | SH ambient probes + influence volumes + coefficient interpolation; authored per-area bloom/shadows; outdoor global cubemap | Discrete interior/shelter + eased targets; A1/A2/A4/A5 weather gates; ambient/sun easings |
| Cutscenes | Authored, effects manually controlled | Sticky cutscene pin (750 ms hold), auto off, grade/tint pins |
| Flash avoidance | Delayed adaptation + authored spatial lighting + authored cuts | Dwell/hysteresis + exponential ramps + steady-state 0/1 snap + sticky cutscene gate |
| HDR container | Console: LDR RGB888 pseudo-HDR relative range (PC hidden HIGH is heavier, not the reference) | LDR A8R8G8B8 carrier; CE EV100/FP16 path explicitly optional/off |

---

## PART B — Our current implementation (file:line)

All line numbers are this tree, 2026-12-27. The main entry is `CPostEffects::ColourFilter_Modern` in `src/render/postfx_colourfilter_modern.cpp`; `postfx_lf()` early-returns `legacyFaithful` at line 117, so every path below is modern-only.

### B1. Live gameplay path: `tonemapAutoExposure=0`

**Live INI (from audits and latest reports):** `tonemapAutoExposure=0`, `tonemapAdaptSpeed=0.12`, `tonemapKeyStrength=1.0`, `tonemapMinExposure=0.15`, `tonemapMaxExposure=1.0` (auto/key/max are inert while `auto=0`; min exposure is the active floor). Earlier audit `docs/reports/tonemap-config-ref-match.md:224-235`; live `auto=0`/`.12` and `.15` disk floor confirmed in `docs/reports/tonemap-flash-code-audit.md:144-150`; `tonemapBlackLift` moved to `0.015` and `vcsTrails=0` in `docs/reports/building-sky-code-fix.md:6-9`; latest live run used Hable operator 0 (`docs/reports/building-sky-consistency.md:104-106`).

**1) Zone eye adaptation (the only live temporal easing in exposure):**

- State structs + constants: `CfZoneEaseState`, `s_zoneIntEase`, `s_zoneShlEase`, `kCfZoneDwellMs=150`, **`kCfZoneEaseRate=3.0f`** (tau ~0.33 s) at `postfx_colourfilter_modern.cpp:63-72`.
- `cfZoneEase()`: `postfx_colourfilter_modern.cpp:74-106`:
  - a raw flag must differ continuously for `kCfZoneDwellMs` (150 ms, wall clock `GetTickCount`) before `st.state` flips (`:84-93`);
  - dt-normalised exponential: `k = 1 - exp(-3.0 * dtSec); blend += (target - blend) * k` (`:95-97`);
  - if `dtSec <= 0` (paused/bad timer) it snaps discrete (`:98-100`);
  - snaps to exact `0.0`/`1.0` within `0.0005`/`0.9995` (`:101-104`) — steady-state ends are bit-identical to the old discrete behaviour.
- Raw predicates and blends:
  - `isInterior = (*CGame__currArea != 0)` at `:355`;
  - `isSheltered = CCullZones__PlayerNoRain() && !isInterior` at `:422-423` (tunnels, garages, awnings);
  - `interiorBlend = cfZoneEase(s_zoneIntEase, isInterior, now, dt)` and `shelterBlend = cfZoneEase(s_zoneShlEase, isSheltered, now, dt)` at `:424-427`;
  - `garageDampen = 1.0 + (0.65 - 1.0) * shelterBlend` at `:428` (35% darker in shelter, eased).
- Exposure targets (`:460-467`):
  - `sceneExpMin = 0.50f` at `:436`;
  - `sceneExposureExt = clamp(1 / (0.50 + sceneLuma * 2.5), 0.50, 1.50)` at `:464-465`;
  - `sceneExposureInt = min(sceneExposureExt, 1.0f)` at `:466` — **one-sided**: it only clamps an over-bright timecycle reciprocal down; it never lifts a dark interior;
  - `sceneExposure = ext + (intClamp - ext) * interiorBlend` at `:467`;
  - interior clamp receipt `[Tonemap] interior exposure clamp` at `:468-471`.
- Final exposure (`:486-492`):
  - cutscene: `exposure = baseExposure` (`:486-487`);
  - gameplay: `exposure = baseExposure * carcolsAdapt * sunDampen * garageDampen` (`:489`), then `if(!autoExposureOn) exposure *= sceneExposure` (`:490-491`);
  - `baseExposure = max(0.3, CMenuManager__m_PrefsBrightness / 256)` (`:347-349`);
  - `carcolsAdapt = 0.95 + envMult * 0.05` (`:474`);
  - `sunDampen = 1 - clamp(sunBright * 0.05, 0, 0.08)` (`:476`).
- Floor: `minExpFloor = clamp(config->tonemapMinExposure, 0.15, 1.0); exposure = max(exposure, minExpFloor)` (`:504-506`); live `.15` is therefore the active floor.
- Night floor (`:691-762`): `nightFactor = 1 - saturate((sceneLuma-0.04)/0.26)` (`:716`); cutscene zeroes it (`:720-721`); `allowNightFloor = sceneLuma > 0.001 && !isInterior && !isCutscene` (`:745-746`); for `auto=0` target is `1/sceneExpMin = 2.0` (`:747-748`); lifts by `nightFactor` (`:753`). This is why live night is not simply the reciprocal clamp.
- `[EyeAdapt]` receipt (`:508-533`, change-only, 250 ms wall gate): `mode`, `intBlend`, `shlBlend`, `sceneExp`, `ext`, `intClamp`, `garage`, `exp`, `settled`. It proves the ramp, not frame luminance.

**2) Live "brightness adaptation" is therefore:**
- `sceneExposure` comes from **timecycle ambient/dir luma**, not the rendered frame; at 30 fps the 3.0/s zone blend settles in ~0.77 s to 90%, far faster than RE5's "few seconds" dark adaptation, and it is symmetric entering/leaving dark.
- In interior, `sceneExposureInt` clamps down to 1.0; there is no measured-luminance lift for a dark interior.

### B2. Dormant measured-luminance path: `tonemapAutoExposure=1`

**Gate:** `autoExposureOn = !s_tonemapIdentityGrade && config->tonemapAutoExposure && luminanceReducePS && luminanceAdaptPS` (`postfx_colourfilter_modern.cpp:316-317`); `adaptSpeed = config->tonemapAdaptSpeed` default `.12` (`:318`); `if(isCutscene) autoExposureOn=false` (`:359-363`). Live `auto=0` means this entire path does not run.

**Measurement chain:**
- `EnsureLuminanceTargets()` allocates an **8x8 FP16 measure** target cleared black and two **1x1 FP16 adapt** targets cleared to `0.18` (`postfx_luminance.cpp:213-238`); targets are released and direction state cleared in `ReleaseLuminanceTargets()` (`:700-714`).
- `RunFrameExposure()` (`postfx_luminance.cpp:541-698`) runs:
  1. `RenderLumaPass` into the 8x8 target with `LuminanceReduce` (`:606-613`); source is the camera raster when screen-sized, otherwise the front-buffer sub-rect (`:572-584`).
  2. `RenderLumaPass` into the 1x1 target with `LuminanceAdapt`, binding the previous 1x1 as `prev` and measured 8x8 as source (`:615-656`); ping-pong flips only on a confirmed draw (`:666-669`).
- `LuminanceReduce.hlsl:30-59`: 8x8, 16 taps per tile, `accLog += log(max(l, 0) + 1e-6)`, output log-avg luminance (CE geometric-mean style, not arithmetic).
- `LuminanceAdapt.hlsl:34-99`: averages the 8x8 log values with a 4x4 tap grid, `exp()` to linear, finite/positive guards, then `adaptedLum = max(0, prevLum + (measuredLum - prevLum) * eyeS)` and `adaptedRange = max(0, prevRange + (measuredRange - prevRange) * rangeS)` (`:83-91`). **One symmetric `eyeS` for both directions**; range channel mirrors luminance (no g-buffer illuminance in RW/D3D9).

**Exposure from measured luminance:**
- `Tonemap_UnifiedExposure` (`shaders/include/Tonemap.hlsli:109-186`): when `c5.w >= 0.5`, samples the 1x1 adapted luminance (`:120`), validates `(1e-3, 1e6)` (`:128`), computes CE legacy mode-2 Krawczyk key: `key = 1.03 - 2/(2 + log2(lum+1))`; `autoExp = clamp(key/lum, minE, maxE)` (`:156-161`), then `exposure *= lerp(1, autoExp, keyStrength)` (`:162`); `sceneLuma = saturate(lum * 2)` (`:164`). `minE/maxE` are floored at `0.15` (`:130-136`); exposure guard `[0.15, 64]` (`:183-184`). `TonemapPass.hlsl:77-87` applies `c *= exposure`; `c5.w` is the auto flag.
- CPU clamp window before upload (`postfx_colourfilter_modern.cpp:665-689`): `minExpCfg = minExpFloor`, `maxExpCfg = max(config->tonemapMaxExposure, minExpCfg)`, and when auto is on it widens to include `1.0`: `lo=min(minE,1)`, `hi=max(maxE,1)` (`:679-689`). It uploads `c7 = {blackLift, auto?minE:0, auto?maxE:0, auto?key:0}` (`:870-875`). With auto=0, c7 is zeroed for the window/key.
- `sceneLuma` returned from measured luminance drives shader-side PostGrade adaptive weight, but CPU-side toe/contrast/curve (`postfx_colourfilter_modern.cpp:591-640`) were already computed from timecycle `sceneLuma` — so `auto=1` is a **hybrid**: exposure + PostGrade adaptive weight are measured; toe/curve stay timecycle-authored. Worth knowing before A/B.

**Adaptation speed code (the bug):**
- `AdaptDirection(float exposureEstimate)` (`postfx_luminance.cpp:408-430`): 2% relative deadband vs `s_adaptRef`; `rel > +0.02` → `dir=+1` ("brightening"); `rel < -0.02` → `dir=-1` ("darkening"); otherwise keep previous direction.
- `HystereticAdaptSpeed()` (`:433-439`): `if(dir < 0) speed *= 0.5`.
- `kAdaptDarkScale = 0.5f` (`:473`); `ComputeCEAdaptSpeeds()` (`:510-536`): `eyeRate = max(0.01, adaptSpeed) * (1/0.12)` (so `.12` → 1.0/s), `rangeRate = eyeRate * 4.0`; `if(dir < 0) eyeRate *= 0.5`; `eye = 1 - exp(-eyeRate*dt)`, `range = 1 - exp(-rangeRate*dt)` (`:515-527`). No dt fallback uses `HystereticAdaptSpeed` (`:528-533`).
- Caller: `ComputeCEAdaptSpeeds(adaptSpeed, exposure, dtSec, &eyeFrame, &rangeFrame)` at `postfx_colourfilter_modern.cpp:565-574`, then `RunFrameExposure(eyeFrame, rangeFrame)` at `:574-587`. **`exposure` here is the mood product** computed at `:486-492`, not the measured luminance. In auto mode `sceneExposure` is omitted (`:490-491`), so `exposure` is essentially `baseExposure * carcolsAdapt * sunDampen * garageDampen` and barely changes with scene brightness. Direction is therefore mostly driven by sun/garage/carcols changes, not by the luminance measurement.
- Even if `sceneExposure` were passed, the sign would still be inverted relative to RE5: `sceneExposure` rises when the scene gets **darker** (reciprocal); `dir=+1` (rise) gets **full** speed, i.e. dark-scene brightening is fast. `sceneExposure` falls when the scene gets **brighter**; `dir=-1` (fall) gets **half** speed, i.e. bright-scene dimming is slow. That is the opposite of RE5's "few seconds into dark, few moments into light". Also `rangeRate` is never halved (only `eyeRate`).
- `[Tonemap] dt-adapt CE` receipt (`:525-527`) logs `dt`, `cfg`, `eyeRate`, `rangeRate`, `eye`, `range`, `dir`; `[LumAudit]` (`postfx_luminance.cpp:676-696`) logs `src`, `dt`, `eye`, `range`, `meas` stats, `prev/cur`, `key`, `autoRatio`, `iniMin/iniMax/floor`.

### B3. Cutscene pin behavior

- Sticky cutscene gate: `PostFxCutsceneActive()` holds for **750 ms wall clock** after raw `CCutsceneMgr__ms_running` goes false (`postfx_state.cpp:106-126`), spanning the measured ~0.39 s subscene gap (`docs/reports/intro-flash-exec-postfx.md:34-43`).
- In `ColourFilter_Modern`: `isCutscene = PostFxCutsceneActive()` (`postfx_colourfilter_modern.cpp:359`); `autoExposureOn = false` (`:362-363`); `sceneExposure` stays 1.0 (`:460-463` skips the timecycle reciprocal); `exposure = baseExposure` (brightness slider only, `:486-487`); carcols/sun/garage dampeners are dropped for cutscene; night floor is zeroed (`:720-721`).
- Grade pins (`:642-658`): `toe=0.28, contrast=1.15, brightness=0.070, lift=0.012, curve=0.20`; CF tint rgb slew ≤0.02/frame while cutscene (`:184-218`); receipt `[Tonemap] cutscene exposure pinned` (`:539-553`).
- `legacyFaithful`: `postfx_lf()` early return at `:117`; all modern/cutscene/auto/zone code is unreachable.

This is the right RE5-like policy: cutscenes are authored/pinned, not frame-adaptive.

### B4. Existing fixes that already overlap RE5 patterns

| Existing fix | Where | RE5 overlap | Difference |
|---|---|---|---|
| Zone eye adaptation + garage sun (2026-12-26) | `docs/reports/zone-eye-adapt-garage-fix.md`; `postfx_colourfilter_modern.cpp:47-106, 422-428, 460-467`; `interior_shadows.cpp:181-253`; `pipeline_ambient.cpp:410, 776-798`; `vehicle_specular.cpp:345, 416` | Smooth authored state blends instead of hard pops; dwell prevents one-frame flicker; matches RE5's "no snapping" feel | One order faster (3.0–4.0/s, tau 0.25–0.33 s) than RE5's few-second dark adaptation; symmetric; no measured luminance; binary flags, not SH volumes |
| Overcast building-sky A1/A2/A4/A5 (2026-12-27) | `docs/reports/building-sky-code-fix.md`; `src/core/weather.cpp`; `pipeline_ambient.cpp`; `postfx_colourfilter_modern.cpp:224-243, 637` | Authored weather/lighting state with a ramped gate (A1 sky lift gate, A2 ambient cap scaled by gate, A4 neutral tint ramp); prevents a lighting-state mismatch from reading as an eye-adaptation failure; echoes RE5's per-location authored lighting/bloom tuning | Static/weather-condition driven, not temporal adaptation; A5 lift halving is not gated (cutscene pin handles it); no exposure change |
| Cutscene sticky latch + pinned exposure/grade/tint (intro-flash) | `postfx_state.cpp:106-126`; `postfx_colourfilter_modern.cpp:184-218, 359-363, 486-487, 539-553, 642-658`; `docs/reports/intro-flash-exec-postfx.md` | Matches RE5's director-controlled real-time cutscenes; stable, deterministic | None for cutscene policy — keep |
| CE 3.8.6 tonemap backport (log-luma, geometric mean, dt exp, eye/range speeds, EV100 optional) | `docs/reports/ce386-tonemap-backport.md`; `LuminanceReduce.hlsl`; `LuminanceAdapt.hlsl`; `postfx_luminance.cpp:504-536`; `Tonemap.hlsli:105-186` | Provides the measurement/temporal-filter foundation the RE5 approach needs; log mean is robust against sun/specular outliers; dt normalisation keeps timing frame-rate independent | Live `auto=0` disables it; direction bug; range/EV100 not applied in LDR; no histogram |

---

## PART C — Gap analysis and ranked recommendations

### C1. RE5 vs ours

| Aspect | RE5 reference | Ours live (`auto=0`) | Ours dormant (`auto=1`) | Gap |
|---|---|---|---|---|
| Frame-luminance measurement | Average luminance of previous displayed frames, relative LDR tonemap [S1][S2] | **Not used for exposure**; timecycle `sceneLuma` drives reciprocal exposure | 8x8 log-geometric mean + 1x1 EMA (CE) | Live off; measurement quality already sufficient; don't add histogram |
| Dark adaptation | Slow, "few seconds" blind [S5] | Zone ease 3.0/s symmetric (90% ~0.77 s); no measured dark adaptation | Symmetric `eyeS`; direction bug makes dark brightening **full speed** | **Main gap:** dark adaptation is too fast and live measured adaptation absent |
| Light adaptation | Faster, "few moments", not overwhelming [S6] | Same 3.0/s symmetric; entering exterior faster only because garage dampen releases | Half-rate applied to **exposure decrease / image dimming** (bright scene) = slow light adaptation | **Bug:** reversed asymmetry |
| Interior dark lift | Relative exposure adapts to measured average; authored interior lighting | `sceneExposureInt = min(ext, 1.0)` — only clamps down; dark interior never lifts | Measured auto could lift, but auto off | One-sided; needs either auto or measured interior target |
| Zone mixing | SH ambient probes + influence volumes + coefficient interpolation; designer per-location bloom/shadow [S3] | Discrete interior/shelter flags + eased exposure/ambient/sun; weather A1/A2/A4 gates | Same | Principle overlaps; no spatial probe blending; zone rates too fast/symmetric |
| Bloom threshold | Relative to normalised average (article example >240/255) [S1] | Pre-tonemap fixed `bloomThreshold` (1.25 live), `bloomIntensity .42`; not coupled to exposure/adaptation | Auto exposure not visible to Bloom (Bloom runs before CF Modern) | Missing relative-threshold coupling |
| Cutscenes | Authored; effects manually toggled per director [S8] | Sticky pin: auto off, base exposure only, grade/tint pinned | auto forced off | **Aligned — keep** |
| Container | Console LDR RGB888 pseudo-HDR; PC HIGH heavier, not the reference | LDR A8R8G8B8 | LDR path; CE EV100 compiled off | **Aligned — don't chase FP16/EV100** |
| Flashing avoidance | Delayed adaptation + authored lighting/cuts | Dwell 150 ms + 3/s ease + steady 0/1 snap + sticky cutscene gate | Ping-pong validity + relevel guards | Good; add asymmetry/slower dark, keep dwell |

### C2. Ranked concrete changes (INI-first where possible)

Effort/risk tags: **S/M/L**; **risk** explicitly covers night baseline, cutscene pin, and `legacyFaithful`.

#### R1 — P0 code: fix adaptation direction/source and split light vs dark rates
**Why first:** every other measured-adaptation experiment is poisoned by the reversed asymmetry and meaningless direction source. This is a correctness fix, not a new feature.

**Anchors:**
- `shaders/ps/LuminanceAdapt.hlsl:83-91` (single symmetric `eyeS`/`rangeS`; `prevLum`/`measuredLum` already in hand)
- `src/render/postfx_luminance.cpp:408-439` (`AdaptDirection`, `HystereticAdaptSpeed`), `:473` (`kAdaptDarkScale`), `:504-536` (`ComputeCEAdaptSpeeds`)
- `src/render/postfx_colourfilter_modern.cpp:565-587` (caller passes `exposure`, not measured lum), `:486-492` (exposure product)
- `src/render/postfx_internal.h:160-166` (seams), `:173` (`RunFrameExposure` 2-arg)
- config: `src/core/main_config.cpp:1710-1716`, `:385-398`; `src/skygfx.h:787-799`

**Change (concrete):**
1. In `LuminanceAdapt.hlsl`, select the adaptation coefficient from the **measured direction**, not the CPU exposure product:
   - `measuredLum < prevLum` → scene is getting darker → **dark adaptation** → use **slower** speed;
   - `measuredLum > prevLum` → scene is getting brighter → **light adaptation** → use **faster** speed.
   Pass four coefficients in existing `c0` (no new constant/sampler): `c0 = {lightEyeS, darkEyeS, lightRangeS, darkRangeS}` (or `{eyeLightS, eyeDarkS, rangeS, 0}` with range following eye). CPU computes both from `1 - exp(-rate*dt)`; shader branches/selects. If a direction state is needed for the 2% deadband, store it in the unused `.g` channel of the 1x1 adapt target (current output is `float4(adaptedLum, adaptedLum, adaptedLum, adaptedRange)`; `.g` is free) instead of reading CPU `exposure`.
2. Keep CE mapping: `tonemapAdaptSpeed=0.12` → **light eyeRate = 1.0/s**; dark eyeRate = `1.0 * kAdaptDarkScale` (default 0.5 → **0.5/s**); `rangeRate = 4 × eyeRate` (or fixed 4.0/s, but keep symmetry with CE). Add optional `tonemapAdaptDarkScale` INI key (`[0.2..1.0]`, default `0.5`) if tuning without changing the light side is wanted; if no new key, keep `kAdaptDarkScale=0.5f`.
3. Remove/repurpose `AdaptDirection`'s use of the `exposure` argument; keep the receipt fields. Fix the comment at `postfx_luminance.cpp:402-404` that currently claims dark adaptation is half-rate while the code halves the exposure-decrease branch.
4. Reset direction/history on cutscene release or teleport (see R6) so a stale deadband reference cannot latch the wrong direction.

**Expected RE5-like timing at `.12`:** light tau = 1.0 s (90% ~2.3 s), dark tau = 2.0 s (90% ~4.6 s), 63% at 1.0 s / 2.0 s. "Few moments" vs "a few seconds" matches the public RE5 descriptions. If stronger dazzle is desired, `tonemapAdaptSpeed=0.18` (light 1.5/s, tau 0.67 s) with dark scale 0.35–0.45; do not exceed loader clamp 1.0.

**Risk:** affects **only `auto=1`**. Live `auto=0` (`RunFrameExposure` not called) is bit-identical; cutscene forces `auto=false`; `legacyFaithful` early-returns at `postfx_colourfilter_modern.cpp:117`. Night baseline with `auto=0` unchanged. With `auto=1`, night is exposed to the corrected rates but the existing `[0.15..1.0]` window and night floor remain; A/B required before shipping auto.

**Verification receipts:** with `auto=0`: no `[LumAudit]`/`dt-adapt` lines, `[Tonemap-L1] auto=0`, `[EyeAdapt]` unchanged. With `auto=1`: `[LumAudit] src=... meas ... adapt prev/cur ... key/autoRatio`, `[Tonemap] dt-adapt CE dt=... eyeRate=... rangeRate=...` (add light/dark rates to receipt), direction switches when walking dark↔bright; `[Tonemap] VAL` reads stable after settling; `[Tonemap] cutscene exposure pinned` and no auto lines during cutscene.

---

#### R2 — P1 INI-first A/B (after R1): measure whether RE5-style auto exposure is acceptable on our content
**Why:** RE5's core difference is that frame brightness, not timecycle, drives exposure. We cannot know whether that improves our night/night-interior look without a bounded A/B. Do **not** flip the live default as part of this lane.

**INI keys (existing; no code needed after R1):**
```ini
[SkyGfx]
tonemapAutoExposure=1
tonemapAdaptSpeed=0.12      ; light 1.0/s, dark 0.5/s after R1
tonemapKeyStrength=1.0      ; 1.0 = full measured autoExp; 0.5-0.7 = partial (less deviation)
tonemapMinExposure=0.15     ; active floor + auto clamp low
tonemapMaxExposure=1.0      ; auto clamp high (must include 1.0)
```
Test matrix: (a) live baseline auto=0; (b) auto=1, key 1.0; (c) auto=1, key 0.5–0.7. Keep `tonemapOperator=0`, `tonemapBlackLift=0.015`, `vcsTrails=0`, `colorFilterEnable=1`. Do not change `tonemapMinExposure` below 0.15 (runtime floor clamps to 0.15 anyway) or `tonemapMaxExposure` above 1.0 (loader clamps to [-0.5..1.0]).

**Also fix fresh-INI drift (small code):** `main_config.cpp:1710` defaults `tonemapAutoExposure` to `legacyIni ? 0 : 1` while live INI is `0`; a fresh/missing-key INI will silently enable the unvalidated path. Change the fresh-boot default to `0` (or persist explicit `0` in generated INI) so fresh installs match the deterministic baseline. This is a low-risk one-line default change that does not touch existing explicit INI values.

**Risk:** **High for night baseline / old-reference look** if auto=1 becomes default: auto mode multiplies the base mood exposure by `autoExp = clamp(key/lum, .15, 1.0)` instead of the timecycle reciprocal `sceneExposure` (which is dropped at `postfx_colourfilter_modern.cpp:490-491`), and `sceneLuma` in shader PostGrade becomes measured `lum*2` while CPU toe/curve stay timecycle-driven. It can change day contrast and night crush/flatten. Cutscene pin stays safe (`auto=false`, pinned constants). `legacyFaithful` untouched. Gate any default change behind accepted screenshots/receipts.

**Verification receipts:** `[Tonemap-L1] auto=1 minE=0.150 maxE=1.000 key=...`, `[LumAudit] targets ready ...`, `[LumAudit] src=cam ... dt=... eye=... range=... meas n=64 ... mean=... adapt prev/cur ... key=... autoRatio=...`; `[WhiteFrame]` no new white events; night/dusk/day screenshots vs auto=0 baseline; cutscene `[Tonemap] cutscene exposure pinned` and absence of `[LumAudit]` during cutscene.

---

#### R3 — P1 code + INI keys: make zone-edge adaptation asymmetric and slower entering dark
**Why:** RE5's dark transition is deliberately slower ("few seconds") than light recovery ("few moments"); our live zone ease is 3.0/s symmetric and settles in under a second. This is the most visible RE5-style change that works even with `auto=0` (no measured luminance needed), because the zone target is already authored.

**Anchors:**
- `postfx_colourfilter_modern.cpp:47-106` (`CfZoneEaseState`, `cfZoneEase`), `:69-72` (constants `150`, `3.0`), `:422-428` (blends, `garageDampen`), `:460-467` (`sceneExposure` blend)
- Related already-running easings: `src/render/interior_shadows.cpp:181-253` (`kSunDwellMs=150`, `kSunEaseRate=4.0`), `src/render/pipeline_ambient.cpp:410, 776-798` (`kAmbZoneEaseRate=4.0`), `src/render/vehicle_specular.cpp:345, 416` (`kGarageSunEaseRate=4.0`; the 120 ms dwell is documented in `zone-eye-adapt-garage-fix.md:55`)

**Change (default-preserving; INI opt-in):**
1. Extend `CfZoneEaseState`/`cfZoneEase` with per-direction rates: entering `1` (interior/shelter, scene gets darker) uses `zoneRateDark`; leaving `1→0` (scene gets brighter) uses `zoneRateLight`. Add `tonemapZoneEaseDark` (proposed RE5-mode value **1.0–1.5/s**, tau 0.67–1.0 s), `tonemapZoneEaseLight` (keep **3.0/s**), `tonemapZoneDwellMs` (default **150**; RE5-mode **250–300 ms**). Defaults identical to today (`3.0/3.0/150`) so existing behaviour is bit-identical until the INI opts in. Clamp rates to e.g. `[0.1..10.0]` and dwell `[0..1000]`.
2. Use the dark rate when `target > blend` (settling toward 1 = entering a dark zone/garage) and the light rate when `target < blend` (leaving toward 0). Keep the 150–300 ms dwell and the `±0.0005` steady-state snap so settled ends remain exact 0/1.
3. Optionally apply the same dark/light split to `garageDampen` (already driven by `shelterBlend`) and document that `interior_shadows`/`pipeline_ambient`/`vehicle_specular` remain at 4.0/s; don't widen this lane to rewrite them unless receipts show a mismatch.
4. Keep the `[EyeAdapt]` receipt; add `rate`/`dwell` fields if cheap, or rely on `intBlend/shlBlend` ramp timing. Bounded/change-only stays.

**Risk:** **Low–Medium.** Steady-state `0/1` snaps make night/day settled frames bit-identical; only the edge ramp changes. Entering a dark interior will stay brighter longer (over-brightness for ~1–2 s), which is exactly the RE5 "few seconds blind" effect but could look wrong if a specific interior was tuned assuming fast clamp; A/B tunnels/garages/interiors. Cutscene suppresses `[EyeAdapt]` and keeps the pinned path (`:359-363`, `:460-463`, `:512` guard). `legacyFaithful` early-returns. `garageDampen` 0.65 itself is unchanged; only time to reach it.

**Verification receipts:** `[EyeAdapt] mode=... intBlend=... shlBlend=... exp=... settled=0/1` shows a slower ramp entering interior/shelter and faster leaving; `settled=1` at rest; steady-state `[Tonemap] VAL exp` matches pre-change for the same location/hour; no `[EyeAdapt]` lines in cutscene; `[AmbEase]`/`[InteriorSun] ease`/`[GarageSun]` unchanged (or documented 4.0/s).

---

#### R4 — P2 code: interior dark-adaptation gap (one-sided clamp)
**Why:** RE5's relative-luminance path would let a dark interior/hut adapt toward a usable average over a few seconds. Our live path only prevents interior over-brightening (`sceneExposureInt = min(ext, 1.0)`, `postfx_colourfilter_modern.cpp:466`); a dark interior stays at 1.0 or below. In practice SA interiors are pre-lit, so this may be acceptable — do not fix it with a blind constant lift.

**Anchors:** `postfx_colourfilter_modern.cpp:460-467`, `:468-471` receipt, `:504-506` floor, `:691-762` night floor (`allowNightFloor` excludes interior at `:746`); `Tonemap.hlsli:109-186`.

**Change (only if screenshots/receipts show crushed dark interiors after R2/R3):**
- Preferred RE5-way: let the **measured-luminance path** run for interiors (either R2 auto=1, or a narrow interior-only measured sub-path reusing `RunFrameExposure`/`LuminanceAdapt`) with a bounded target window (e.g. `sceneExposureInt` target `clamp(key/adaptedLum, 0.85, 1.25)`), dark-adapting over R1's slower rate, then blend with `interiorBlend`.
- Do **not** simply raise the global `tonemapMinExposure` or night floor for interiors; `allowNightFloor` explicitly excludes `isInterior` (`:746`) to avoid washing interiors (`:736-745`).
- If no measured path is enabled, leave the clamp as-is and document that RE5-style interior dark adaptation is deferred to R2.

**Risk:** **High** to interior/night look and to the current interior clamp contract; needs A/B in dark interiors/caves and cutscene (cutscene unaffected). `legacyFaithful` unaffected. This is deliberately ranked below R1–R3 because it is the least evidenced for our content.

**Verification receipts:** `[Tonemap] interior exposure clamp` transitions; `[Tonemap] VAL exp/sceneLuma` in interior before/after; `[LumAudit]` if measured path used (`meas/adapt` stable, no `bad`/`ok=0`); night exterior unchanged; cutscene pinned.

---

#### R5 — P2 code: couple bloom threshold/intensity to adapted luminance (RE5 relative-highlight rule)
**Why:** RE5's relative-luminance method identifies highlights **relative to the scene average** (article example >240/255) so bloom tracks the adapted image. Our Bloom runs before ColorFilter_Modern (`postfx_colourfilter_switch.cpp:345-351`) with fixed config threshold (`postfx_fx_post.cpp:96-97`: `threshold = bloomThreshold`), while the adapted 1x1 texture is only bound at the tonemap (`postfx_colourfilter_modern.cpp:893-916`). With auto=0, bloom is completely disconnected from scene brightness/adaptation.

**Change (after R1/R2, gated):**
- Option A (smaller): scale the bloom threshold by the current mood/auto exposure factor (e.g. `effectiveThreshold = bloomThreshold * exposure` or an INI-gated multiplier), so a dark-adapted/high-exposure frame raises the absolute pre-tonemap threshold — approximating relative normalisation.
- Option B (closer to RE5): move the bloom high-pass to the normalised/tonemapped domain or expose the adapted luminance to Bloom; larger architectural change, not recommended in this lane.
- INI-only interim: tune existing `bloomThreshold`, `bloomIntensity`, `ivBloomIntensity` for the chosen auto mode; this cannot make bloom adaptive.

**Risk:** **High visual** (sky/sun/taillight bloom and white-frame probes); do not mix with R1/R2 A/B. Cutscene pin unchanged (bloom already skipped/gated in cutscenes per intro-flash); `legacyFaithful` untouched.

**Verification receipts:** `[FX] Bloom enable ... threshold=... intensity=...`, `[BloomInfo]` and `[WhiteFrame]` no new white events; day/night/dusk screenshots; compare sky/highlight clipping.

---

#### R6 — P2/P3 code: re-seed adaptation history on cutscene exit / teleport / zone jump
**Why:** with `auto=1`, `RunFrameExposure` is not called while cutscene (auto forced false), so the 1x1 history freezes at the pre-cutscene value. On `[CutsceneGate] release`, adaptation resumes from stale history and takes seconds to re-adapt to a possibly different shot/position; RE5 hides such changes with authored cuts/door loads. Also a teleport/area jump can start a long wrong-direction ramp.

**Anchors:** `postfx_luminance.cpp:700-714` (`ReleaseLuminanceTargets` clears `s_adaptRef/s_adaptDir`, flips), `:541-698` (`RunFrameExposure`); `postfx_state.cpp:106-126` (750 ms gate); `postfx_colourfilter_modern.cpp:359-363` (cutscene auto off), `:539-553` (cutscene receipt), `:512-533` (eye receipt).

**Change:** add a small `ResetAdaptationHistory()` (or a `Reseed` flag) called on the `[CutsceneGate] release` edge and on detected camera/teleport discontinuity (if available); either snap the 1x1 targets to the current measurement/0.18 seed or reset `s_adaptRef/s_adaptDir` so the first post-cutscene frame starts deterministic. Only compiles into the active path when `auto=1`; auto=0 unaffected. Do not change the cutscene pin itself.

**Risk:** **Low–Medium**, auto=1 only; changes post-cutscene blend from "slow stale resume" to "snap/re-seed", which could be a visible pop if the cutscene ended on a different brightness — A/B intro/outro. Cutscene frames themselves remain pinned; `legacyFaithful` unaffected.

**Verification receipts:** `[CutsceneGate] engage/hold/release`; `[LumAudit]` `prev/cur` after release shows seeded value and no stale extreme; `[Tonemap] cutscene exposure pinned` during cutscene; `[EyeAdapt]` unaffected.

---

#### R7 — P3 documentation/consistency (no behaviour change required)
- Record the zone ease constants in one place: `postfx_colourfilter_modern.cpp:71-72` (3.0/s, 150 ms), `interior_shadows.cpp:189-190` (150 ms, 4.0/s), `pipeline_ambient.cpp:410` (4.0/s), `vehicle_specular.cpp:345` (4.0/s, 120 ms documented). If R3 lands, note that exposure zone blend is intentionally slower than the light/ambient/shadow blends because it represents the eye, not the light.
- Note `carcolsAdapt` (`±5%`, `:474`) and `sunDampen` (`≤8%`, `:476`) are still per-frame multipliers (not eased); cutscene pins them off (`:486-487`). If boundary pops remain after R1–R3, consider folding them into the same eased exposure target; low expected magnitude, not a priority.

### C3. What not to do

- **Do not flip `tonemapAutoExposure=1` as the live default** until R1 (direction/source) lands and R2 A/B is accepted. Live `auto=0` is the deterministic reference; fresh-INI default drift (`main_config.cpp:1710` = 1 for non-legacy) should be fixed to 0.
- **Do not touch the cutscene pin** (`:359-363`, `:486-487`, `:642-658`, `:184-218`, `postfx_state.cpp:106-126`) or run measured adaptation inside cutscenes. RE5 cutscenes are director-authored; our pin matches that.
- **Do not add FP16 HDR/EV100/range-adaptation as an eye-adaptation prerequisite.** RE5's console reference is LDR relative-luminance; our LDR carrier is compatible. `CE_EV100_EXPOSURE` stays off (`Tonemap.hlsli:105-107`).
- **Do not add a histogram/compute pass in SM3.0** without evidence; the existing 8x8 log-geometric mean is CE-grade, robust to highlights, and already bounded. RE5's public record does not prove histogram use.
- **Do not tune `tonemapAdaptSpeed`, `tonemapKeyStrength`, `tonemapMaxExposure` while `auto=0`** — they are inert (c7 window/key zeroed at `:870-875`; `[Tonemap-L1]` logs `auto=0`). Only `tonemapMinExposure` is active as floor.
- **Do not change `Tonemap.hlsli` clamps or `tonemapMinExposure` below 0.15** for this work; CPU/shader floor consistency is deliberate (`:504-506`, `Tonemap.hlsli:168-184`).
- **Do not weaken `legacyFaithful` early return** (`postfx_colourfilter_modern.cpp:117`); every new path stays inside the modern function body.

### C4. Suggested tuning table (RE5 reference vs current)

| Parameter | Current live | Proposed RE5-mode (opt-in) | Rationale |
|---|---:|---:|---|
| `tonemapAutoExposure` | 0 | 1 (A/B only) | RE5 core: measured frame brightness |
| `tonemapAdaptSpeed` | 0.12 (inert) | 0.12 → light 1.0/s, dark 0.5/s (after R1) | "few moments" light, "few seconds" dark; tau 1 s / 2 s, 90% ~2.3 s / 4.6 s |
| dark scale | 0.5 (but misapplied) | 0.5 (applied to measured-lum decrease) | RE5 intentional dark blindness |
| `tonemapKeyStrength` | 1.0 (inert) | 1.0 test; 0.5–0.7 if auto too aggressive | Existing partial-auto lever; shrinks deviation from 1.0 |
| `tonemapMinExposure` | 0.15 | 0.15 | Active floor; keep |
| `tonemapMaxExposure` | 1.0 | 1.0 | Auto clamp high; neutral-inclusive window |
| zone dwell | 150 ms | 150 ms default; 250–300 ms RE5-mode | Prevent boundary flicker (RE5 hides transitions with doors) |
| zone ease dark (entering interior/shelter) | 3.0/s | 1.0–1.5/s (tau 0.67–1.0 s; 90% 1.5–2.3 s) | RE5 dark adaptation slower than current 0.77 s |
| zone ease light (exiting) | 3.0/s | 3.0/s (tau 0.33 s) | Keep quick recovery |
| `garageDampen` target | 0.65 | 0.65 (unchanged) | Authored shelter darkening; only edge timing changes |
| bloom threshold | 1.25 (fixed) | Relative/coupled (R5, later) | RE5 highlights relative to average |
| cutscene auto | off (pinned) | off (pinned) | Matches RE5 authored cutscenes |

### C5. Residuals / verification plan

- **No build/deploy/game launch in this lane.** All line anchors are read-only current-tree; receipts are proposed acceptance checks for the next build/run.
- **First run after R1 (auto=1 A/B):** check `[LumAudit]` `meas` not zero/NaN, `adapt prev/cur` converges, `key/autoRatio` within clamp, `[Tonemap] dt-adapt CE` shows light/dark rates, `[WhiteFrame]` no new events; verify `auto=0` run remains bit-identical (`[Tonemap-L1] auto=0`, no `[LumAudit]`).
- **R3:** verify `[EyeAdapt]` ramps with `intBlend/shlBlend` and `settled` flips only after ramp; steady-state day/night screenshots unchanged; check tunnels/garage doors for over-bright interior hold.
- **Cutscene/legacy:** `[CutsceneGate] engage/hold/release`, `[Tonemap] cutscene exposure pinned`, `[EyeAdapt]` suppressed; `legacyFaithful=1` run must show unchanged vanilla path.
- **Known data limits:** RE5 numeric eye-adaptation constants, measurement kernel (histogram vs downsample), and PC `HDR=HIGH` internals are not publicly documented; everything numeric in this report is either an RE5 qualitative constraint ("few seconds/few moments"), a Capcom LP-family mechanism (LDR relative-luminance / SH probes), or our proposed tuning grounded in the existing CE `.12 -> 1.0/s` mapping.

---

## Sources (web)

- [S1] 西川善司の3Dゲームファンのための「バイオハザード5」グラフィックス講座（前編）, GAME Watch, 2009-05-29 — https://game.watch.impress.co.jp/docs/series/3dcg/170470.html (RE5 HDR is pseudo-HDR relative luminance range on RGB888 LDR; previous displayed-frame average luminance drives dynamic tonemap; example average 100→1/100; threshold ~240 for bloom; HL2 lineage; PS3-matched)
- [S2] 西川善司の3Dゲームファンのための「ロスト プラネット 2」グラフィックス講座(前編), GAME Watch, 2010-09-10 — https://game.watch.impress.co.jp/docs/series/3dcg/392952.html (LP2 basically same relative-luminance method as RE5; PS3 RGB888 / 360 RGB10; current-frame average luminance; >240 example; HL2 lineage)
- [S3] 西川善司の3Dゲームファンのための「バイオハザード5」グラフィックス講座（後編）, GAME Watch, 2009-06-01 — https://game.watch.impress.co.jp/docs/series/3dcg/170531.html (SH ambient cubemap probes, 9 coefficients/Ramamoorthi, influence ranges, adjacent SH coefficient interpolation, outdoor global cubemap, per-location bloom/lighting tuning, shadow ambient, unified color-correction filter, 30 fps/PS3 differences)
- [S4] 西川善司の3Dゲームファンのための「ロスト プラネット」グラフィックスオプション（前編）, 4Gamer, 2007-08-31 — https://www.4gamer.net/specials/3de/lost_planet/lost_planet_01.shtml (MT Framework HDR ladder: HIGH FP16, MEDIUM RGB10, LOW RGBA8888 pseudo-HDR 0–127 normal / 128–255 highlights)
- [S5] Capcom producer talks Resident Evil 5, GameSpot, 2008-04-11 — http://www.gamespot.com/articles/capcom-producer-talks-resident-evil-5/1100-6189123 (Takeuchi: bright→dark hut "will take a few seconds to adjust to the dark"; "those few seconds ... panic")
- [S6] GameSpy: Resident Evil 5 — Page 3 — http://xbox360.gamespy.com/xbox-360/resident-evil-5/878648p3.html (dark indoor → sun "tough to see for a few moments until your 'eyes' adjust, yet it never seemed too overwhelming")
- [S7] Resident Evil 5 beta — survival horror tome (quotes Capcom Production Room / Prima guide) — https://www.crimson-head.com/articles/residentevil5-beta ; GameFAQs PC review — https://gamefaqs.gamespot.com/pc/958470-resident-evil-5/reviews/132879 ("taking a couple seconds to get used to it, and vice versa")
- [S8] Face-Off: Resident Evil 5, Digital Foundry, 2009-03-10 — https://www.digitalfoundry.net/articles/face-off-resident-evil-5-article (MT Framework, 720p/30 fps, variable AA; cutscenes real-time, effects manually turned on/off/tweaked per director)
- [S9] Steam Community guide: Tweaks, enhancements, and fixes (RE5) — https://steamcommunity.com/sharedfiles/filedetails?id=588916102 (config `HDR=LOW` → `HIGH`, motion blur; HDR outline caveat)
- [S10] 生化危机5黄金版 画质提高及开启红外线方法, GamerSky, 2015-04-12 — https://www.gamersky.com/handbook/201504/561516.shtml (HDR=HIGH ~30% frame cost, lighting/effects upgrade)
- [S11] 《惡靈古堡5》關於多核處理器提高幀數的設置（攻略）, playgame.wiki — https://playgame.wiki/residentevil5/gonglue/f187bf1b42 (quotes Capcom config docs: HDR default LOW, official not recommend changing, HIGH causes visual detail errors)
- [S12] Setting HDR To High... — Resident Evil 5, GameFAQs — https://gamefaqs.gamespot.com/boards/958470-resident-evil-5/51370978 (community report of weird effect with HDR=HIGH)
- [S13] Shading in Valve's Source Engine, Jason Mitchell, SIGGRAPH 2006 — https://cdn.cloudflare.steamstatic.com/apps/valve/2006/SIGGRAPH06_Course_ShadingInValvesSourceEngine.pdf (HL2/Source incremental histogram, occlusion query, time averaging, authored auto-exposure/bloom parameters)
- [S14] Advanced HDR, Valve Developer Community — https://developer.valvesoftware.com/wiki/Advanced_HDR (env_tonemap_controller, authored exposure transitions; HDR eye adaptation)
- [S15] The Artificial Lighting/Color Correction — Resident Evil 2, GameFAQs — https://gamefaqs.gamespot.com/boards/179835-resident-evil-2/77212084 (community recollection that RE5 excelled at eye adjustment and used door transitions/loading)
- [S16] Face-Off: Resident Evil 5 Remastered, Digital Foundry — https://www.digitalfoundry.net/articles/digitalfoundry-2016-resident-evil-5-remastered (remaster lighting/gamma tweaks, reduced bloom/light intensity in scenes)
- [S17] (supporting) 3Dグラフィックス・マニアックス(51) HDRレンダリング(11)～トーンマッピング, Mynavi, 2009-02-20 — https://news.mynavi.jp/article/graphics-51 (general downsample-to-1x1 average luminance and delayed tonemapping; not RE5-specific)

**Official vs community distinction:** [S1][S2][S3][S4] are journalist technical interviews with Capcom engineers/designers (Ishida, Ueda, Hirabayashi, Takeuchi) — the closest public technical record. [S5][S6][S7][S15][S16] are producer/press/review/community observations of feel. [S9]–[S12] are config/community reports for PC `HDR=LOW/HIGH`. No public Capcom GDC/CEDEC slide deck with RE5 eye-adaptation constants or shader source was found; numeric constants in Part C are proposed mappings, not claimed Capcom values.

---

Fix type: analysis (RE5 eye-adapt reference) | Duration: 2026-12-26T23:55Z-2026-12-27T00:50Z (~55m) | Files: docs/reports/re5-eye-adapt-reference.md
