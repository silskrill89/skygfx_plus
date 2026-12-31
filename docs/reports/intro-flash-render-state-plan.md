# Intro cutscene "crazy flashing lights" — render-state / effects / corona / sprite / shadow / radiosity / bloom-side audit + permanent-fix plan

Lane: read-only analysis + plan. No source, shader, or INI file was edited; no build was run; `gta_sa.exe` (pid 23660) was not touched. The only artifact written is this file.

Evidence snapshot:
- Live log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (3,821 lines, session 2026-12-26 03:59:11 pid 23660; intro window 03:59:34.353–04:00:20.79).
- Archive `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-26_035911.log` (91,349 lines; earlier run, same cutscene classes).
- Live INI `E:\games\gtasa_skygfx_plus\skygfx.ini` (values quoted below from the file).
- Source snapshot is the current working tree (heavily modified over HEAD `24d911a`); all file:line references are current-tree lines.

---

## 0. TL;DR — verdict and priority

1. **CONFIRMED, highest-confidence "flashing" source in this lane: the PBR/ped game-ambient latch oscillates inside the exterior cutscene (prolog3).**
   - Live log: `[AmbFrozen]` makes `drop`→`obs` pairs from `0.426` to `0.274` (and later `0.383`/`0.246`) every ~0.4–0.9 s (`skygfx_dbg.log:3280-3281,3306-3309,3325-3327,3354-3359,3391-3393,3426-3428,3651`); `[VehAmbient]` reports final ambient `0.383` (9×), `0.426` (7×), `0.246` (7×), `0.274` (5×); `[PedAmbientSum]` reports **`flips=49` and `uniqOut=6`** in the 2 s window ending 04:00:20 (`:3781`), with `flips=9` (`:3362`) and `flips=4` (`:3436`) earlier.
   - Earlier archive confirms the same mechanism with larger amplitude: `[AmbFrozen] 0.773 → 0.181 src=drop` (`skygfx_dbg_2026-12-26_035911.log:1495,2006`), `[VehAmbient] 0.773 → 0.181 → 0.770 → 0.297 → 0.770 → 0.305 ...` (`:1499,2007,2343,2441,2510,2603`), `[PedAmbientSum] uniqOut=8 flips=30` (`:3410`).
   - This value is uploaded as ambient by PBR buildings, PBR vehicles and peds through `GetTimecycleAmbientPBR()` (`pipeline_ambient.cpp:598-733`, `chars_ambient.cpp:640-759`, `vehicle_specular.cpp:253-399`), so the whole exterior scene/vehicle/ped brightness pulses. This is the residual **R1** already predicted in `docs/reports/ped-interior-flicker-analysis.md:98` ("frozen can dip to a frame whose only observations were the low side"), now live in the exterior cutscene.

2. **CONFIRMED, medium-severity boundary flash: `CCutsceneMgr__ms_running` goes false between `prolog1` and `prolog3`, opening every cutscene-gated post-effect for one frame.**
   - Live log: `[SysDump] ... cut=0` at 03:59:57.030 (`skygfx_dbg.log:2531`); immediately after, `DrawVelocityBuffer` creates its texture (`:2680`), `DrawSSAO_Overhaul` runs and composites `aoOk=1` (`:2681-2689`), Bloom allocates 4 float mips and runs extract/down/up/composite (`:2691-2700`), `DrawIVGrade` runs (`:2701`), motion-blur path runs (`:2702`), `DrawHeightFog` draws a 15 % full-screen fog wash (`:2703-2704`), GodRays attempts (SunGate reject, `:2705`), and `[WfStage]` records the chain (`:2707-2718`). `[PedDirect] ... cutscene=1` resumes at 03:59:57.419 (`:2719`).
   - All of those passes use `IsGameInMenuOrPaused()` which includes the **raw** `CCutsceneMgr__ms_running` (`postfx_state.cpp:90-92`), or the raw flag directly (`postfx_atmos.cpp:130`, `postfx_colourfilter_modern.cpp:235`). One frame of SSAO multiply + Bloom + IVGrade grade + HeightFog (plus resource creation) then all vanish is a cutscene-boundary flash and a mid-cutscene resource-churn risk.

3. **CONFIRMED, medium-low: Radiosity runs uncapped during the entire cutscene and consumes a stale SSAO AO raster after the boundary.**
   - `RadiosityBody`/`Radiosity_shader` have no cutscene gate (`postfx_radiosity_body.cpp:24-102`, `postfx_radiosity.cpp:107-525`); live log has `[PostFX] Radiosity: ... doRad=1 ... passes=2` and `[RadOut] ... iter=4 ... addMax=0.137` in both cutscene segments (`:1239-1241,1660-1662,2423-2425,3117-3119,3548-3550`).
   - Before the boundary `[RadAOC] c2.x=0.000 aoRas=0x0`; after the one transition SSAO frame, `[RadAOC] c2.x=0.500 aoRas=1920x1080` (`:3118,3549`). SSAO is skipped in cutscenes (`postfx_ssao_overhaul.cpp:53`), so the AO buffer consumed by radiosity is frozen/stale; `RadiositySSAOOutputRaster()` returns `g_ssaoOutputRaster` unconditionally (`postfx_depth.cpp:151-157`).

4. **Corona/sprite state is not the primary cause in this run, but the depth-off state leak is still alive and only masked by per-draw repair.**
   - Every observed `CoronaDepthExit` is `OK` (24/24; interior rows capture `zen=0 zf=8` with `replayed=0`, exterior rows capture `zen=1 zf=4` with `replayed=1`; e.g. `:1165,3148,3577,3810`), every `CoronaBlend` shows additive `blend=1 src=2 dst=2`, every `SfFlushCorona` post-state is `zen=1 zf=4 ok=1` (`:2326-2348`), and every `SfFlushAddSum` has **`fail=0`** (e.g. `:2808,3179,3645`). There are zero `CoronaDraw`/`ConeReceipt`/`HaloDraw`/`PoolDepth`/`CoronaSrc` lines in the intro; `[PtLightDiag]` reports `glowBranch=2` but no draw receipts (`:3451,3570,3639,3803`).
   - Still, the incoming device state is dirty: `[CloudShield] ZFUNC guard: captured dev zfunc=8 zen=0 -> canonical` fires 5× (`:1066,1609,2377,3088,3519`), quiet flushes arrive as `blend=0 src=5 dst=6 zen=0 zf=8` and are force-repaired (`:2326-2348,2519-2520,2564`), and `[CMP2-POST]` leaves `zen=0 zf=8` (`:2525`, plus periodic lines). This is a latent through-wall/flicker class if any flush is unshielded or arrives inside a cloud window (documented open gap in `docs/reports/2d-light-plane-inventory.md:143,153`), not a proven visible flash in this run.

5. **Benign / not primary in this run:** Bloom in-cutscene (`passRuns=0`; `:1188,1639,2406,3103,3533`), GodRays (no draw; sunShafts=0, sunGlare/doglare=0), HeightFog (gated inside cutscene; only boundary), SSAO (gated inside cutscene; only boundary), SMAA spatial (no skips/faults; temporal Pass3 skipped every time because velocity unavailable), tonemap exposure (`auto=0`, cutscene clamp consistent; no per-frame exposure oscillation), shadows/InteriorSun/SunBasis (vectors stable, state repairs balanced), actual corona/point-light draws (none in intro), `Radiosity_VCS` (inactive `vcs=0`).

