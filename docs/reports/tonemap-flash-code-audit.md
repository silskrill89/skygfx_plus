# Tonemap / picture flash code + log audit

**Lane:** read-only code + log audit. No source, shader, INI, build or game-dir writes. Only this report was written.  
**Log snapshot:** `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` copied to `%TEMP%\skygfx_dbg_snapshot.log` at 21:13:52 UTC (10,746 lines, 21:08:50.489–21:13:52.116), pid 18576, build `d0886dd+1`, `skygfx.asi` 2,779,136 B mtime 21:07:37 UTC. Gameplay window audited: 21:10:37.097–21:12:30; startup/cutscene (21:09:26–32) and tail (to 21:13:52) used for context.  
**Config inputs:** live `E:\games\gtasa_skygfx_plus\skygfx.ini` (mtime 21:12:00, 8,152 B), `configs\LA 1992.ini` (byte-identical to live), `skygfx.ini.bak_tonemap2_20261226` (21:07), `docs/reports/brightness-balance-final.md`, `docs/reports/intro-flash-exec-postfx.md`, `docs/reports/intro-flash-exec-ambient.md`.

## 0. Result in one screen

1. **Direct tonemap-parameter frame-to-frame flash: NOT present in this run.** Auto-exposure is off (`tonemapAutoExposure=0`; no `[LumAudit]`, no `[Tonemap] dt-adapt`), cutscene exposure/tint pins are inactive in gameplay, and every sampled tonemap/grade/fog/bloom/radiosity value is static or slow-monotonic. No A-B-A-B pattern exists in tonemap, grade, tint, IV-grade, fog, radiosity or bloom receipts.
2. **A real whole-picture oscillator IS present, upstream of the tonemapper:** the **gameplay PBR ambient latch**. `GetTimecycleAmbientPBR()` alternates between high and low values several times per second: `[VehAmbient]` `.746 -> .355 -> .396 -> .751 -> .399` within 1.25 s at 21:10:37–38; `[PedAmbient]` windows report up to **50 output flips per 2 s**; `[PBR-Ambient]` `final/game/frozen` alternates `.767 -> .270 -> .784 -> .423` at 21:10:52–21:11:07. Buildings, vehicles and peds all consume this same helper, so the tonemapper faithfully encodes a lighting flash as a picture flash.
3. **Current-run `exp=0.500` is a static exposure-floor wash, not a flash.** The running process loaded the pre-21:12 INI (`tonemapMinExposure=0.500`); raw exposure was ≈0.392, floored to 0.500 (+27%). `skygfx.ini` was edited to `0.150` at 21:12 (diff vs 21:07 backup is only that line); it is not hot-reloaded, so next launch must show `minE=0.150` and `exp≈0.39`.
4. **No 2 s / 10 s periodic visual cause found.** The 2 s/10 s log spacings are diagnostics throttle/hash-bucket artefacts, 16-line session caps, or saturating gate thresholds, not render-side toggles. Actual capture cadence is sphere **every 2 frames** (`envmap.cpp:142`) and cube **every 120 ms** (`envmap.cpp:33`). One real residual is a throttled state repair (`[SkyRT] sphere.exit ZT dev=0` in 42/42 samples; `[CloudShield]` canonicalises `zfunc=8 zen=0`), plus fixed 30-frame RT0 readback work from `[WfStage]`/`[WhiteFrame]`; neither explains a tonemap flash.
5. **Config/reference:** active `skygfx.ini` and `configs\LA 1992.ini` match the `brightness-balance-final.md` reference and each other. Mismatches are **effective-vs-declared/inert** keys, not a value drift: `tonemapMaxExposure`, `tonemapKeyStrength`, `tonemapAdaptSpeed` are inert while `tonemapAutoExposure=0`; `ivGamma=0.84`/`ivExposure=1.0` are logged raw but gated to neutral by the single-tonemap mask (`ivGradeMask` effective `0x7A`); `motionBlurEnable=1` with strength `0.0015` never draws (sub-pixel bound).

## 1. Log analysis — A-B-A-B / frame behaviour

### 1.1 The real gameplay oscillation: PBR ambient latch (HIGH confidence)

The log gives three independent views of the same global value:

| Evidence | Snapshot lines | Observation |
|---|---|---|
| `[VehAmbient]` #26–#32 | 3734, 3848, 3852, 3859, 3865, 3871, 3922 | `0.746` (21:10:37.557) → `0.355` (.804) → `0.396` (38.053) → `0.751` (38.559) → `0.399` (38.806) → `0.360`/`0.400`; `src` switches `pAmbient` ↔ `timecyc`. High/low swings **inside 1.25 s**. |
| `[PedAmbient]` | e.g. 3715, 3890, 4089, 4464, 4519 | `out` changes from `.676` (21:10:37.556) to `.360` (39.564, `flips=50` in the preceding 2 s window), `.717` (45.573, `flips=24`), `.771` (53.594), `.294` (55.597, `flips=18`). Gameplay 21:10:37–21:12:30: 55 change receipts, **17 windows with ≥10 flips**, max **50 flips/2 s**; sampled `out` range `.152–.795`. |
| `[PedAmbientSum]` | 5252 (21:11:11.635), 8829 (21:12:42.145) | `out=[0.392..0.795] uniqOut=2 flips=2`; later `out=[0.296..0.305] uniqOut=2`. Two discrete values, not a smooth ramp. |
| `[PBR-Ambient]` | 4144, 4393, 4579, 4845, 5024 | `final/game/frozen`: `.345` (21:10:47.538) → `.767` (21:10:52.542) → `.270` (21:10:57.539) → `.784` (21:11:02.549) → `.423` (21:11:07.543). `raw` timecycle ambient is only `.020–.026`; the large values come from the game-owned `pAmbient` max, not the timecycle chain. |
| `[VehSun]` / `[PipeLights]` | e.g. 3734/3859, 3832–3874 | `pDirect` also arrives per-entity scaled (`VehSun col` live `.542/.344/.447/1.0`; `PipeLights col0` alternates `1.0/.54/.34/.20`). This is the same per-entity `SetLightColoursForPedsCarsAndObjects(fMult)` mechanism; see §2.10. |