6. **Dead guard found:** `[Tonemap] cutscene clip trim` (the whiteout protection in `postfx_colourfilter_modern.cpp:316-344`) cannot run in a normal cutscene because `FxWhiteFrameDue()` returns false when `postfxDumpDebug=0` and `IsGameInMenuOrPaused()` is true (`postfx_receipts.cpp:453-470`), so `s_pfWfEntry.valid` is never true. The first-frame `BloomInfo` `preP99=0.992 preClip=12.5%` (`:1188`) is sampled independently by the BloomInfo receipt and never feeds the trim. This is a whiteout robustness bug, not a flash source by itself.

---

## 1. Intro timeline, session facts and INI

| Fact | Value | Evidence |
|---|---|---|
| Session | pid 23660, build `DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)` | `skygfx_dbg.log:2-4` |
| Segment A (prolog1, airport interior) | 03:59:34.353–03:59:57.03; `area=14`, `int=1`, `cut=1`; `[CutsceneHook]` at `:916` | `:916,1322,2471` |
| Boundary | 03:59:57.030 `[SysDump] ... area=0 int=0 cut=0`; `InteriorSun transition 1->0` 57.031 | `:2531-2532` |
| Segment B (prolog3, Grove exterior) | 03:59:57.419–04:00:20.79; `area=0`, `int=0`, `cut=1` | `:2719,2843` |
| Intro extent | 03:59:34.353 first `PedDirect`/`CutsceneObj`; 04:00:20.714 `PostFX-REPORT frame=5533`; 04:00:20.789 last `VehAmbient` | `:916,3818,3820` |
| Render frame rate | ~5,533 frames / 46.36 s ≈ 119 fps average; `PostFX-REPORT` ~0.5 s cadence | `:1229,3818` |
| Live INI | `radiosity=Shader radiosityEnable=1 radiosityRenderPasses=4 radiosityAO=1 radiosityAOStrength=0.5`; `ssaoEnable=1 ssaoBlurPasses=2 ssaoTemporalEnable=0`; `smaaEnable=1`; `bloomEnable=1`; `godRaysEnable=1 godRaysExposure=.0025`; `sunShaftsEnable=0`; `sunGlare=0`; `heightFogEnable=1`; `motionBlurEnable=1`; `ivGradeEnable=1 ivGradeMask=127`; `shadowMode=1 shadowContractEnable=0`; `legacyFaithful=0`; `coronaBlendShield=1 coronaZtest=1`; `effectsEnable=0` | `E:/games/gtasa_skygfx_plus/skygfx.ini:6,58,79-82,105-106,150-155,169-176,184-185,195,201-205,237-243,251,258,261-270,285,287-289,294-303` |
| Tag counts in intro window | `PedDirect=128` (cap reached at `:3064`), `ShadowState=101`, `ZState=54`, `InteriorSun=48`, `SunBasis=47`, `PostFX-REPORT=47`, `FlushShieldReapply=47`, `CoronaDepthExit=24`, `CoronaBlend=24`, `SfFlushCorona=8`, `PtLightWin=25`, `CoronaShield=4`, `CloudShield=5`, `CMP2=40`, `CMP2-POST=40`, `FlushDraw=9`, `FlushDraw3L=9`, `SfFlushAddSum=11`, `AmbFrozen=32` (cap), `VehAmbient=32` (cap), `BloomInfo=5`, `RadOut=5`, `RadAOC=5`, `HeightFog=1`, `DrawGodRays enter=1`, `DrawSSAO_Overhaul ENTER=1`, `DrawIVGrade=1`, `MBOut=1` | parsed from live log; examples cited throughout |

---

## 2. Per-frame / shot-varying effects and state during the intro

Verdict scale: **HIGH** = proven, can visibly flash alone; **MEDIUM** = proven toggle/flash event; **LOW/LATENT** = state repaired/limited or needs another trigger; **BENIGN** = no per-frame cutscene change shown.