**Why the code does this (gameplay path):**

- `pipeline_ambient.cpp:297` keeps `kGameAmbDipHoldTicks = 2` for the normal path. `pipeline_ambient.cpp:327–329` explicitly says the cutscene dwell/tick-freeze rules are inert in gameplay; `pipeline_ambient.cpp:455–498` therefore commits a lower `frozen` value after any **two** consecutive lower ticks and `GameAmbientThisFrame` (`:647–657`) repeatedly observes the game's **per-entity** `pAmbient->color`.
- The game writes the per-entity value every entity draw via `SetLightColoursForPedsCarsAndObjects(fMult)` (gta-reversed `app_light.cpp:306–323`, `Renderer.cpp:446–458`): it scales `AmbientLightColourForFrame_PedsCarsAndObjects` and `DirectionalLightColourForFrame` by `fMult` (≈0.05–1.0) and calls `RpLightSetColor(pAmbient, ...)`. `fMult` differs by entity/path, so a tick can observe only a low `fMult` (e.g. ≈0.35×) and the next tick a full one.
- `GameAmbientServe` (`pipeline_ambient.cpp:585–645`) is max-with-frozen **within** a tick, but only freezes per tick when `s_cutAmbGate` is true (`:593–596`, `:610–618`, `:636–642`). In gameplay it can rise mid-tick as later entities are observed, then drop after two low ticks. That is the `.746 ↔ .355` / `.767 ↔ .270` behaviour in the log.
- `ApplyVanillaGuard` (`pipeline_ambient.cpp:722–729`, also `:847`, `:901`) maxes the timecycle-derived ambient against `GameAmbientThisFrame()` at stages 4b and 5. `pbrAmbientFloor=0.135` cannot mask a `.27–.78` swing (it only raises values below .135). The same helper feeds:
  - buildings: `buildingPipe.cpp:574` (`buildingAmbient` → VS c4/PS c24),
  - vehicles: `vehiclePipe.cpp:1421`, `:3501`, `:4085` and `vehicle_specular.cpp:342`,
  - peds: `chars_ambient.cpp:724,746,762,777` via `GetTimecycleAmbientPBR()` / `PipelineAmbientFrozenGameAmbient()` (ped span).
- The prior cutscene fix (`intro-flash-exec-ambient.md` §1.1) explicitly left gameplay semantics unchanged; its residual list (`intro-flash-exec-postfx.md:180–181`) already names the PBR/ped game-ambient latch as the lighting-lane P0.

**Conclusion:** this is a sufficient and directly evidenced cause of the reported “flashing picture/tonemappers.” The tonemap is downstream; it does not generate or amplify the alternation (exposure is static at 0.50 in this run). Note: `[AmbFrozen]` itself hits its 32-line session cap at 21:09:32, so its absence in gameplay is **not** evidence of stability; `[PedAmbient] frozen=`, `[VehAmbient] gameFrozen=` and `[PBR-Ambient] game/frozen=` carry the same latch value and show the gameplay flips.

### 1.2 Tonemap / grade / post passes — no A-B-A-B