| # | Subsystem / varying state | Log evidence (file:line) | Source (file:line) | Can produce visible "flashing lights"? |
|---|---|---|---|---|
| 1 | **PBR/ped game-ambient latch** | Exterior: `[AmbFrozen]` drop/obs pairs `0.426→0.274→0.426` (`:3280-3281,3306-3309,3325-3327,3354-3359,3391-3393,3426-3428`), later `0.426→0.383` (`:3651`) and cap exhausted; `[VehAmbient]` final values `0.383×9, 0.426×7, 0.246×7, 0.274×5, 0.150×2` (e.g. `:3262,3307,3326,3355,3653,3660,3683,3745,3804,3820`); `[PedAmbientSum] flips=49 uniqOut=6` (`:3781`), `flips=9` (`:3362`), `flips=4` (`:3436`). Interior is stable: `flips=0` every window `:1415..2488`. Archive repeats with larger amplitude: `0.773→0.181` (`035911.log:1495,2006`), `[PedAmbientSum] flips=30 uniqOut=8` (`:3410`). | `pipeline_ambient.cpp:340-411` (dip hold `kGameAmbDipHoldTicks=2` `:289`, drop branch `:384-400`), `:443-474` (`GameAmbientServe` serves `frozen` then in-tick max `:448-456`), `:476-486` (skips our override `:483-484`), `:598-733` (zero guard/vanilla guard/stage 5); `chars_ambient.cpp:56-78` (frozen in cache key `:62-64`), `:640-759` (`:654,659,666-670,703-717`), `:250-307` (flip counter `:265-267`); `vehicle_specular.cpp:253-399` (ambient upload `:275,298`; `[VehAmbient]` receipt `:360-397`) | **HIGH — primary.** Applied to PBR buildings, vehicles and peds; 1.55× (live) / 4.3× (archive) whole-scene/surface brightness oscillation. Likely reads as surfaces/headlights/reflections "flashing". |
| 2 | **Cutscene gate transient `cut=0` at prolog1→prolog3 boundary** | `[SysDump] cut=0` `:2531`; then `DrawVelocityBuffer: texture created` `:2680`; `DrawSSAO_Overhaul ENTER`/`InitSSAOResources`/composite `aoOk=1` `:2681-2689`; Bloom 4 mips/extract/composite `:2691-2700`; `DrawIVGrade: desat=0.02 gamma=0.78 exposure=1.04 ... bloom=0.55` `:2701`; `MBOut` `:2702`; `DrawHeightFog` `:2703-2704`; `SunGate reject` `:2705`; `WfStage` chain `:2707-2718`; cutscene resumes `:2719`. | `postfx_state.cpp:90-92` (`IsGameInMenuOrPaused` uses raw cutscene flag); `postfx_ssao_overhaul.cpp:53`; `postfx_fx_post.cpp:81,181,223,264`; `postfx_fx_passes.cpp:502,590`; `postfx_ivgrade_draw.cpp:267`; `postfx_atmos.cpp:122,130,468`; `postfx_temporal.cpp:576,907`; `postfx_colourfilter_modern.cpp:235`; `postfx_colourfilter_switch.cpp:327-342,474-534` | **MEDIUM — boundary flash.** One frame stacks SSAO multiply + Bloom + IVGrade + 15 % HeightFog + velocity/texture creation, then all disappear; may blow whites/bright areas at each cutscene transition. Also creates bloom/SSAO resources mid-cutscene. |
| 3 | **Radiosity additive composite + stale AO gate** | `[PostFX] Radiosity`/`[RadOut]` every log window (`:1239-1241,1660-1662,2423-2425,3117-3119,3548-3550`), `addMax=0.137`, `iter=4`; `[RadAOC]` interior `c2.x=0.000 aoRas=0x0` (`:1240,1661,2424`), exterior `c2.x=0.500 aoRas=1920x1080` (`:3118,3549`) after the transition SSAO composite created `raster=1C1D4AF0 aoOk=1` (`:2688`). | `postfx_radiosity_body.cpp:24-102` (no cutscene gate), `postfx_radiosity.cpp:107-525` (no cutscene gate; AO gate `:281-333`, composite `:429-447`); `postfx_depth.cpp:151-157` (`RadiositySSAOOutputRaster` unconditional); SSAO skip `postfx_ssao_overhaul.cpp:53` | **MEDIUM-LOW.** Additive every-frame lift amplifies bright sources; AO gate flips once at boundary and then uses stale AO. Not a per-frame flip by itself, but a halo/whiteout amplifier and boundary change. |
| 4 | **Corona / point-light / sprite state and depth-off incoming state** | No `CoronaDraw`/`ConeReceipt`/`HaloDraw`/`PoolDepth`/`CoronaSrc` lines; `[PtLightDiag]` `cutscene=1 n=2 fog1=2 glowBranch=2` but no draw receipts (`:3451,3570,3639,3803`). `[CoronaShield] additive drift (forced)` 4× (`:1160,1487,3299,3375`), `[CoronaBlend] blend=1 src=2 dst=2` all 24 rows, `[CoronaDepthExit]` all `OK`: interior `capture zen=0 zf=8 replayed=0` (e.g. `:1165,1643,2110`), exterior `capture zen=1 zf=4 replayed=1` (`:3148,3577,3810`). `[SfFlushCorona] action=forced pre(b=0 src=5 dst=6 ... zen=0 zf=8) post(b=1 src=2 dst=2 ... zen=1 zf=4 ok=1)` 8× (`:2326-2348`); `[SfFlushAddSum] ... fail=0` (`:2808,2985,2989,3045,3179,3230,3238,3635,3637,3638,3645`); `[CloudShield] captured dev zfunc=8 zen=0 -> canonical` 5× (`:1066,1609,2377,3088,3519`); quiet `[FlushDraw] blend=0 ... zw=0 zen=0 zf=8` + `FlushDraw3L` caches vs device split (`:2519-2520,3743-3744`); `[CMP2-POST] zen=0 zf=8` (`:2525`); `[FxAlphaGate] DEFER tag=PostFx.exit corona=1` 5× (`:1242,1668,2436,3136,3562`); `[SfConsensus] deferred-additive-hold` `:2323-2324`. | `corona_window.cpp:150-225,419-507,559-715`; `coronaShield.cpp:356-449`; `corona_draw.cpp:236-417,801-895`; `corona_state.cpp:155-256`; `spriteflush_state.cpp:84-236,318-407,463-646` (dead-depth heal `:505-519`); `spriteflush_consensus.cpp:42-66,171-258,599-683`; `spriteFlushShield.cpp:78-90,1107-1315` (corona atlas discriminator `:1151-1154`, depth healed `:1296-1297`); `main_scene.cpp:684-790,792-836,1105-1131`; `radar_hooks.cpp:381-391`; `shadowContract.cpp:1427-1431,2021-2041` | **LOW/LATENT in this run; known flash class if repair misses.** All actual draws are repaired (`OK`/`ok=1`/`fail=0`), no point-light/corona draw receipts exist in intro. Residual dirty depth source remains (`CloudShield`, `CMP2`, quiet flush pre-state); an unshielded or cloud-window-deferred atlas batch would still draw depth-off through walls. |
| 5 | **SMAA spatial / temporal** | SMAA runs every cutscene frame; `Pass3 skipped: motion vectors unavailable (velEnable=1 velTex=00000000 produced=0)` at `:1253,1673,2441`; later `velTex=1EA24D20 produced=0` `:3141,3567`; no `SKIP`/`FAULT` lines after startup. | `postfx_smaa_pass.cpp:93-166` (no cutscene gate), temporal gate `:664-666`, fallback copy `:834-865`; deferred init `postfx_smaa_init.cpp:45-58,128-228`; velocity buffer `postfx_temporal.cpp:551-602` | **BENIGN.** Spatial AA only; temporal always skipped; no per-frame on/off in log. Keep spatial AA enabled in cutscenes. |
| 6 | **Bloom / DOF / SunShafts / CA / Grain / HeightFog / GodRays inside cutscene** | `[BloomInfo] cutscene=1 bloomEnabled=1 passRuns=0` all 5 rows (`:1188,1639,2406,3103,3533`); `[PF] FX pre-tonemap group gates: 0/0/1`; `[PF] Lens group` only gate log; `sunShaftsEnable=0`, `godRays` only `DrawGodRays enter` `:1235` and transition `SunGate reject` `:2705`; `DrawHeightFog` only boundary `:2704`; zero `DrawIVGrade:` lines except boundary `:2701`. | `postfx_state.cpp:90-92`; `postfx_fx_post.cpp:71-82,176-182,211-224,249-264`; `postfx_fx_passes.cpp:497-503,583-591`; `postfx_atmos.cpp:115-131,456-469`; `postfx_ivgrade_draw.cpp:203-238,267-268`; `postfx_colourfilter_switch.cpp:327-342,474-534` | **BENIGN in-segment; boundary only** (row 2). |
| 7 | **Tonemap / exposure / cutscene clip trim** | Interior `[Tonemap] cutscene exposure clamp: sceneExp 1.500 -> 1.000` and `VAL exp=0.898 toe=0.283 ...` constant at `:1223-1226,1653,2416,2450-2451`; exterior `BloomInfo exp=0.472 sceneExp=0.530` constant (`:3103,3533`); `auto=0`; no `[Tonemap] cutscene clip trim` lines (trim guard not sampled: `FxWhiteFrameDue` false in cutscene). | `postfx_colourfilter_modern.cpp:195-197,235,303-344,345-357,365-403,510-511`; `postfx_receipts.cpp:453-470`; `postfx_wfreceipt.cpp:269-332` | **BENIGN for flicker** (no per-frame exposure oscillation shown). **LATENT whiteout guard dead** (trim never sees entry histogram in normal cutscene run). |
| 8 | **Shadows / InteriorSun / SunBasis / ShadowState / LegacySync** | `[InteriorSun]` active=1 constant interior then one transition 1→0 (`:2532`); `[SunBasis]` vectors/stencil/latched constant (`override=1` interior, `override=0` exterior; `idx` cycles only because timecyc index changes); `[ShadowState]` drift bits always repaired (`0x300800` `:1480`, `0x600700` `:1545`, exterior `0x000400` `:3123,3197,3291`; out drift `0x000000`); `[BldShadow] in=0 out=0`; `[LegacySync]` drift 1–3 fixed each pass (`:1151-1155`); `[DecalFix] forced=5 mask=0x1E8` repeated semantic repair (`:3808`); `shadowContractEnable=0` (`:73`). | `bld_shadow.cpp:69-87,109-157,170-222`; `shadowContract.cpp:2677-2978,2983-3001,3391`; `interior_shadows.cpp:252-259,377-417,419-541`; `main_scene.cpp:421-444` | **BENIGN for per-frame flashing.** No proven visible shadow toggle; state drift repaired. `shadowContractEnable=0` means bypass; do not enable blindly (look risk). |
| 9 | **Per-entity `pDirect` / vehicle sun** | Interior `[PedDirect]` col alternates `0.498`/`0.996` and `frameAt` alternates vertical vs outdoor per span (`:1350-1364` etc); `[PipeLights]` 1 s samples show dir/col moving (`:1076,1354,1384,1438,1576,2022,2455,2950,3071,3160,3328,3360,3432,3484,3503,3618,3747`); exterior `[VehSun]` all `used=live`, never `zero`/`hold`; `[VehParity]` interior sun/ambient stable (`:1711-1877`). | `chars_ambient.cpp:470-555` (pDirect save/restore, activation `:545-548`); `vehicle_specular.cpp:311-330` (VehSun 1-frame hold, not firing because flag stays 1); `pipeline_lights.cpp:30-49,149-222` (1 s summary) | **UNPROVEN / possible compound.** `PedDirect` is per-entity game lighting (different cutscene actors); 1 s `PipeLights`/`VehSun` samples are not per-frame proof. Could add object brightness variation on top of row 1; probe before changing pDirect. |
| 10 | **State consensus / shield repair** | `[FlushShieldReapply] state=... why=dev authority/devdrv consensus` 47× (e.g. `:2562-2563,3161-3162,3231-3237,3633-3634,3725-3726,3793-3800`); `[StateCoh] alpha-exit restore!=pin ...` 11× (`:1023,1605,3508`), `[PipeState] L3 drift state=14/25` (`:1006,1594,3511`); `[FxAlpha] Clouds/RenderEffects.enter drift BEFORE repair` (`:1608,2376,3087,3517`); `[FxAlphaGate] DEFER` 5×. | `spriteflush_consensus.cpp:171-258,599-683`; `pipeline_state.cpp` state/alpha pins (see `state_txn.cpp:418-561`); `main_scene.cpp:684-790,819-835` | **BENIGN in receipts** (all repaired); residual state thrash is a latent risk and the source of row 4's dirty depth. |

### Why row 1 is the prime suspect for the user's exact phrase

The user says "crazy flashing lights throughout intro". In the live log the exterior cutscene has **49 `out` flips in a 2 s window** (`PedAmbientSum flips=49`, `uniqOut=6`, values `0.233..0.383`; `:3781`) and the frozen ambient explicitly prints `drop` immediately followed by `obs` for the same tick (`:3280-3281`, `:3306-3309`, etc.). The archive shows the same mechanism with `0.773 ↔ 0.181` plus `0.770 ↔ 0.297..0.347` alternation (`035911.log:1495,2006,1499,2007,2343,2441,2510,2603`) and `flips=30` (`:3410`). This value feeds every PBR surface/ped/vehicle ambient upload, so "lights" (headlights, street-lit surfaces, vehicle paint/reflections, white walls) modulate with the scene's lighting. The previous `flashing-lights-postfx-analysis.md:71` ranked exactly "PBR ambient source oscillation (high)" but left it unfixed; the current live log is post-`ped-interior-flicker` fix and proves the residual **R1** survived.

Secondary: the boundary `cut=0` stack (row 2) gives a distinct one-frame bright/fog flash at every cutscene file switch (here `prolog1` → `prolog3`), and row 3 (radiosity) adds a constant additive glow and changes AO gating at that boundary. The corona/sprite depth-off state (row 4) is real but every current flush is repaired; it is a latent flash class rather than the observed intro mechanism.

---

## 3. Prior "flashing lights" reports — known roots and what is already fixed

| Report | Known root / finding | Status vs this run |
|---|---|---|
| `docs/reports/flashing-lights-postfx-analysis.md` | Ranked: (1) PBR ambient source oscillation `AmbFrozen` seed→obs→drop; (2) SunBasis index churn; (3) corona depth/state mismatch; (4) tonemap/exposure clamp; (5) godrays/shafts; (6) bloom resource churn/sampler; (7) StateCoh epoch; (8) WfStage white gate. | #1 is **confirmed live** in exterior cutscene (current + archive). #3 mostly repaired by later corona/sprite fixes (`CoronaDepthExit` OK, `SfFlushCorona ok=1`). #4 not oscillating (`auto=0`, exp constant). #5 godrays no draw. #6 no per-frame bloom in cutscene (only boundary allocation). #7 repairs happen but no drift signature. |
| `docs/reports/sprite-flush-depth-fix.md`, `corona-draw-pointlight-fix.md`, `2d-light-plane-inventory.md`, `corona-master.md` | "Flashing lights / 2D corona planes through buildings": quiet-window individual corona atlas depth was off (`zen=0 zf=8`) while blend was forced additive; fixed by forcing canonical depth in `spriteFlushAdditiveReassert` (`spriteFlushShield.cpp:1151-1154,1255-1296`) and depth-healed close (`spriteflush_state.cpp:505-519`). Residuals: close replay can still restore captured degenerate depth outside forced path (`spriteflush_state.cpp:522-539`), `coronaAtlas` detection skips when any window open (e.g. cloud window; `spriteFlushShield.cpp:1151`), radar mask/`0x701FE9`/`CMP2` dirty writers (`2d-light-plane-inventory.md:73-75,122-131,150,153`). | Current intro confirms: no point-light/corona draw receipts; `CoronaDepthExit` 24/24 OK; `SfFlushCorona` pre 0/8 → post 1/4 ok; `SfFlushAddSum fail=0`; but `CloudShield` still captures `zfunc=8 zen=0` 5× (`:1066,1609,2377,3088,3519`) and quiet flush pre-state is 0/8 (`:2326-2348,2519`). Latent, not primary in this log. |
| `docs/reports/cutscene-whiteout-lightfix.md`, `airport-cutscene-flicker.md`, `cutscene-vehicle-flicker-fix.md`, `cutscene-light-residuals.md` | Airport whiteout: `chars_PedFillEnter` raised `pDirect` to `.996` and doubled PBR lighting; fixed by keeping pDirect game-driven and using `RpLightSetColor` dirty flag. Airport CJ/suitcase 0.5× toggle fixed by pDirect flag/colour save/restore. Taxi 1-frame sun drop fixed by `RenderFadingInBuildings` flag restore and `VehSun` 1-frame hold. `cutscene-light-residuals` fixed SEH/debt/global state and documented InteriorSun/pAmbient. | Current run: no `[PedLight]`/`[CutsceneLight]` raise; `[PedDirect]` flags=1, `rw=1`, amb=0.150 constant interior; `[VehSun] flag=1 used=live` only. These roots are controlled. The remaining `PedDirect` per-entity colour/heading alternation and exterior ambient oscillation are **not** addressed by these fixes. |
| `docs/reports/ped-interior-flicker-analysis.md` | Proved per-entity `pAmbient` alternation; landed `GameAmbientThisFrame` per-game-frame max latch. Listed residual **R1** (`frozen` can dip on low-only frames, `pipeline_ambient.cpp:288-302,304-325,333-334`), R2 cache key, R3 one-frame enex lag, R5 building ambient lag. | **R1 is exactly the live exterior cutscene defect**: archive/current `drop`/`obs` pairs and `flips=30/49`. R2 was later addressed by adding frozen to the cache key (`chars_ambient.cpp:62-64`). Interior (`flips=0`) is stable thanks to the latch; exterior exposes R1. |
| `docs/reports/visual-issues-02h14.md` | F1 static cutscene whiteout (`preClip=12.5%`), F2 HeightFog gray veil during cutscene; F4 cutscene vehicle env binding; F3/F5 not this lane. | F2 led to HeightFog cutscene gate (`postfx_atmos.cpp:130`). Live log still shows boundary HeightFog draw (`:2704`) because `ms_running` is false; F1 clip trim guard is dead in cutscene (`postfx_receipts.cpp:453-470`). |
| `docs/reports/whiteout-timeline.md`, `whiteout-2346-rootcause.md` | Post-cutscene whiteout correlated with `DrawGodRays` and `DrawHeightFog`, near-plane change; GodRays/HeightFog p5. | Current `sunGlare=0`, `sunShafts=0`, GodRays rejected (`SunGate reject ::2705`), HeightFog only boundary; no `[WhiteFrame]` lines in live log because `FxWhiteFrameDue` is false in cutscene with `postfxDumpDebug=0`. Keep latent gate fix. |
| `docs/reports/tenpenny-cutscene-audit.md` | `prolog3` (cab→cruiser arrest) audit: bloom cut in cutscene, corona halos/shadows risks, exposure/tonemap clamp. | Matches segment B; confirms prolog3 is exterior Grove Street. Our evidence adds the ambient oscillation (primary), boundary gate, and radiosity stale AO. |