| Tag | Samples | Observed pattern | Verdict |
|---|---|---|---|
| `[Tonemap] VAL` | 3 gameplay/start lines: 4996 (21:11:06), 8768 (21:12:40) | `exp=0.500/0.500`, `toe=0.550/0.550`, `ct=1.10/1.11`, `br=0.000/0.000`, `lift=0.034/0.034`, `curve=0.36/0.37` | Floor-pinned static; no flash. `[Tonemap]` logs every 3600 calls (`postfx_colourfilter_modern.cpp:644`), ≈94 s here — not a frame trace. |
| `[Tonemap-L1]` | 3 (1241, 4997, 8769) | `auto=0`, `minE=0.500`, `maxE=1.000`, `key=1.00`, `baseExp=0.80`, `exp=0.50/0.80` | Matches old in-process INI, not new disk INI; see §3. |
| `[PostFX] ColourFilter_Modern grading` | 23 receipts | Smooth sunrise/weather drift, e.g. `r=1.045 . 1.039 . 1.034 . 1.040 . 1.036 . 1.040 . 1.046 . 1.044 . 1.034 . 1.038 . 1.033 . 1.025 . 1.011 . 1.007 . 1.004 . 1.002 . .999`; luma `.210→.333→.239` | Slow timecycle/tint drift; no adjacent A-B-A-B. |
| `[PostFX] DrawIVGrade` | 22 receipts | All identical: `desat=0.00 gamma=0.84 exposure=1.00 vig=(0.16,0.72,1.25) bloom=0.45` | Raw config constant; effective mask also constant (`0x7A`). |
| `[FX] Bloom enable` | 22 receipts | All identical: `mips=4 threshold=1.25 intensity=0.42` | Constant; no `[BloomInfo] input clamp` lines. |
| `[PostFX] DrawHeightFog` | 64 receipts (cap), first 0.7 s of gameplay start | `density=0.00021`, `H=125m`, `maxFog=0.15`, `fogFracFar=0.150`, `colour=config (0.78,0.76,0.70)`; only `distStart` moved 50→49 during the first receipt wave | Static wash; no A-B-A-B after cap; no gameplay toggle. |
| `[RadOut]` / `[RadAOC]` | 20 / 20 | `int=35`, `wsum=1.875`, `addMax=0.137`, `fpass=2 rpass=4 iter=4`, `c2={0.500,0.000,1.0667,1.8963}` constant; `lim` slow hump `120,119,123,127,133,144,144,116,115,116,118,119,120` | Slow timecycle/weather drift; no high-frequency oscillation; not ±1 frame. |
| `[PostFX] DrawMotionBlur` / `[MBOut]` | 21 / 22 | Strength `.0015` (or `.0002`), `boundPx=.080/.006 < .5`; **every** receipt is `drew=0 reason=subpixel_bound` or `speed_ramp_low` | Motion blur never draws this run; not a flash source. |
| `[GodRaysOut]` | 13 | 6 draws, 7 `sun offscreen(margin)` skips at irregular view-dependent times (e.g. 21:10:37.584 draw → 38.023 skip; 21:12:19.444 skip → 20.006 draw) | View-dependent pop possible at sun edge; not 2 s/10 s periodic; gain bounded (`gain=0.038`, `exp=0.0025`). |
| `[SMAAHist]` / `[SMAA]` | 20 / 51 | `vel=24FF2428`, `prevDepth=1FC9B950/1FC96AE8` (expected ping-pong), copyFrame advances every sample; Pass 3 Temporal runs; no `Pass3 skipped` after init except one `paused/menu` at 21:10:37.097 | No AA-history invalidation oscillation in gameplay. |
| `[CloudShield]` | 20 receipts | Every line identical: `captured dev zfunc=8 zen=0 -> canonical`; first at 21:09:26.420, then ~10 s apart | Repair firing; throttled log/hash bucket, not a 10 s timer; see §2.9. |
| `[SkyRT] sphere.exit` | 42/42 | Every exit has `ZT rw=1 drv=1 dev=0`; every entry (101/101) has `dev=1` | Persistent raw ZTEST leak at the probe, not alternating brightness. |
| `[CutsceneGate]` | 3 | engage 21:09:26.443, hold 31.772, release 32.540; no cutscene events afterward | Cutscene policy inactive during gameplay. |
| `[RESET]` | 14 lines | Only 21:08:59.876 and 21:09:22.167 (gen 0→1→2); no gameplay resets | No device-reset flicker. |
| `[PostFX] CF-SRC` / `[PostFX-REPORT]` | 23 / 203 | All 23 `CF-SRC` identical (`pipeline=0 bp=3 vp=10 colorFilter=8 ivGradeEnable=1`); all 203 reports identical core state (`filter=8`, same FB/cam rasters, SSAO/smaa flags) | No pipeline/filter/raster bounce. |

### 1.3 FPS / frame-delta correlation

Using `[PostFX-REPORT] frame=N` with timestamp (1 s throttle; `postfx_receipts.cpp:403–405`):

- Gameplay 21:10:37–21:12:30: 110 one-second samples, **mean 39.2 fps, median 37.7, min 17.2, max 63.4**.
- No consistent dip aligned with the 10 s diagnostic waves (`[Bloom enable]`/`[IVGrade GATE]`/`[CloudShield]`/`[RadOut]`): e.g. at 21:11:07 38.8 fps vs 39.6 previous; 21:11:17 50.3; 21:11:37 23.3; 21:11:57 29.8; 21:12:37 72.8. Drops track scene/vehicle load (21:11:27–45 and 21:13:00–17), not a timer.
- Startup/load gap 21:09:58.876→21:10:37.081 = 38.2 s (`[PostFX-REPORT] df=9`, not a gameplay hitch).
- The 1 s `[PostFX-REPORT]` cadence is too coarse to isolate per-frame spikes; no per-frame timestamp trace exists. `[WfStage]` readbacks (§2.8) are the only plausible fixed-cadence stall, not a brightness pulse.

## 2. Code findings (exact file:line)

### 2.1 `postfx_colourfilter_modern.cpp` — exposure / grade / tint / cutscene pins

- `:230–238` computes `autoExposureOn = !s_tonemapIdentityGrade && config->tonemapAutoExposure && ...`; live `tonemapAutoExposure=0` → `RunFrameExposure` (`:439–457`) is never entered and `[LumAudit]`/`dt-adapt` are absent. The prior black-frame fix is intact: `cfModernBindStage0(pRasterFrontBuffer)` is re-issued at `:451–456` after `RunFrameExposure`, and the Stage-0 doctrine helper is `:28–34`.
- Exposure path `:342–395`: `sceneExpMin=0.50`; `sceneExposure = 1/(0.5 + sceneLuma*2.5)` clamped `[0.5..1.5]`; final product `baseExposure * carcolsAdapt * sunDampen * garageDampen * sceneExposure`. At the logged values (`base=.80`, `carcols=.961`, `sunDamp=.920`, `sceneExp=.555`/`.528`) raw exposure is **≈.392**, matching why the floor shows.
- Floor `:397–409`: `minExpFloor = max(0.15, min(cfg, 1.0))`; `exposure = max(exposure, minExpFloor)`. With the old loaded `.5`, `max(.392,.5)=.5`. The **shader also floors at .15** (`shaders/include/Tonemap.hlsli:141`), so `.15` is consistent CPU↔shader. No discontinuity at clamp thresholds; `max` is continuous.
- Night floor `:578–624`: `nightFactor` fades to 0 at `sceneLuma>=.30`; `allowNightFloor = sceneLuma>0.001 && !interior && !cutscene`; `nightTarget` for `auto=0` is `1/sceneExpMin=2.0` (not 6.67). At logged daytime `sceneLuma=.521/.558`, `nightFactor=0`, `nfloor=0`; no lift oscillation. Crossing `.30` is continuous.
- Cutscene policy `:270–277`, `:343–395`, `:504–520`, `:582–583`, tint slew `:117–151`: active only under `PostFxCutsceneActive()` (`postfx_state.cpp:111–126`); gameplay is outside the latch (released 21:09:32.540), so these cannot cause gameplay flashing. The tint slew is `0.02/frame` (frame-rate dependent duration, bounded), not a gameplay path.
- Grade/tint `:285–318`, `:476–520`: `gradeContrast = 1.10 + shadowNorm*.30*fogFactor`, `gradeBrightness = (.02+street*.05)*darkShare`, `gradeLift = clouds*.02 + (1-fogFactor)*.015`, `gradeCurve=.20+sceneLuma*.30`; all continuous, no frame-state. Log values `.210–.333` luma and `1.10–1.11` contrast drift slowly.
- Final finite/positive guards `:698–700`; c5–c8 upload `:719–753`; LUT branch `:780–799`; draw/rebind `:801–833`; cleanup `:845–868`. `a1/a2` (`:112–116`) use `alpha/128` after `ColourFilter_switch` already halved alpha for PBR (`postfx_colourfilter_switch.cpp:230–233`); values are consistent with log luma `.247`.
- **No temporal/noise term** in this TU: tint depends only on `rgba1/rgba2`, grade on timecycle fields; no frame counter, random seed, or time-driven pulse.

### 2.2 Shaders — TonemapLUT / ACES2 / dither / PostGrade

- `shaders/ps/TonemapLUT.hlsl:248–283` runs exposure, SoftKnee, operator, exact sRGB, `PostGrade`, `FilmicGrading`, black lift, `PivotCurve`.
- `OpAces20` (`:103–119`) clamps `x` via ordered `max/min`, gives `f=m2*pow(x/(x+s2),g)`, `h=f*f/(f+t1)`; `ACES20_TOE_FLOOR` is **0** (`:100–102`), so the pre-existing quadratic dark-end sensitivity is not masked. At current daytime input/exposure this is not the oscillator, but if the upstream ambient latch is fixed only partially, dark scenes will visibly amplify residual darkness swings. `OpAces13`/`OpAgx`/`OpFrostbite`/`OpGt7` also have finite guards; `ApplyOperator` (`:225–242`) uses uniform `c9.x`, no per-frame state.
- Output dither (`shaders/include/Tonemap.hlsli:68–71`, `415–432`): ordered R2 function of **UV only**; no frame index, so it does **not** shimmer frame-to-frame. `SoftKnee` (`:327–338`), `PostGrade` (`:268–314`), `FilmicGrading` (`:345–373`), `PivotCurve` (`:405–432`) are deterministic static functions of pixel + constants.
- `Tonemap.hlsli:90–143`: automatic branch only when `c5.w>=0.5`; live upload sets `c5.w=0` (`postfx_colourfilter_modern.cpp:721`). `c7` upload is **zero** for min/max/key when auto is off (`:732–737`), so the log's `maxE=1.000 key=1.00` are not shader inputs; only `c5.x` (already floored CPU-side) and `c6/c8` matter. `TonemapPass.hlsl` shares the same include.
- **Determinism verdict:** no ACES2/LUT nondeterminism, no temporal dither, no exposure branch flip. The only residual sensitivity is that any upstream light oscillation passes straight through ACES2.

### 2.3 `postfx_ivgrade_draw.cpp` — raw log vs effective mask

- `:113–143` `IVGradeEffectiveMask`: with Modern tonemap active (`op=2`), `mask &= ~(IVG_EXPOSURE|IVG_GAMMA)` → effective `0x7A` (`[IVGrade] op=2 ivTone=0 mask=0x7A`, `[IVGradeMask] mask=0x7F effective=0x7A applied=1`). `:236–238` early-outs only if no live stage.
- Gate `:270–271` skips in menu/paused/cutscene; no skip toggles in gameplay. `:273–277` logs **raw** `config->ivGamma`/`ivExposure` (`.84`/`1.00`), but `:390–404` replaces them with neutral `gm=1.0`/`ex=1.0` when their bits are cleared. Actual active stages: desaturation `0.0`, vignette `(0.16, 0.72, 1.25)`, bloom `0.45` — all constant in log.
- `IVGrade` bloom is post-tonemap and FX bloom is pre-tonemap; both are static (`bloomIntensity=.42`, `ivBloom=.45`) and contribute a static double-bloom/wash, not flashing.

### 2.4 Bloom / CA / grain / DOF / FXAA

- `postfx_fx_post.cpp:71–136`: `mips = quality+2 = 4`; `threshold=1.25`, `intensity=.42`; RTs created once and cleared on create (`:117–118`); input clamp (`:132–136`) only returns early if entry sample is fully white (`p99>.98 && mean>.70`); no `[BloomInfo] input clamp` lines in log. Restore/sampler churn in `[FX] pass->RT ... sampler capture != WRAP/LINEAR (restored)` is state save/restore, not a visual toggle.
- `postfx_fx_post.cpp:217–252`: `DrawFilmGrain` increments `s_grainFrame` per frame (`:235–236`) and uploads `s_grainFrame % 1024`; **this is intentional per-frame procedural grain** (`grainIntensity=.015`, `grainEnable=1`, log `[PF] Lens group ... Grain(int=0.015)`). It is per-pixel noise, not whole-frame brightness; low-level shimmer possible, no A-B-A-B whole-frame flash.
- CA `:179–213`: `caIntensity=.02`, constant; `grain`/CA run every frame under lens group (`postfx_colourfilter_switch.cpp:487–505`), no pass gate toggles. DOF/SunShafts disabled (`dofEnable=0`, `sunShaftsEnable=0`, log `[PF] ... gates: 0/0/1`).

### 2.5 `postfx_atmos.cpp` — HeightFog / GodRays