---

## 4. Comprehensive permanent-fix plan

Principles: one deterministic cutscene gate for all mod-only post/effects; cutscene-stable lighting values; never rely on a per-draw repair to hide state that still toggles; keep gameplay paths and `legacyFaithful` bit-identical; no INI defaults changed; no shader edits required.

### P0 — Cutscene-stable game-ambient latch (fixes primary HIGH flashing)

**Target files:** `src/render/pipeline_ambient.cpp` (primary), optional receipts in `src/entities/chars_ambient.cpp` / `src/render/vehicle_specular.cpp`.

**Minimal edit shape:**
1. In `pipeline_ambient.cpp` (`GameAmbientRollFrame`, `:340-411`) add cutscene hold state near `s_gameAmb`:
   - On `CCutsceneMgr__ms_running` (or the new `PostFxCutsceneActive()` helper from P1, declared extern), track when the current lower-`accum` streak began in `CTimer` ticks (`GameFrameTick()`, already `:332-338`).
   - In the lower branch (`:384-400`), replace the fixed `lowStreak >= kGameAmbDipHoldTicks(2)` drop with: accept a cutscene drop only after the lower value persists uninterrupted for `kCutsceneAmbDipHoldMs` (suggest 500 ms; reset on any raised/equal tick), otherwise hold/raise `frozen` to the old value. `kGameAmbDipHoldTicks=2` (`:289`) is far too short at ~120 fps (2 frames ≈ 16 ms) and is exactly what produces the 0.426↔0.274 and 0.773↔0.181 pairs.
   - Keep the non-cutscene branch unchanged (`kGameAmbDipHoldTicks=2`) to preserve gameplay responsiveness.
2. In `GameAmbientServe` (`:443-474`) prevent serving an unconfirmed drop within the new tick: if cutscene is active, the roll lowered `frozen` (`s_ambChangeSrc=="drop"`) and `!s_gameAmb.accumValid`, return the previous served value (`s_ambServedLast`) instead of the lowered `frozen`; only publish the lower value once an observation in the new tick confirms it. This closes the same-tick `drop`→`obs` pair (`:3280-3281`) where early draws get low and later draws get high.
3. In `s_gameAmb` state, reset the cutscene lower-streak/served hold on cutscene entry/exit (`CCutsceneMgr__ms_running` edge or `side` change) so a cutscene switch does not inherit a pending low hold.
4. No change to `GetTimecycleAmbientPBR()` stage order, floors, or VanillaGuard (`:699-733`); this preserves the never-below-vanilla law and gameplay look.
5. Receipts:
   - Raise/duplicate bounded ambient receipts so they cover the whole intro: `AmbFrozen` cap 32 (`:291-292`) and `VehAmbient` cap 32 (`vehicle_specular.cpp:375`) both exhaust before 04:00:20 in the live run. Add a 2 s bounded `[AmbCut]`/`[VehAmbientSum]` summary with `min/max/uniq/flips/holdDrops` and `cutscene=1`; keep first-N change lines. Alternatively raise only the cutscene-window caps (safe because cutscene-gated).
   - `chars_ambient.cpp` `[PedAmbientSum]` already prints `flips=`, `uniqOut=`, `out=`; no format change required for acceptance.

**Risk:** an intentional cutscene fade/darkening that arrives as a sustained lower game ambient will be delayed by up to `kCutsceneAmbDipHoldMs` (500 ms); a held high value (`0.773` in archive) may keep surfaces brighter than the alternating low average. That is consistent with the existing VanillaGuard "never below vanilla high" direction and avoids the visible dark flicker; if a cutscene fade must be exact, shorten the hold to ~250 ms and/or allow a monotonic slow release after sustained low (e.g. two consecutive accepted holds) instead of a hard step. Gameplay unchanged.

### P1 — Deterministic debounced cutscene visual gate (fixes boundary stack, one source of truth)

**Target files:** `src/render/postfx_state.cpp` (helper + `IsGameInMenuOrPaused`), `src/render/postfx_internal.h` / foreign declaration as needed, plus explicit uses in the files below.

**Minimal edit shape:**
1. In `postfx_state.cpp` near `IsGameInMenuOrPaused` (`:90-92`), add `bool PostFxCutsceneActive(void)`:
   - `CCutsceneMgr__ms_running != 0` → latch/refresh hold and return true.
   - On falling edge, keep returning true until `kCutsceneGateHoldMs` (suggest **750 ms**; measured observed gap `SysDump cut=0` 03:59:57.030 → `PedDirect cutscene=1` 03:59:57.419 is ≈0.39 s, and the true `ms_running` low window can be wider than one sample). Decrement using `CTimer::m_snTimeInMilliseconds`/`GetTickCount` or a render-frame delta so multiple calls per frame cannot drain it instantly.
   - `CMenuManager__m_bMenuActive` and `CPostEffects::m_bDisableAllPostEffect` remain separately checked by `IsGameInMenuOrPaused`; menu/pause behavior unchanged.
   - Emit a bounded transition receipt `[PostFX-Gate] cutscene=%d holdMs=%d` on edge changes (not per frame).
2. Change `IsGameInMenuOrPaused()` (`postfx_state.cpp:91`) cutscene term from `CCutsceneMgr__ms_running` to `PostFxCutsceneActive()`. This automatically covers:
   - `DrawSSAO` (`postfx_ssao.cpp:360`), `DrawSSAO_Overhaul` (`postfx_ssao_overhaul.cpp:53`);
   - `DrawSunShafts` / `DrawDOF` (`postfx_fx_passes.cpp:502,590`);
   - `DrawBloom` / `DrawChromaticAberration` / `DrawFilmGrain` / `DrawFXAA3` (`postfx_fx_post.cpp:81,181,223,264`);
   - `DrawIVGrade` (`postfx_ivgrade_draw.cpp:267`);
   - `DrawHeightFog` (`postfx_atmos.cpp:122`; also replace the raw check at `:130` with `PostFxCutsceneActive()` for direct callers);
   - `DrawGodRays` (`postfx_atmos.cpp:468`);
   - `DrawVelocityBuffer` (`postfx_temporal.cpp:576`) and `DrawMotionBlur` (`postfx_temporal.cpp:907`);
   - SMAA temporal (`postfx_smaa_pass.cpp:666`) and PipeChain (`postfx_pipechain.cpp:327`).
3. Explicitly keep **spatial SMAA enabled** during cutscenes (`DrawSMAA` main body has no cutscene gate; only temporal condition at `postfx_smaa_pass.cpp:666` uses `IsGameInMenuOrPaused`). Add `!PostFxCutsceneActive()` to that temporal condition for clarity; do not gate `DrawSMAA` itself.
4. Change cutscene-mode consumers of the raw flag to `PostFxCutsceneActive()`:
   - `postfx_colourfilter_modern.cpp:235` (`isCutscene`) so exposure clamp (`:303-315`), interior clamp (`:345-357`) and nightFactor cutscene guard (`:510-511`) stay active through the boundary frame;
   - `postfx_atmos.cpp:130` as above;
   - `postfx_smaa_pass.cpp:666` as above.
   - Keep raw `CCutsceneMgr__ms_running` only in receipts (`postfx_wfreceipt.cpp:306,318`, `coronaShield.cpp:658`) and diagnostics that should report the actual flag; do not change their meaning.