- `DrawHeightFog`: gates `:118–141` (enable/shader/frontbuffer/menu/paused/cutscene); interior skip `:168–173`; **re-sync before fog** `:175–179`; parameters `:187–215` (`fogDensity` clamped `.0015–.004`, falloff -> H clamp `5–2000m`, `tcDensity = scale/fogStart` capped `.001`, `effectiveDensity * 0.05`, `kFogMax=.15`); range/colour `:220–256`; receipt `:263–272` change-only + `kHFogReceiptMax=64` (`:71–111`). Config colour `(.78,.76,.70)` wins (`fogFromConfig` `:233–239`), so sky/timecycle changes do not move fog colour. Actual log: constant density/color/H; no A-B-A-B. The 64-line startup wave is `distStart` moving 50→49 during the initial weather interpolation, then cap silences it.
- `DrawGodRays`: gates `:467–483`; sun-offscreen hard guard `:547–550`; `sunVis` margin `:535–542`; additive gain bound `:553–559`; log `[GodRaysOut]` draws only 6 times, skips 7 times when sun leaves margin. This can cause a view-dependent pop when the sun crosses the screen edge; no periodic timer. `c1=(0.0025,0.97,0.75,1.00)` constant.

### 2.6 `postfx_temporal.cpp` — motion blur

- `:888–919` gates: disabled/config/menu/cutscene; `:957–963` clamps config strength/radial/speed; `:974–1012` camera delta; `:1018–1038` exponential smoothing; `:1083–1122` strength deadzone and **sub-pixel bound** (`mbBoundPx < 0.5` skips before any front-buffer sync or state writes). With `motionBlurStrength=.0015`, `kMBMaxBlurPx=32`, `cfgSpeedFactor=1.902`, log computes `boundPx=.080` (cam .032 + vel .048) and every `[MBOut]` says `drew=0 reason=subpixel_bound`; two `speed_ramp_low` samples (`ramp=0`). Motion blur therefore contributes **zero** frames of output in this run. `:1145`, `:1325`, `:1386` show the correct resync/draw/resync order when it does draw.

### 2.7 Radiosity / SMAA / temporal history / front buffer

- `postfx_radiosity.cpp:107–121` cutscene defence, `:134–142` intensity/limit clamp, `:251–280` iteration weights normalized (`weightSum=1.875` for 4 passes, `addMax=intensity/255=.137`), `:299–328` AO gate requires `g_ssaoOutputFrameValid` (stale AO cannot feed), `:340–360` receipt, `:362–421` per-iteration camera swap/blur/composite, `:499–513` front-buffer resync. Log `[RadAOC]`/`[RadOut]` show constant `int=35`, weights, AO; only `lim` (timecycle `m_RadiosityIntensityLimit`) drifts slowly `120→144→115→120` over ~2.5 min. No per-frame on/off or A-B-A-B.
- `postfx_radiosity_body.cpp:49–72` cutscene skip; `:107–113` shader path; classic FF path unused (`radiosity=Shader`, `vcsTrails` effective 0 under preset 14).
- SMAA: `postfx_smaa_pass.cpp:157–166` first two frames skip; `:360–408` camera velocity; `:655–790` temporal gate/constants (`blendStrength=.4` when history valid, `1.0` first frame; `histFlags` from current/prev depth; `c3/c4` motion reprojection); `:812–892` Pass 3 and history save; history valid only on successful temporal + save (`:888`). Log `[SMAAHist]` shows valid velocity/prevDepth and advancing `copyFrame`; `[SMAA-DIAG] Pass3 Temporal` runs; only one `paused/menu` skip at 21:10:37.097. No history-invalid oscillation.
- Front buffer: `postfx_frontbuffer.cpp:103–127` window generation; `:239–256` coalesce only inside window when generation + pointers + shape sig match; `:264–279` marks synced only on copy success; all writers call `UFB_MarkCameraDirty()` (`postfx_colourfilter_modern.cpp:213,816`, `postfx_ivgrade_draw.cpp:430`, `postfx_atmos.cpp:390,764`, `postfx_temporal.cpp:1325`, `postfx_finaleffects.cpp:67`). Log coalescing lines (`coalesced`) are expected back-to-back syncs; `copy_ok` receipts show `rt0ok=1`; no stale-frame evidence.

### 2.8 Receipts / `[WfStage]` / `[WhiteFrame]`

- `postfx_receipts.cpp:471–487` `FxWhiteFrameDue`: `needReceipt = config->postfxDumpDebug`; `needClamp = config->bloomEnable && !IsGameInMenuOrPaused()`; live `bloomEnable=1`, `postfxDumpDebug=0` → due **every 30 frames gameplay** (`:486`).
- `postfx_wfreceipt.cpp:57–152` `FxPostWfSampleRT0` is a full 64×64-grid RT0 readback using a freshly created/released full-size `D3DPOOL_SYSTEMMEM` surface; `:169–174` tonemap-input sample runs on every due frame; `:212–231` stage samples run for each stage on due frame; `:269–307` exit sample runs on every due frame **before** the p99/white check. `FxPostWfStageSample` stops after `FX_PFW_WF_STAGE_MAX=16` emitted lines (`postfx_internal.h:260–261`), so the log's 16 stage lines (11 at 21:09:32.668 + 5 at 21:09:43.110) are the whole session, not a 10 s cadence. Even after the cap, `[WhiteFrame]`/`[BloomInfo]` entry, tonemap-input and exit readbacks still run 3× per 30 frames whenever bloom is on, despite `postfxDumpDebug=0`.
- Gate threshold `p99>0.98 || mean>0.25` (`postfx_wfreceipt.cpp:227–229`, `:238`) makes `[WfStageFirst] first=cf_tonemap` fire on an ordinary daytime mean `.282` (not a white frame); `[WhiteFrame]` itself is absent (`p99<=.98`), so no white-frame event. This is diagnostic noise + potential fixed-cadence stall, not a brightness flash.

### 2.9 Env/Sky captures & state leaks (`envmap.cpp`, `env_capture.cpp`, `CloudShield`)

- Sphere capture cadence is `ENVMAP_UPDATE_INTERVAL=2` **frames** (`envmap.cpp:142`; `EnvCadenceDecide` `:818–872`: force on reset/size/pipe/camera-jump>30u, frozen-world/consumer skip), not 2 s. `SkyRTProbe` is throttled 2 s (`env_probe.cpp:180,188`), so `[SkyRT] sphere.entry/exit` every ~2 s is log throttle, not capture cadence. `EnvCubeCapture` is wall-clock `g_envCubeUpdateMs=120 ms` (`envmap.cpp:33,657–661`), round-robin 1 of 6 faces/window (`:664–667`), log throttled 2 s (`:802–805`); `[EnvCube] capture ... faces=1/6 pending=N` is a throttled snapshot, not a 2 s single-face cadence.
- `SkyDrawStateSave` (`env_capture.cpp:153–181`, struct `env_shared.h:70–91`) saves `ZWRITE/FOG/src/dst/cull` per layer plus `ztest/vtxAlpha` rw only; it does **not** save raw `D3DRS_ZENABLE` or any `D3DRS_ZFUNC`. `SkyDrawStateRestore` (`:184–212`) re-sets rw `ZTEST` (`:192`) and raw writes ZWRITE/FOG/src/dst/cull (`:205–211`), relying on `RwRenderStateSet` to propagate ZTEST; it never raw-writes ZENABLE and has no ZFUNC restore. Log proves the raw device remains off: every `[SkyRT] sphere.exit` (42/42) reports `ZT rw=1 drv=1 dev=0`; `CloudShield` then sees `dev zfunc=8 zen=0` and canonicalizes (`main_scene.cpp:1432–1459`, log lines e.g. 1079, 3785, 4213). `SphereReflectionGuard` restores camera raster/RT0/DS/VP (`envmap.cpp:1295–1323`) and `[EnvSwap] LEAK` is absent; the only leak here is the raw ZT/ZFUNC block. **Impact:** state hygiene/possible raw-draw depth artifacts, **not** a tonemap brightness pulse; `cloudZFix=1` repairs it before clouds.
- `EnvMap` `RenderSphereReflections done` log is `envLogCount % 300` (`envmap.cpp:1500–1506`), irregular; not periodic. `EnvMap` envFB/reflectionTex pointers constant across run (all 19 `RenderSphereReflections done` samples `1DD0E908/0518B2B0`); no capture raster swap leak (`CamSwap` log at `pipeline_transform.cpp:493–601` is logging-gated 5 s, and `sphere.exit` has `camRas` restored).
- `CoronaShield`/`FlushShieldReapply`/`SfFlushAddSum`: guards fire (`forced`, `fail=0`), `[CoronaDepthExit]` all `OK`; additive state is enforced per draw. These are state churn/repairs, not frame-wide tone oscillation.

### 2.10 Weather / timecycle / upstream lighting (`weather*.cpp`, `pipeline_ambient.cpp`, pDirect/pAmbient consumers)

- `weather.cpp:183–200`: live `altTimecycEnable=0` path restores only the `Dir` column from `data/timecyc.dat` via `Weather_ApplyDirColumn`; ambient/sky remain the game's. `[WxHour]` shows smooth transitions: `w=14/14@0.97` → `14/2@0.02..0.99` (21:10:40–21:11:38) → `2/13@0.02..0.99` (21:11:40–21:12:38) → `13/13@0.02..0.86`; `Weather__Dir` logged `(1,1,1)` in `[wx_dir]` and `[Tonemap-L1]`. No old/new A-B-A-B; the 38–60 s weather blend is slow.
- `weather_sun.cpp:77–90`: sun core/corona/sprite scaling is idempotent via base cache; no paused compounding. `Weather_SyncDirectionalLight` (`weather_dir.cpp:28–63`) sets `DirectionalLightColourForFrame` and pDirect when gameplay gate is closed; `data/timecyc.dat` Dir is 1.0.
- **Upstream per-entity light mechanism**: `main_lights.cpp:455–466` documents `SetLightColoursForPedsCarsAndObjects(fMult)` scaling pDirect/pAmbient per entity and the cutscene canonical light fix; `:633–655` `CutsceneLight_GateActive()` returns true only in cutscene/sticky hold (and false under `legacyFaithful`), so gameplay leaves per-entity scaling live. `[VehSun]`/`[PipeLights]` show `pDirect` uploaded to shaders alternating `.542/.344/.164/1.000` (e.g. 21:10:43–50) and `PipeLights col0` jumping `1.0/.542/.196/1.0` even in steady gameplay (21:11:13–36). PBR callbacks force-upload live `pDirect` (`buildingPipe.cpp:1931–1932`, `:2409–2410`, `:3806–3807`, `:3832–3833`; `vehiclePipe.cpp:2820–2823`, `:4125–4128`, `:4803–4806`), and caches include color/direction (`vehicle_state.cpp:866–910`, `buildingPipe.cpp:3028–3070`), so this is real per-entity/sun variation. It may add a directional-light component to the flash, but the **global** ambient latch (§1.1) is the proven whole-frame oscillator. Treat pDirect canonicalisation as secondary/diagnostic, not the first fix.
- `pipeline_transform.cpp:620–634` `pipeSyncDriverProjection` keeps the wider driver projection when desynced (`[WVP] driver projection desync (driver wider - kept)` 18 transitions, camera far=60 vs driver far 1.2–3.7 km); this is projection/far-plane handling, not brightness. `CamSwap` at `pipeline_transform.cpp:550–601` is a logging-only gate; `SphereReflectionGuard` restores Scene.camera/raster.