5. Add a one-time/throttled receipt when a cutscene-gated pass would have run on the boundary frame, e.g. `[PostFX-Gate] suppressedAtBoundary=%d cutscene=%d hold=%d`; and `BloomInfo passRuns` should remain `0` for every cutscene line.

**Risk:** postfx mod effects re-enable `750 ms` after a true cutscene ends (could be a noticeable pop after cutscene→gameplay). Tune hold to the measured gap (0.4–0.5 s) and verify boundary logs; if a shorter hold is preferred, use 500 ms and confirm no postfx execution at the transition. `legacyFaithful`: all mod-only passes already early-return under `postfx_lf()`; the helper only decides cutscene skip and does not alter lf output. Menu/pause untouched.

### P2 — Radiosity cutscene gate + AO gate ownership/staleness

**Target files:** `src/render/postfx_radiosity_body.cpp`, `src/render/postfx_radiosity.cpp`, `src/render/postfx_depth.cpp`, `src/render/postfx_ssao_overhaul.cpp` (and header if exporting frame flag).

**Minimal edit shape:**
1. In `RadiosityBody` (`postfx_radiosity_body.cpp:24-35`) after the `config`/`pRasterFrontBuffer` null guards and before `[PostFX] Radiosity` (`:56-59`), add:
   `if(!config->legacyFaithful && PostFxCutsceneActive()){ bounded receipt "[RadOut] path=skip reason=cutscene"; return; }`
   (declare/use the P1 helper). Also add the same guard at the top of `CPostEffects::Radiosity_shader` (`postfx_radiosity.cpp:107-119`) as defence for direct callers. Under `legacyFaithful` leave existing radiosity dispatch untouched to preserve lf parity.
2. Make the AO gate own only same-frame SSAO output:
   - Add `bool g_ssaoOutputFrameValid` in `postfx_ssao_overhaul.cpp`/`postfx_depth.cpp`; clear it at the start of `ColourFilter_switch` (before the SSAO dispatch in `postfx_colourfilter_switch.cpp:122-137`) or at the top of `DrawSSAO_Overhaul` after its early return; set it true only after the `aoOk` composite succeeds (`postfx_ssao_overhaul.cpp:579-582`).
   - Change `RadiositySSAOOutputRaster()` (`postfx_depth.cpp:151-157`) to return `g_ssaoOutputRaster` only when `g_ssaoOutputFrameValid` is true (and, if desired, only when not cutscene-gated); otherwise return NULL. `Radiosity_shader` already fails open to white/AO strength 0 when `RadiosityRasterToD3DTex` returns NULL (`postfx_radiosity.cpp:290-312`).
   - Optionally destroy/clear `g_ssaoOutputRaster` on cutscene entry or when `DrawSSAO_Overhaul` is skipped by the cutscene gate so no stale raster remains for any other consumer.
3. Receipts: `[RadOut] path=skip reason=cutscene` (first/change bounded); `[RadAOC]` should show `aoRas=0x0 c2.x=0.000` whenever radiosity runs without same-frame SSAO; gameplay `[RadOut] path=PS ...` and output unchanged.

**Risk:** turning radiosity off in cutscene changes cutscene look (removes additive glow / `addMax=0.137` lift). That is intentional for authored cutscenes and matches "preserve gameplay look" (gameplay path unchanged). If the project wants cutscene radiosity, run it with `aoStrength=0` and fixed passes instead; but gating off is the deterministic fix.

### P3 — Repair cutscene white-frame clip guard (latent whiteout; not primary flicker)

**Target files:** `src/render/postfx_receipts.cpp`, `src/render/postfx_colourfilter_modern.cpp`.

**Minimal edit shape:**
1. In `FxWhiteFrameDue()` (`postfx_receipts.cpp:453-470`), allow entry histogram sampling during cutscenes when the cutscene trim guard is active even if bloom passes are skipped: e.g. `needCutsceneTrim = config->colorFilterEnable && config->colorFilter == COLORFILTER_MODERN && !config->legacyFaithful && PostFxCutsceneActive();` include it in the `if(!needReceipt && !needClamp && !needCutsceneTrim) return false;` test. Keep the 8-frame cutscene cadence (`:468`) and no extra readback on non-due frames.
2. In `ColourFilter_Modern` (`postfx_colourfilter_modern.cpp:316-344`) keep smoothing but add hysteresis/deadband so enabling the trim cannot itself pulse exposure: only update target after 2 consecutive due samples with `p99>0.96 && clipPct>2.0`, and limit recovery/increase slew; log `[Tonemap] cutscene clip trim` only on target/trim change (bounded). `legacyFaithful` remains bypassed.
3. Receipts: `[Tonemap] cutscene clip trim` appears when clipping; `BloomInfo preP99/preClip` shows clipping is being reduced; no abrupt exposure toggles in `[Tonemap] VAL`/`BloomInfo exp`.

**Risk:** extra RT0 readback on due cutscene frames (already budgeted by design for WhiteFrame); avoid running the trim when `postfx_lf()`/non-Modern filter; verify gameplay `[WhiteFrame]`/WfStage behavior unchanged.

### P4 — Corona / sprite / world-depth permanent hardening (remove latent depth-off flash class)

**Target files:** `src/render/spriteFlushShield.cpp`, `src/render/spriteflush_state.cpp`, `src/render/spriteflush_consensus.cpp`, `src/core/main_scene.cpp`, optional `src/core/radar_hooks.cpp`, `src/render/shadowContract.cpp` (new state guard only; do not alter the read-only composite probe semantics).

**Minimal edit shapes:**
1. **Do not depend only on quiet-window repair.** In `spriteFlushShield.cpp`:
   - Extend `coronaSlot` detection (`:1151-1154`) to run when `hasBatch && !plWin && !corWin` including `cloudWin`, and classify a deferred corona atlas inside a cloud window as `coronaAtlas` so it gets additive/depth policy and a `[SfFlushCorona]` receipt even under `clouds=1`. Ensure cloud sky-authored batches remain `cloudWin` and keep their authored depth replay (`:1296-1297` excludes cloud depth-healed persistence).
   - Add a bounded failure escalation: when `spriteFlushAddTally` records `ok=0` (currently `:1308+`), log one unthrottled `[SfFlushFail]` line with class/where/caller/state/cutscene and force a safe fallback (skip or re-pin canonical) rather than silently continuing. Current live log has `fail=0` everywhere (`:2808..3645`), so this only arms on real regressions.
   - Keep `spriteFlushEntryDepthContract` at `0x70CF20` entry (`:1491`) for every world-sprite flush.
2. **Stop close replay from restoring a degenerate depth pair on world sprite paths.** In `spriteflush_state.cpp` (`spriteFlushShieldReplay`, `:463-646`; depth block `:522-539`):
   - For non-screen world sprite windows (corona/pointlight/cloud, identified by the open window kind or a flag passed from the flush hook), if the captured pair is `zen=0` or `zf=ALWAYS/NEVER`, call `ZState_ForceDepthTest`/`SpriteEnforceDepthContract` after replay (or rewrite the snapshot to canonical as the existing `s_spriteFlushDepthHealed` path does at `:505-519`). Keep `0x701FE9` HeatHaze screen-space behavior unchanged (that caller is intentionally depth-off during its own draw; enforce canonical only at its exit if needed).
   - This eliminates the structural "close restores 0/8 so next flush sees it again" loop described in `docs/reports/2d-light-plane-inventory.md:153`.