## 3. Config vs references (live INI)

Live `skygfx.ini` and `configs\LA 1992.ini` are byte-identical (`diff` empty). `skygfx.ini` mtime 21:12:00; process loaded at 21:09:07.781 (`[Preset] applied` after `InitialiseGame`), so **runtime .500 is stale-in-process**, not an INI mismatch.

| Key (INI line) | Live INI | Log / effective | Reference | Finding |
|---|---|---|---|---|
| `tonemapAutoExposure` (:297) | 0 | `auto=0` all `[Tonemap-L1]`; no `LumAudit`/`dt-adapt` | off (intro/brightness refs) | match; max/key/adapt inert |
| `tonemapOperator` (:305) | 2 | `[FX] TonemapLUT enable: operator=2` once; `op=2` in `[IVGrade]` | ACES 2.0 reference | match |
| `tonemapMinExposure` (:304) | **0.150000** (after 21:12 edit) | runtime `minE=0.500`, `exp=0.500` floor | `.15` (`intro-flash-shader-pixel-plan.md:429`; shader floor `Tonemap.hlsli:141`) | **process holds old .500**; next launch must verify `.150`; `.5` is static wash, not flash. `main_config.cpp:1692` default is still `.5` (fresh/missing-key drift) |
| `tonemapMaxExposure` (:303) | 1.0 | log `maxE=1.000`, but c7 upload sets `maxE=0` when auto=0 (`postfx_colourfilter_modern.cpp:732–737`) | 1.0 | inert in current mode; no flash |
| `tonemapKeyStrength` (:302) / `tonemapAdaptSpeed` (:296) | 1.0 / 0.12 | inert; c7 key=0 when auto=0; no adapt pass | 1.0 / .12 | inert; don't tune for flash |
| `tonemapBlackLift` / `CurveHighs/Lows/Mid` (:298–301) | 0 / `-0.220/-0.010/0.180` | `[Tonemap] VAL bl=0.0000 … curve=0.36/0.37`; `PivotCurve`/`PostGrade` static | brightness-balance-final: 0 / -.220/-.010/.180 | match; slow scene-dependent variation only |
| `colorFilter` / `Enable` (:103–104) | Modern / 1 | `filter=8`, `cfEnable=1` all 23 `CF-SRC` | Modern PBR | match |
| `ivGradeEnable` / `ivGradeMask` (:184–185) | 1 / 127 | `RUN`; effective `0x7A` | single-tonemap precedence | match; see IV keys |
| `ivGamma` / `ivExposure` (:183,:182) | 0.84 / 1.00 | DrawIVGrade log prints `.84/1.00`, but `0x7A` clears tone bits → uploaded `gm=1.0`, `ex=1.0` (`postfx_ivgrade_draw.cpp:390–404`) | brightness-balance-final .84/1.00 | **logged raw, effectively neutral**; not a tuning target while operator=2 |
| `ivBloomIntensity` / vignette / desat (:179–190) | .45 / (.16,.72,1.25) / 0 | active, constant | brightness-balance-final match | match; static double-bloom wash with FX bloom .42 |
| `ivSaturation` / `ivCurves` (:187,:180) | .02 / 1.58 | `[IVDeadKey]` at startup | dead keys | no effect |
| `bloom*` (:79–82) | Enable 1, .42, threshold 1.25, q2 | constant `mips=4 threshold=1.25 intensity=.42` | brightness-balance-final .42 | match; no clamp skips |
| `heightFog*` (:169–176) | Enable 1, density .0032, colour .78/.76/.70, falloff .8, tcScale 1 | effective density `.00021`, H=125m, maxFog .15, config colour | heightfog-mosaic-calibration | match; static wash |
| `godRays*` (:150–155) | Enable 1, exp .0025, decay .97, density .75, samples 20 | draw/skip by sun screen; constant params | — | view-dependent pop only |
| `motionBlur*` (:201–205) | Enable 1, strength .0015, speed 1.902, radial .965, camAware 1 | `boundPx=.080 < .5`; every `[MBOut] drew=0` | brightness ref did not touch | **effectively off** despite enable=1 |
| `radiosity*` (:237–243) | Shader, enable 1, AO 1, filter 2, render 4, int 35, AOstr .5 | `[RadOut] int=35 lim=120…144…116 fpass=2 rpass=4 iter=4 wsum=1.875 addMax=.137`; `[RadAOC] c2=.5,0,1.0667,1.8963` | — | constant except slow timecycle `lim` |
| `vcsTrails` (:319) / `ivMode` (:186) / `ragdollEnable` (:244) | 1 / 0 / 1 | preset 14 owns `vcsTrails=0`; `ivMode` legacy alias; unknown-key warning at 21:09:07.781 | prior config audit | ignored/stale config keys; not tonemap |
| `skygfx.default.ini` | — | `tonemapOperator=0`, `minExposure=.5`, `maxExposure=2.0`, bloom/motionBlur off | not active | stale default template; don't use as reference |

**Config takeaway:** active config matches the tuned reference and now has the intended `.15` floor on disk; the only runtime config mismatch is the un-reloaded process. `ivGamma`/`ivExposure` are the only “look like tonemap settings” keys that are actively neutralised by design; do not chase them as flashing causes.

## 4. Minimal fixes with risk (not applied)