3. **Fix the last dirty-depth producers before CClouds**:
   - In `effectsForceAlphaBlock` (`main_scene.cpp:684-790`) when the repair path runs (not the deferred `g_inCoronasRender` path at `:706-712`), also pin the canonical depth pair (`ZState_ForceDepthTest`/`SpriteEnforceDepthContract`) so world effect boundaries hand both alpha and depth clean; keep `legacyFaithful` and defer semantics unchanged.
   - In `CClouds__Render_hygiene` (`main_scene.cpp:1105-1131`) ensure the existing `CloudShield` depth guard also has a source fix (entry contract before capture) so `[CloudShield]` stops seeing `zfunc=8 zen=0` (`:1066,1609,2377,3088,3519`). The existing guard already canonicalizes before the cloud body; this removes the repeated capture.
   - Fix `DrawRadarMaskSquare_V` (`src/core/radar_hooks.cpp:381-391`) to save/restore `ZTESTENABLE` and `ZWRITEENABLE` around its square mask span (it currently sets `ZTEST=FALSE`, `ZWRITE=TRUE`), and audit `0x701FE9`/`CMP2` (`shadowContract.cpp:1427-1431,2021-2041`) for post-call canonical depth restore when not under `legacyFaithful`. Do not change the read-only `CMP2` probe's no-write contract; add a separate post-draw state guard if needed.
4. **Keep all existing shields enabled** (`coronaBlendShield=1`, `spriteStateShield=1`, `spriteFlushShield=1`, `effectsAlphaBlock=1`, `coronaZtest=1`); do not disable them as a "fix". Under `legacyFaithful`, keep every existing `lf_win()` bypass and `postfx_lf()` path untouched.
5. Receipts: `CloudShield guard` count should fall to 0 in cutscene; quiet `SfFlushCorona` pre-state should become `zen=1 zf=4` or at minimum post `zen=1 zf=4 ok=1`; `SfFlushAddSum fail=0`; `CoronaDepthExit` 100 % OK with no `DRIFT`; no `[SfFlushFail]`; `FlushDraw3L` cross-layer mismatch count drops.

**Risk:** forcing canonical depth on CClouds sky cards can reject sky cards if applied to the cloud batch's own authored depth-off state (the existing comment at `spriteFlushShield.cpp:1296-1297` deliberately excludes `cloudWin` from depth-healed replay). Scope depth enforcement to the actual draw repair/close as described; validate cloud cards still render and `[FlushDraw]` cloud rows remain as before. `0x701FE9` HeatHaze must stay screen-space depth-off during its own draw.

### P5 — Conditional per-draw `pDirect`/cutscene-lighting probe (only if residual flashing survives P0–P2)

**Target files:** `src/entities/chars_ambient.cpp`, `src/render/vehicle_specular.cpp` / `pipeline_lights.cpp` (receipts only first).

- Do **not** re-introduce the removed `pDirect` colour raise (`cutscene-whiteout-lightfix.md` root cause). Instead, add a bounded per-call cutscene probe: per game tick log min/max/uniq of `pDirect->color`, flags and frame heading for PBR building/vehicle callbacks (and count flips) alongside `[PedFillPerf]`. Confirm whether the `PedDirect` 0.498/0.996 and frame-heading alternation (`:1350-1364`) actually reaches world/vehicle callbacks in the same frame, or whether it is only per-actor game lighting.
- If it is a world-level per-frame flip, freeze `pDirect` colour/heading for the duration of a cutscene **shot** (never raise above game value; save/restore in `chars_PedFillEnter/Leave`, gate non-lf) rather than trying to reprocess per entity. The existing `VehSun` 1-frame hold (`vehicle_specular.cpp:311-330`) stays; it currently reports only `used=live`, so no sun-flag drop is occurring.

### Explicit cutscene gate matrix after P0–P4

| Effect | Current state | Plan |
|---|---|---|
| Radiosity (`PS`/classic/VCS) | runs every cutscene frame | skip via `PostFxCutsceneActive()` (non-lf); AO gate same-frame-valid only |
| SSAO (`DrawSSAO`/`DrawSSAO_Overhaul`) | skipped by raw cutscene, **runs boundary frame** | debounced `PostFxCutsceneActive()`; invalidate AO frame flag |
| Bloom | skipped by raw cutscene, **runs boundary frame + creates mips** | debounced gate |
| IVGrade | skipped by raw cutscene, **runs boundary frame** | debounced gate |
| HeightFog | skipped by raw cutscene (double gate), **runs boundary frame** | debounced gate replaces both checks |
| GodRays / SunShafts / DOF | skipped by raw cutscene/config, **boundary attempt** | debounced gate; SunShafts stays off by config |
| MotionBlur / Velocity | skipped by raw cutscene, **boundary creates velocity tex** | debounced gate |
| CA / FilmGrain / FXAA | skipped by raw cutscene | debounced gate |
| SMAA spatial | runs in cutscene | **keep enabled** (AA) |
| SMAA temporal | skipped (velocity unavailable) | keep skipped; explicit `!PostFxCutsceneActive()` |
| Tonemap cutscene clamp | raw flag, **off boundary frame**; clip trim dead | debounced gate for `isCutscene`; fix white-frame sampling (P3) |
| Corona/point-light/sprite shields | always on, per-draw repairs | keep on; fix leak source (P4) |
| Shadows / InteriorSun / SunBasis | active, state repaired | leave semantics; no cutscene gate needed |
| `effectsEnable=0` | [Effects] master stack off; not postfx | no change |

---

## 5. Receipts, validation and acceptance criteria for the next run

### Build / static validation (next executor, not this read-only lane)
- No shader edits are proposed. For the implementation run:
  - `python tools/fast_build.py --check-shaders` → expect **113 shaders up-to-date / 0 failed** (if any HLSL edit is added, require **113 compiled / 0 failed**).
  - `python tools/fast_build.py` (or project-standard incremental) → exit 0, Release|Win32, deploy `E:\games\gtasa_skygfx_plus\skygfx.asi`; verify binary mtime/size.
  - `legacyFaithful=1` smoke run: no new gate changes lf bypass; old behavior/logs unchanged except cutscene detection helper not altering lf paths.
- Runtime log checks on the next intro run (`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`):
  - **Ambient (P0):** `grep "\[AmbFrozen\]"` no `drop`→`obs` pair oscillation in cutscene; `grep "\[PedAmbientSum\]"` every exterior cutscene window has `flips=0` and `uniqOut=1` (or only real shot/timecycle change); `grep "\[VehAmbient\]"` final values stable within ±0.02 between shot changes; new summary receipts show `holdDrops` > 0 if dips were suppressed.
  - **Boundary (P1):** `grep -E "DrawSSAO_Overhaul ENTER|fx_bloom_extract|DrawIVGrade:|DrawHeightFog:|MBOut|DrawGodRays"` shows no execution between `cut=0` and `cutscene=1` resume; `[PostFX-Gate]` shows hold spanning the gap; `BloomInfo` all cutscene lines `passRuns=0`; `[WhiteFrame]`/`[WfStage]` no boundary spike; no `bloom_mip created` or `InitSSAOResources` lines mid-cutscene.
  - **Radiosity (P2):** no `[PostFX] Radiosity`/`[RadOut] path=PS` lines while cutscene active; `[RadOut] path=skip reason=cutscene` present (bounded); `[RadAOC]` never `c2.x=0.500 aoRas=1920x1080` in cutscene; gameplay `[RadOut]` unchanged.
  - **Corona/sprite (P4):** `grep -c "CloudShield.*captured dev zfunc=8 zen=0"` → 0; `[SfFlushCorona]` pre/post canonical (`pre ... zen=1 zf=4` or post `zen=1 zf=4 ok=1`); `SfFlushAddSum fail=0`; every `CoronaDepthExit` `OK`, no `DRIFT`; no `[SfFlushFail]`; `CoronaBlend` additive on every corona body.
  - **Tonemap (P3):** `[Tonemap] cutscene clip trim` appears only when clipping and never toggles between consecutive due samples; `[Tonemap] VAL exp`/`BloomInfo exp/sceneExp` stable across cutscene.
  - **Errors/state:** zero `CRASHED`/`FAULT`; `[HANG]` unchanged (the live log's final `[HANG] suppressed reason=focus` at 04:00:41 is unrelated focus-watchdog noise).

### Acceptance criteria (next run)
1. **Visual:** no visible whole-scene/vehicle/ped brightness pulsing ("flashing") during either `prolog1` or `prolog3`; no one-frame white/fog/bloom/grade flash at the `prolog1`→`prolog3` cutscene transition; no 2D light planes through buildings; no mid-cutscene resource hitch/pop.
2. **Ambient determinism:** exterior cutscene `[PedAmbientSum]` has **`flips=0`** and **`uniqOut=1`** in every 2 s window where the shot/timecycle is stable; `[AmbFrozen]` has no `drop`/`obs` alternation; `[VehAmbient]` alternation is gone.
3. **Postfx gate determinism:** all cutscene-gated effects remain skipped for the full cutscene including boundaries; only spatial SMAA and (with P3) cutscene exposure clamp run; no `Bloom`/`SSAO`/`IVGrade`/`HeightFog`/`GodRays`/`Radiosity` execution lines while `cutscene=1` or during the measured inter-cutscene gap.
4. **Corona/sprite/shadow stability:** all existing `CoronaDepthExit`/`SfFlushCorona`/`SfFlushAddSum` receipts `OK`/`ok=1`/`fail=0`; `CloudShield` dirty-depth capture count 0; no `CoronaDepth DRIFT`; shadow `bld_shadow`/`LegacySync` balance unchanged.
5. **Gameplay parity:** after cutscene ends, effects re-enable cleanly; gameplay ambient/radiosity/bloom/SSAO/IVGrade outputs match baseline (same configs, logs, screenshots); no change with `legacyFaithful=1` beyond existing behavior.
6. **Stability/repeatability:** run the intro twice; both runs satisfy 1–5; no crash/hang/new `ERROR`/`WARN`; `--check-shaders` 113/0.

---

## 6. Risks and rollback notes

- **P0 ambient hold:** might delay intentional cutscene fades by up to hold time; rollback is the hold constant (`kCutsceneAmbDipHoldMs`), gameplay branch untouched. Do not lower `pbrAmbientFloor` or alter VanillaGuard to mask flips (prior `cj-flicker-ambient-state-audit.md:109` warns against changing the floor/latch for the interior incident).
- **P1 gate hold:** 750 ms cutscene detection delay after a true cutscene end; tune to measured `[PostFX-Gate]` gap. If gameplay effects visibly pop in, reduce to the smallest hold that spans the `cut=0` interval (observed ≥0.39 s here) and confirm no boundary pass executes. Keep menu/pause checks separate.
- **P2 radiosity off:** cutscene loses additive glow; if that is visually required, instead run radiosity with `aoStrength=0` and fixed parameters (never stale AO). Gameplay path unchanged.
- **P3 trim:** enabling clip trim can introduce exposure breathing if histogram flickers; use deadband/hysteresis and verify `[Tonemap]` stability.
- **P4 depth/sprite contracts:** do not force depth test on cloud sky cards' authored ZTEST=off draw; enforce canonical depth at world-sprite exits/boundaries and for deferred corona batches, keep `0x701FE9` screen-space semantics. Validate cloud cards and HeatHaze visually as well as via receipts.
- **P5 pDirect:** do not raise pDirect colour (whiteout regression). Only freeze if per-draw probe proves world/vehicle callbacks see per-frame oscillation.

---

## 7. Key source locations appendix

- Ambient: `pipeline_ambient.cpp:289,332-338,340-411,443-474,476-486,598-733,783-817`; `chars_ambient.cpp:56-78,250-307,470-555,640-759`; `vehicle_specular.cpp:253-399`.
- Cutscene/postfx gates: `postfx_state.cpp:90-92`; `postfx_atmos.cpp:115-131,456-469`; `postfx_ssao_overhaul.cpp:49-65,133-181,506-545,579-582`; `postfx_ssao.cpp:44-185,357-368`; `postfx_fx_post.cpp:71-82,114-115,176-182,211-224,249-264`; `postfx_fx_passes.cpp:497-503,583-591`; `postfx_ivgrade_draw.cpp:203-238,267-268`; `postfx_temporal.cpp:551-602,881-910`; `postfx_smaa_pass.cpp:93-166,664-666,834-865`; `postfx_smaa_init.cpp:45-58,128-228`; `postfx_colourfilter_switch.cpp:122-137,327-342,474-534`.
- Tonemap/white guard: `postfx_colourfilter_modern.cpp:195-197,235,303-344,345-357,365-403,510-511`; `postfx_receipts.cpp:453-470`; `postfx_wfreceipt.cpp:269-332`.
- Radiosity: `postfx_radiosity_body.cpp:24-102,249-271,281-333,429-447,495-524`; `postfx_radiosity.cpp:107-119,290-333,335-341,460-494`; `postfx_depth.cpp:151-157`; hooks `main.cpp:727-728`.
- Corona/sprite/depth: `corona_window.cpp:150-225,419-507,559-715`; `coronaShield.cpp:356-449`; `corona_draw.cpp:236-417,801-895`; `corona_state.cpp:155-256`; `spriteflush_state.cpp:84-236,318-407,463-646`; `spriteflush_consensus.cpp:42-66,171-258,599-683`; `spriteFlushShield.cpp:78-90,1107-1315,1480-1530`; `main_scene.cpp:684-790,792-836,1105-1131`; `radar_hooks.cpp:381-391`; `shadowContract.cpp:1427-1431,2021-2041`.
- Shadow/sun: `bld_shadow.cpp:69-87,109-157,170-222`; `shadowContract.cpp:2677-2978,2983-3001,3391`; `interior_shadows.cpp:252-259,377-417,419-541`; `main_scene.cpp:421-444`.
- Prior reports: `docs/reports/flashing-lights-postfx-analysis.md`; `sprite-flush-depth-fix.md`; `2d-light-plane-inventory.md`; `corona-draw-pointlight-fix.md`; `corona-master.md`; `cutscene-whiteout-lightfix.md`; `airport-cutscene-flicker.md`; `cutscene-vehicle-flicker-fix.md`; `cutscene-light-residuals.md`; `ped-interior-flicker-analysis.md`; `visual-issues-02h14.md`; `whiteout-timeline.md`; `tenpenny-cutscene-audit.md`.

Fix type: analysis+plan | Duration: 2026-12-26 04:00:00-04:06:00 UTC | Files: docs/reports/intro-flash-render-state-plan.md