| Priority | Fix | Exact locations | Risk / test |
|---|---|---|---|
| **P0 (root cause)** | Stabilise the **gameplay** PBR ambient latch, not the tonemapper: apply the existing cutscene dwell + per-tick freeze + unconfirmed-drop hold whenever not `legacyFaithful` (or add a gameplay dwell `kGameAmbDipHoldMs` ≈200–500 ms). Minimal edit: remove `s_cutAmbGate &&` conditions in `GameAmbientServe` (`pipeline_ambient.cpp:593,610,636`) and use a dwell in the lower-drop branch for non-lf (`:464–478`), keeping receipts cutscene-gated if desired. | `src/render/pipeline_ambient.cpp:291–297,455–498,585–645`; gate `main_lights.cpp:633–655` | Delays real light drops up to dwell (≤500 ms; accepted in cutscene), must not freeze fast day/night transitions. Test next launch: `[VehAmbient]` no `.746↔.355`, `[PedAmbientSum] uniqOut=1 flips=0`, `[PBR-Ambient] final` stable; then judge whether any residual flash remains. |
| **P0 alternative (smaller behavioural change)** | Keep `GameAmbientThisFrame` for FFP only; for PBR `ApplyVanillaGuard` (`:722–729`, `:847`, `:901`) use a stable timecycle/game-owned reference (e.g. `AmbientLightColourForFrame_PedsCarsAndObjects` clamped, not per-entity `pAmbient` max). | `pipeline_ambient.cpp:722–729,769–905` | Medium: must preserve never-below-vanilla contract; test interiors/garage/twilight for wash. |
| **P1 (config verification)** | Relaunch once with current INI (`minExposure=.15`); verify `[Tonemap-L1] minE=0.150` and `[Tonemap] VAL exp≈0.39` (not `.500`). Optionally change non-legacy default `main_config.cpp:1692` from `.5` to `.15` to match reference for missing keys. | `E:\games\gtasa_skygfx_plus\skygfx.ini:304`; `src/core/main_config.cpp:1692` | No risk to running process; default change only affects fresh/missing-key INIs. |
| **P2 (state leak)** | Restore raw ZTEST/ZFUNC in sky/cube capture: save `devZtest`/`drvZtest` and `devZfunc`/`drvZfunc` in `SkyDrawState`/`SkyDrawStateSave`, raw-write them in `SkyDrawStateRestore` (or flush the rw ZTEST set before probe), so `sphere.exit`/`EnvCube` restore all three layers. Keep sky-authored ZTEST off inside the capture itself. | `src/render/env_capture.cpp:153–212`; `src/render/env_shared.h:70–91` | Low state-only risk; expected `[SkyRT] sphere.exit ZT … dev=1` and `[CloudShield]` guard disappears. Verify clouds/sky and `[CloudShield]` still correct; not a brightness fix by itself. |
| **P2 (periodic stall)** | Gate `[WhiteFrame]`/`[WfStage]` diagnostic readbacks on `postfxDumpDebug`; specifically skip `FxPostWfTonemapInputSample` and `FxPostWfReceiptExit` full RT0 readback when `postfxDumpDebug=0`, and keep only a cheap entry sample if bloom input clamp must remain (or reduce it to 8×8). | `postfx_wfreceipt.cpp:169–174,269–307`; `postfx_receipts.cpp:471–487`; `postfx_colourfilter_switch.cpp:107–116,577–578` | Low-performance/risk; reduces up to 3 full 1080p RT0 readbacks + sysmem allocations every 30 frames to 0–1; validate no `[WhiteFrame]`/whiteout regression. |
| **P3 (only if residual sun flash remains)** | Diagnose per-draw `pDirect` variation before changing parity; if confirmed on the same object, upload canonical `DirectionalLightColourForFrame`/`Weather__Dir*` to PBR `c5` or pin a frame-stable sun in gameplay. | `buildingPipe.cpp:1931–1932,3832–3833`; `vehiclePipe.cpp:2820–2823,4125–4128`; `vehicle_specular.cpp:342–449` | Medium: alters per-entity lighting parity; do after P0 A/B with `[PipeLights]`/`[VehSun]` receipts. |
| **P3 (optional)** | If GodRays edge pop is visible, add small hysteresis/soft fade to the `sun offscreen(margin)` gate; no periodic change needed. | `postfx_atmos.cpp:535–550` | Low visual risk; not root cause. |
| **No change** | Do not touch `tonemapMaxExposure`/key/adapt, `ivGamma`, ACES2 operator, dither, PostGrade curves, radiosity/bloom/fog constants for this symptom; they are static/slow and match the reference. If auto-exposure is enabled later, retain the guards at `Tonemap.hlsli:90–143` and re-test `[LumAudit]`. | `Tonemap.hlsli:90–143`; `postfx_colourfilter_modern.cpp:397–409` | Avoids masking the real upstream oscillator with tone-curve changes. |

## 5. Validation / limits

- Read-only analysis only: log snapshot copied to `%TEMP%\skygfx_dbg_snapshot.log`; Python/awk-style parsing of all 10,746 snapshot lines; `grep`/`read` over listed source, shaders, live INI, `configs\LA 1992.ini`, and reference reports.
- No build, no taskkill, no game-dir writes, no INI/source edits, no runtime relaunch, no screenshot/pixel forensic, no A/B toggle run (auto-exposure/cutscene or ambient-latch A/B remains for next run).
- Source line numbers are from the working tree at audit time; log line numbers refer to the snapshot (live log is append-only while pid 18576 continues).
- Limitation: `[Tonemap]` logs once per 3600 calls (~94 s) and `[PostFX]`/`[PBR-Ambient]`/`[PedAmbient]` are throttle/change-gated; there is no per-frame tonemap or per-frame ambient trace. Conclusions are based on the available receipts, the logged flip counters/values, and the code paths; a per-frame `[Tonemap]`/`GetTimecycleAmbientPBR` receipt would be the next diagnostic if P0 is applied and flashes persist.

Fix type: audit | Duration: ~35 min | Files: docs/reports/tonemap-flash-code-audit.md
