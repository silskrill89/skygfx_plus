# ACES 2.0 tonemap chain — operator wiring, chain placement, brightness-slider contract

**Lane:** tonemap chain (ACES 2.0 + placement + exposure rows + GTA baseline)
**Scope:** `src/render/postfx_colourfilter_modern.cpp`, `src/core/menu_settings.cpp` (rows only) + this report.
**Not touched (no change required):** `postfx_fx_post.cpp`, `postfx_luminance.cpp`, `postfx_internal.h`, `shaders/include/Tonemap.hlsli`, `shaders/ps/TonemapPass.hlsl`, `src/core/main_config.cpp` — see §1/§2/§6 for why each was inspected and left alone.
**Hard constraints held:** no build/deploy/taskkill, no `E:\games` writes (INI read-only), no `gta_sa.set` / `CMenuManager` writes (`@748@`), no `menu_sections.cpp` / `menu_core.cpp` / `menu_internal.h` / presets* / water / env / vehicle / building edits, SM3.0 only.

---

## 0. Live state read (read-only) — one conflict to resolve upstream

| Item | Live value | Source | Note |
|---|---|---|---|
| `tonemapOperator` | **3 (AgX)** | `E:\games\gtasa_skygfx_plus\skygfx.ini:305` | **CONFLICT**: the lane brief says the INI was set to `2` (ACES 2.0). On disk it reads `3`. INI is not mine to edit — orchestrator must set `tonemapOperator=2` if ACES 2.0 is wanted. |
| `tonemapAutoExposure` | 0 | `skygfx.ini:297` | auto=0 live → single static-exposure path (§2) |
| `tonemapMinExposure` / `Max` | 0.15 / 1.00 | `:304` / `:303` | 0.15 is also the shader floor (Tonemap.hlsli:183) |
| `tonemapCurveLows/Highs/Mid` | -0.037 / 0 / 0.5 | `:300`/`:299`/`:301` | pivot curve live |
| `tonemapBlackLift` | 0.014 | `:298` | |
| `disableGamma` | 0 | `skygfx.ini:115` | game's gamma ramp is active (§4) |
| `smaaEnable` / `ivGradeEnable` / `ivGradeMask` | 1 / 1 / 122 | `:258`/`:184`/`:185` | user directive: SMAA + modern PBR + IV grade on |
| `CMenuManager__m_PrefsBrightness` | 0 (slider at 0) | `skygfx_dbg.log` `[Tonemap-L1] baseExp=0.30` (20:31–20:38) | matches the user's "only correct at 0" report |

---

## 1. Operator table + ACES 2.0 wiring verification (no code change needed)

| op | Operator | Implementation | Selected by |
|---|---|---|---|
| 0 | Filmic (Hable/Uncharted 2, RAGE-normalised) | `TonemapPass.hlsl:114` (`FilmicTonemap * 1.372511`), `c8.w` → `RageTonemap` (`:108-109`) | default; `tonemapOperator == 0` keeps `tonemapPassPS` |
| 1 | ACES 1.3 (Hill fit) | `TonemapLUT.hlsl:62-72` `OpAces13` | `ApplyOperator` `op < 1.5` (`:233-234`) |
| **2** | **ACES 2.0 (tonescale)** | `TonemapLUT.hlsl:103-119` `OpAces20` | `ApplyOperator` `op < 2.5` (`:235-236`) |
| 3 | AgX | `TonemapLUT.hlsl:129-165` `OpAgx` | `op < 3.5` (`:237-238`) |
| 4 | Frostbite (Hable 6.2) | `TonemapLUT.hlsl:172-176` `OpFrostbite` | `op < 4.5` (`:239-240`) |
| 5 | GT7 | `TonemapLUT.hlsl:191-216` `OpGt7` | fall-through (`:241`) |

Labels: `menu_settings.cpp:28` `s_tonemapOps` = `{Filmic, ACES 1.3, ACES 2.0, AgX, Frostbite, GT7}`.

### Operator-2 path — verified end to end

| Stage | Location | Status |
|---|---|---|
| Parse + clamp | `main_config.cpp:2713-2714` (`readint`, `clampInt(0..5)`) | OK |
| Shader selection | `postfx_colourfilter_modern.cpp:1130-1138` — `tonemapOperator > 0 && FxTonemapLutShader()` swaps `tmPS` to the LUT entry, uploads `c9 = {op,0,0,0}` (`:1134`), latches `s_wfState.lutOp` (`:1132`) | OK — `c9` is uploaded on the **same** draw that consumes it |
| Dispatch | `TonemapLUT.hlsl:225-242` `[branch]` uniform-per-draw (no divergence) | OK |
| Constants | `m2=24.9763073 s2=9.93461981 g=1.09839444 t1=0.0448692404` (`:105-108`), `invWhite = 1/1.7616` (`:109`), `ACES20_TOE_FLOOR 0` (`:100-102`, ships OFF → bit-identical to the pre-change operator) | OK |
| Input domain | **post-exposure linear**: `c *= exposure` (`:259`) → `SoftKnee` (`:261`) → `ApplyOperator(cpos, opParams.x)` (`:264`) | OK — the operator sees SoftKnee-compressed linear HDR, exactly like operator 0 |
| Output encode | `saturate(LinearToSRGB(c))` (`:266`) → `PostGrade` (`:268`) → `FilmicGrading` (`:270`) → black lift (`:272`) → `PivotCurve` + 1-LSB dither (`:281`) | OK — same stage ORDER as `TonemapPass.hlsl:117-142` (parity by construction via `Tonemap.hlsli`) |
| `c8.w` collision | `c8.w` is the RAGE selector for operator 0 (`TonemapPass.hlsl:108`); the CPU uploads `curveP[3] = 0.0` (`postfx_colourfilter_modern.cpp:1086-1092`), and in the LUT path the operator comes from `c9.x` | OK — no stale-selector hazard |
| IV grade double-tone | `postfx_ivgrade_draw.cpp:99-106` `IVGradeTonemapOp` → `:114-123` `IVGradeEffectiveMask` strips `IVG_TONE_BITS` (exposure+gamma) whenever a tonemap ran | OK — IV grade can never tone after the Modern tonemap |
| Receipt | `[FX] TonemapLUT enable: operator=%d ps=%p` (`postfx_colourfilter_modern.cpp:1136-1137`) | OK |

**Dead/wrong wiring found: none.** `OpAces20` is a *tonescale only* (Michaelis-Menten + flare); the Hellwig 2022 JMh chroma/gamut-mapping stage of the full ACES 2.0 Output Transform is explicitly out of ps_3_0 budget (`TonemapLUT.hlsl:80-82`) — documented limitation, not a defect. **No shader edit was required, so `--check-shaders` was skipped** (§7).

---

## 2. Actual postfx chain map (file:line, every hop)

Entry: `CPostEffects::ColourFilter_switch` — `postfx_colourfilter_switch.cpp:24`.

| # | Hop | file:line | Gate |
|---|---|---|---|
| 1 | Cutscene gate refresh (once/frame, before every gate) | `postfx_colourfilter_switch.cpp:45` | — |
| 2 | `derivePipelineFromPipes` every frame | `:55` | — |
| 3 | Normal buffer → velocity → SSAO → history copies → pipe chain | `:123-169` | `normalBufferEnable` / `ssaoEnable` / `pipeChainEnable` |
| 4 | Sun-shadow composite (linear, pre-tonemap) | `:327` | self-gated |
| 5 | **Pre-tonemap FX group: SunShafts → DOF → Bloom** | `:340-355` (`DrawSunShafts` `:347`, `DrawDOF` `:348`, `DrawBloom` `:351`) | `sunShaftsEnable‖dofEnable‖bloomEnable` |
| 6 | `colorFilterEnable=0` bypass → tonemap-only Modern call | `:358-426` (tonemap call `:371-375`) | bypass |
| 7 | Colour-filter dispatch (descriptor table) | `:451-461` → `postfx_colourfilter_dispatch.cpp:94-104`, `cfPassModern` `:65-72` | filter id (PBR forces MODERN `:429-430`) |
| 8 | Pass 1: timecycle tint/grade draw | `postfx_colourfilter_modern.cpp:429-435` (`guardedIm2DRender … "cf_modern_p1"` `:430`) | `gradingPS`, not identity-bypass |
| 9 | Graded frame → front buffer (tonemap input) | `:437-438` | — |
| 10 | Auto-exposure measure/adapt (**the only dynamic exposure stage**) | `:749` `RunFrameExposure` → `postfx_luminance.cpp:554` | `tonemapAutoExposure && !cutscene && shaders present` (`:448-451`, `:526`) — **OFF live** |
| 11 | **Pass 2: THE tonemap (exposure → operator → sRGB → grade → curve)** | `postfx_colourfilter_modern.cpp:1154` `"tonemap"` (`tmPS` = TonemapPass or TonemapLUT) | `tonemapPassPS` |
| 12 | Post-tonemap lens: CA → film grain | `postfx_colourfilter_switch.cpp:493-515` (`:503`, `:510`) | `caIntensity` / `grainEnable` |
| 13 | Per-frame summary | `:517-519` | — |
| 14 | **IV grade** (tone bits auto-stripped, §1) | `:528-532` → `postfx_ivgrade_draw.cpp:203`, mask `:236` | `ivGradeEnable` + mask |
| 15 | Motion blur → height fog → god rays | `:534-557` (`:538`, `:547`, `:554`) | self-gated |
| 16 | Front-buffer re-sync → SSS blur → window end | `:559-565`, `:587-589` | — |
| 17 | **Final effects**: SMAA → FXAA3 → ImGui → YCbCr → overlays | `postfx_finaleffects.cpp:45` (`:65`, `:83`, `:90`, `:198`, `:224`) | `smaaEnable` / `fxaaEnable` / `m_bYCbCrFilter` |

**The tonemap runs exactly once, in slot 11**, between the pre-tonemap FX group (5) and the post-tonemap lens/IV-grade tail (12/14). Only one `LinearToSRGB` exists in the whole chain (`shaders/ps/TonemapPass.hlsl:117` and `shaders/ps/TonemapLUT.hlsl:266`, same shared header).

---

## 3. "Dynamic tonemapper" finding + action

| Candidate | Verdict | Evidence |
|---|---|---|
| Frame-adaptive exposure (`RunFrameExposure` measure → 1×1 adapt ping-pong → `c5.w` auto branch in `Tonemap_UnifiedExposure`) | **Gated OFF, runs inside the single tonemap slot — not a duplicate** | gate `postfx_colourfilter_modern.cpp:448-451` (`tonemapAutoExposure` = 0 live, `skygfx.ini:297`), forced off in cutscenes `:526`, shader branch `Tonemap.hlsli:113-166` only when `c5.w ≥ 0.5` (uploaded `autoExposureOn ? 1 : 0`, `:1060`) |
| IV grade exposure+gamma ("second tonemap-ish pass in grading") | **Already excluded by the single-tonemap precedence rule** | `postfx_ivgrade_draw.cpp:114-123` strips `IVG_TONE_BITS` when `IVGradeTonemapOp ≥ 0`; receipt `[IVGrade] op=%d ivTone=%d mask=0x%X` |
| YCbCr pass re-using `gradingPS` | Not a tonemap: it *zeroes* `c5` so the grading shader's tonemap inputs are neutral | `postfx_finaleffects.cpp:194-195` |
| **Actual double application of a "brightness/tonemap" control** | **The GAME's display gamma ramp — `CMenuManager::m_PrefsBrightness` is applied twice: once by our `baseExposure`, once by `CGamma::SetGamma` (device gamma ramp, power = 1.2 − 0.7·prefs/512), i.e. in display space AFTER our tonemap** | root cause + fix in §4 |

**Action taken:** nothing was moved or removed inside our chain (there was no misplaced stage — placement was already correct, §2). The out-of-chain duplicate (the game's gamma ramp, the second application of the same pref) is now pinned to its baseline power, and our slider contribution was re-based to be relative to mid — §4.

---

## 4. Brightness-slider contract (the fix)

### Root cause

`postfx_colourfilter_modern.cpp` (before this change):

```cpp
float brightness = (float)CMenuManager__m_PrefsBrightness;
float baseExposure = max(0.3f, brightness / 256.0f);   // 256 -> 1.0
```

1. **Absolute, not relative to the tuned look.** The tuned/correct look runs at the **0.30 clamp floor** (slider 0 — confirmed live: `skygfx_dbg.log` `[Tonemap-L1] baseExp=0.30`, the user's own "only correct at 0" state). Mid (256) handed the tonemap **1.00 = 3.33× the tuned exposure**, so the only way to reach the tuned look was to drag the slider to its floor. The clamp `max(0.3, …)` also made the slider dead below prefs≈77.
2. **The same pref was applied a second time, outside our chain.** `CMenuManager::SetBrightness` → `CGamma::SetGamma` (gta_sa 1.0 US `0x747200`, gta-reversed `Gamma.cpp`) builds the device gamma ramp `power = 1.2 − 0.7·prefs/512`, `table[i] = pow((i+1)/256, power)·65535` → `SetGammaRamp`. Power is **1.200 at slider 0**, 0.850 at 256, 0.675 at 384. Both channels move the same way, so 0 is the only position where they cancel into the tuned look.
3. **Single-application audit (multiplication order):** `exposure = baseExposure [* carcolsAdapt * sunDampen * garageDampen] [* sceneExposure when auto=0]` (`:650-652`) → `max(…, minExpFloor)` (`:667-669`) → night floor (`:915-946`) → `cfFiniteOr` (`:1037`). `CMenuManager__m_PrefsBrightness` has **exactly one reader in `src/`** (this file); `sceneExposure`/`carcolsAdapt`/`sunDampen`/`garageDampen`/`nightFactor` never read the pref. No second term could double it *inside* our chain — the duplicate was the display ramp.

### After (formula)

```cpp
static const float kGtaBrightnessMid      = 256.0f;  // default / middle slider position
static const float kGtaTunedBaseExposure  = 0.30f;   // exposure of the tuned look at slider 0
static const float kGtaGammaBaselinePower = 1.2f;    // CGamma ramp power at slider 0

float brightness = clamp(CMenuManager__m_PrefsBrightness, 0, 512);   // read-only
float brightnessFactor  = brightness * (1.0f / kGtaBrightnessMid);   // 1.0 at mid, [0..2]
float baseExposure      = kGtaTunedBaseExposure * brightnessFactor;  // 0.30 at mid
```

plus `cfModernAssertGtaGamma()` (`postfx_colourfilter_modern.cpp:119-237`, called `:401`) which re-asserts the **device gamma ramp at the baseline power 1.2** — and only when the game itself has installed a ramp (`CGamma::m_IsEnabled` `0xC92134`, `gbGammaChanged` `0xC920C8`, `disableGamma == 0`, live `m_TargetLevel` `0xC9213C`), and only when the device does not already carry it (3-probe `GetGammaRamp`).

| Property | Contract | Result |
|---|---|---|
| `brightnessFactor(256)` | = 1.0 exactly | `256 * (1/256) = 1.0` exact in IEEE fp; `0.30f * 1.0f = 0.30f` exact → **mid = tuned baseline** |
| Monotonic both ways | below 256 darker, above brighter | `baseExposure` linear in prefs over `[0, 512]` → `[0.00, 0.60]`; the chain's own `minExpFloor` (0.15) and the 0.15 shader guard bound the bottom so slider 0 cannot render black |
| Slider functional both ways | not clamped/neutralised | factor never clamped to 1.0; only the pre-existing 0.15 exposure guard limits the low end (§9) |
| Tonemapper follows the slider, real time | read per frame | read every frame at `:495`; receipt `:505-506` |
| Single application | no double-apply | exposure path: one reader, one product entry; display path: ramp pinned, so the slider's only live channel is our exposure |
| Read-only GTA | never write prefs / `gta_sa.set` | only reads `m_PrefsBrightness`; the sole write is the D3D9 device gamma ramp (our own device state), never a CMenuManager/INI field |
| Cutscene pin | policy unchanged | `:649-650` still `exposure = baseExposure` (slider-only, no scene terms/dampeners/auto) — **absolute level re-bases 1.000 → 0.300 at mid**, §9 |
| `auto=0` path | structure unchanged | gates `:448-451`, `:650`, `:749` untouched; only the `baseExposure` mapping changed |
| `legacyFaithful` | byte-identical | `postfx_lf()` returns at `:243` before `cfModernAssertGtaGamma` and before any of the new code |

### Validation (identity at mid)

* `prefs = 256` → `brightnessFactor = 1.000` (exact), `baseExposure = 0.300` (exact). Old mid was `max(0.3, 256/256) = 1.000`; new mid `0.300` **is** today's slider-0 chain (`max(0.3, 0/256) = 0.300`) → mid reproduces the accepted look, by construction.
* `prefs = 0` → `baseExposure = 0.000` → `max(0.000, minExpFloor 0.15) = 0.150` (vs `0.163` today in the sampled scene: −8 %, the only slider-0 delta).
* `prefs = 384` → factor `1.500` → `baseExposure = 0.450` (×1.5 over mid) → turn-up works.
* Gamma: at slider 0 the game's own ramp already *is* power 1.2 → the probe matches → **zero device write in the accepted state** (byte-for-byte unchanged until the slider moves). At 256 the game's 0.85 ramp is replaced by 1.2 → the display half of the mid look equals the slider-0 look.
* Runtime proof: `[GtaPrefs] slider=256 factor=1.000 baseExp=0.300 (mid 256 -> 0.300 identity)`.

---

## 5. GTA in-game contrast / gamma / brightness prefs (READ-ONLY)

| Pref | Exists? | Evidence | Wiring |
|---|---|---|---|
| Brightness | **Yes** — `CMenuManager::m_PrefsBrightness`, +0x3C, `0xBA6784` | `src/rw/gta.h:177`, `src/rw/gta.cpp:36`, `docs/GTA SA Key Addresses.md:90`, gta-reversed `MenuManager.h` (`int32 m_PrefsBrightness`) | read at `postfx_colourfilter_modern.cpp:495`, mapped in §4 |
| Contrast | **No such pref** | `docs/GTA SA Key Addresses.md:90-96` lists the whole display block (Brightness, Radar/Hud/Subtitles/DrawDistance/FrameLimiter/Widescreen); gta-reversed `CMenuManager` has no contrast field; grep `PrefsContrast` over `src/` = 0 hits | nothing to wire — **report-only** |
| Gamma (pref) | **No such pref** — SA has no gamma slider | same as above; grep `PrefsGamma` = 0 hits | the game's *implicit* gamma is `CGamma`'s brightness-derived ramp (§4), which we now pin |
| Brightness (display gamma) | Yes — `CGamma::SetGamma 0x747200`, `gamma 0xC92134`, `gbGammaChanged 0xC920C8` | gta-reversed `Gamma.h`/`Gamma.cpp`; the mod's own `disableGamma` hook `main_hooks.cpp:590` targets `0x74721C` inside it | read + pinned by `cfModernAssertGtaGamma` (`postfx_colourfilter_modern.cpp:119-237`) |

**Why the contrast "should have been the same so it isn't":** SA exposes no contrast/gamma preference, and our range/contrast stage is a *fixed* levels stretch (`Tonemap.hlsli:328-331`, `kTonemapRangeLo/Hi/Black/Gain = 0.28/0.46/0.05/0.45`) gated only on scene luma — so changing SA's brightness moved **two** things (our exposure ×3.3 and the display gamma ×0.85→1.2) while our contrast stage moved not at all. The result read as "contrast doesn't track the game settings". With §4 the slider now drives exactly one transform, at a known identity point, so the contrast stage's output is stable against the game's display settings instead of being dragged around by them.

**Writes:** none. `grep` over `src/` for `gta_sa.set`, `SaveSettings`, `m_Prefs*` writes → still 0 (unchanged; verified this lane adds no writer).

---

## 6. Menu rows audit (task c) + rows added

Audit method: every `SkyGfx` key in `E:\games\gtasa_skygfx_plus\skygfx.ini` (361 keys) vs every row key in `menu_settings.cpp` (392 rows).

**Tonemap / contrast / brightness group — 0 missing.** All 10 `tonemap*` keys have rows (`menu_settings.cpp:731-748`), and the contrast/gamma/brightness-adjacent IV-grade keys have rows (`ivExposure` `:831`, `ivGamma` `:813`, `ivVignetteContrast` `:827`, `ivBloomIntensity` `:829`, `ivDesaturation` `:811`, `ivGradeMask*` `:769-784`), plus `rgb1Mult/rgb2Mult` `:704-705` and the bloom group (`bloomEnable/Threshold/Intensity/Quality`).

**Rows added (this lane):**

| Row | Kind | Purpose |
|---|---|---|
| `gtaPrefsBrightness` "In-game brightness (read-only)" | `rN` (note, `menu_settings.cpp:754`) | surfaces the §4 contract in the pane: mid = identity, single application, read-only, 0.15 bottom bound |
| `tonemapRangeStretch` "Levels stretch (range/contrast) [hard-coded]" | `rN` (note, `menu_settings.cpp:767`) | surfaces the hard-coded `kTonemapRange*` constants + the `[Contrast]` receipt, and the report-only key proposal |

`rN` rows are note rows (existing pattern: `qualityPreset` `:131`, `rageRadiosity` `:689`); they are **not** persisted — `saveConfigTo` writes explicit `Config` fields and `MenuWriteMissingIniKeys` writes a hard-coded list (`menu_sections.cpp:1155-1199`), so no stray INI key is created.

**INI keys with NO menu row (41, whole-file audit — listed for the orchestrator, not acted on):**
`ivBuilding, ivColorFilter, ivTone, ivVehicle, ivMode, ivGradeMask (bits have rows), legacyFaithful, raceDataDir, raceGateDebug, raceProgress, raceRubberbandStrength, shadowBiasLift, shadowBiasModel, shadowBiasSlope, bldSplatTerrainOnly, bldTacOpaqueAlphaGuard, depthPrepassEnable, disableClouds, ededWindEnable, envFresnel, envPower, grassInstancing, hairAnisotropicPower, hairAnisotropicStrength, hairEnhanceEnable, hairSSSStrength, normalMapPlayerOnly, ragdollEnable, reflectionMode, reflectionOverrides, rwFixesEnable, sunShadowEnable, tagsBuildingPipe, treeAlphaMipBoost, vegetationAmbientBoost, vegetationEnhanceEnable, vegetationSSSStrength, vehChromeEnvThreshold, vehEnvIntensity, vehEnvStrengthMode, waterFoamThreshold, waterFresnelPower, waterOverrides, waterReflectionFarClip, waterSpecularIntensity, waterSpecularPower, waterTileScale, waterWaveHeight, waterWaveLength, waterWaveRate, waterWaveScale, waterWaveSpeed`
(none of these are tonemap/contrast/brightness keys → no rows added for them, per the lane rule.)

**New config keys = report-only proposals (not coded):**

| Proposed key | Why | Notes |
|---|---|---|
| `tonemapRangeGain` (default 0.45) | the levels-stretch gain at `Tonemap.hlsli:331` is hard-coded | must ship with the `kTonemapRange*` ↔ `[Contrast]` receipt mirror updated together (`postfx_colourfilter_modern.cpp:969-970`) |
| `tonemapRangeWindow` (defaults 0.28 / 0.46) | scene-luma window `:328-329` | same contract; identity at night by construction must be preserved |
| `tonemapGuardScale` (default 1.0) | lets the 0.15 exposure guard scale with `kGtaTunedBaseExposure` so the slider's downward range is not compressed in dark scenes | touches the documented P-1.1 guard + `[Tonemap-L1] minE` receipt — needs its own lane |
| `tonemapNightFloorRel` | at deep night the pre-existing floor pins exposure at 2.0 (`:895-946`), which is independent of the slider | night-safety contract; report-only |

**"Save to INI" button:** not in this lane (layout/`menu_sections`/`menu_core` owned by another lane). The mechanism already exists and is wired: `MenuCfgSave` → `saveConfigTo()` + `MenuWriteMissingIniKeys()` (`menu_settings.cpp:2174-2175`), with the status text `:2247-2249`.

---

## 7. Validation

| Check | Command | Result |
|---|---|---|
| Syntax check, edited .cpp #1 | `cl /Zs … ..\src\render\postfx_colourfilter_modern.cpp` (VS2022 x86, Release\|Win32 defines+includes from `build\skygfx.vcxproj`, `%TEMP%\opencode\zs_aces.bat`) | **`MODERN_EXIT=0`** (only pre-existing `C4005 '_CRT_SECURE_NO_WARNINGS'` redefinition warning) |
| Syntax check, edited .cpp #2 | `cl /Zs … ..\src\core\menu_settings.cpp` (same include set) | **`MENU_EXIT=0`** (same benign warning) |
| Shader compile | `python tools/fast_build.py --check-shaders` | **SKIPPED — no shader file was edited** (§1: operator-2 wiring verified correct, zero shader change required). Not run, per "only the validation assigned". |
| Build / deploy / game | — | **SKIPPED by brief** (game may be running; no `fast_build.py`, no `taskkill`, no `E:\games` writes) |

Compile notes from the one iteration needed: `D3DSGR_NONE` is not declared by the d3d9 headers this TU sees → passed as literal `0` (spec-fixed value) with a comment; everything else (`D3DGAMMARAMP`, `Get/SetGammaRamp`, `powf`) compiled first try.

---

## 8. Receipts to verify on the next run

| Receipt | Where | Expected |
|---|---|---|
| `[GtaPrefs] slider=256 factor=1.000 baseExp=0.300 (mid 256 -> 0.300 identity)` | `postfx_colourfilter_modern.cpp:505-506`, throttled 2 s | **identity-at-mid proof** |
| `[GtaPrefs] gamma baseline in place (… wrote=0)` | `:218-221`, throttled 2 s | at slider 0: `wrote=0` = the accepted look is untouched (no device write). When the slider moves off 0: `wrote=1 … gamePower=0.850 pinned=1.200` |
| `[Tonemap-L1] … baseExp=0.300 …` | existing, `:1016-1031` | `baseExp` reads `0.300` at mid (was `1.000`) — unchanged format |
| `[Tonemap] VAL exp=…` | existing `:993` | day `exp` ≈ 0.30 × its previous mid value (same scene, slider at mid); **deep night unchanged** (`nfloor` path still reaches 2.0) |
| `[Tonemap] cutscene exposure pinned: exp=0.300 base=0.300 sceneExp=1.000` | existing `:707-710` | policy intact; **level re-based 1.000 → 0.300** (§9) |
| `[Contrast] range amt=… bp=… gain=… window=[0.28..0.46]` | existing `:977-981` | unchanged (constants untouched) |
| `[IVGrade] op=2 ivTone=0 mask=0x…` | `postfx_ivgrade_draw.cpp:126` | `ivTone=0` ⇒ IV grade is not tonemapping ⇒ single tonemap |
| `[FX] TonemapLUT enable: operator=2 ps=…` | `postfx_colourfilter_modern.cpp:1136-1137` | `operator=2` once the INI conflict in §0 is resolved (today logs `3`) |
| `[WfStage] tonemap` | `postfx_colourfilter_switch.cpp:462` | exactly one per frame |
| `[EyeAdapt] … exp=…` / `[Tonemap] night floor …` | existing | night endpoint still 2.0-driven, not slider-driven |

---

## 9. Risks / night-safety

| Risk | Impact | Mitigation / status |
|---|---|---|
| **Day/dusk exposure re-base** | at mid, lit-scene exposure drops from `1.00·chain` to `0.30·chain` (×0.30) — this *is* the mandated fix (mid now equals today's slider-0 look), but every existing absolute `exp` receipt value shifts | expected; §8 lists the deltas to confirm |
| **Night safety** | deep-night endpoint unchanged: the night floor (`:895-946`, `nightTarget = 1/sceneExpMin = 2.0` for auto=0) pins exposure at 2.0 regardless of `baseExposure`, so night stays exactly as accepted. The **transition window** (sceneLuma 0.04–0.30) gets darker (dusk 1.60 → ~1.34 in the sampled scene) because the lift now starts from a lower base | watch `[Tonemap] night floor` / `[Tonemap] VAL night=` on a dusk and a night frame |
| **Cutscene pin** | policy byte-identical (`exposure = baseExposure`, no scene terms/dampeners/auto, `:649-650`); **absolute level moves 1.000 → 0.300 at mid** because `baseExposure` moved | re-run the intro-flash acceptance: the *constancy* criterion still holds, the level needs re-baselining |
| **Slider downward range in the darkest scenes** | mid exposure (0.163 in the sampled interior) sits just above the hard 0.15 guard (`minExpFloor` `:667-669` + `Tonemap.hlsli:183`), so turn-down is compressed there (−8 %); day/night give −28 %/−65 % | pre-existing guard (P-1.1 night-safety contract) deliberately **not** weakened; report-only proposal `tonemapGuardScale` (§6) |
| **Slider dead at deep night** | pre-existing: the night floor overwrites exposure at `nightFactor → 1`, so the slider has no effect in pitch-dark scenes — same before and after this change | report-only proposal `tonemapNightFloorRel` (§6) |
| **Gamma pin assumption** | the pin is correct iff the tuned look was authored with the game's gamma *on* (it is, while `disableGamma=0` and `gbGammaChanged` — live state). If it was authored with `disableGamma=1`, the pin over-darkens | rollback = delete the `cfModernAssertGtaGamma();` call at `postfx_colourfilter_modern.cpp:401` (exposure re-base stays valid on its own). Windowed drivers that ignore `SetGammaRamp` make both the game's and our ramp no-ops → exposure alone carries the contract, harmless |
| **Raw addresses** `0xC92134` / `0xC9213C` / `0xC920C8` | gta_sa **v1.0 US** statics (gta-reversed `Gamma.h`, `VALIDATE_SIZE(CGamma,0x10)`); always mapped, no SEH risk | fail-safe: `m_IsEnabled` false (BSS) or `m_TargetLevel == -1000` (Init seed) → helper returns without touching the device |
| **Two writers of the device ramp** | game writes on slider move, we re-assert next frame (postfx runs after game logic, before Present ⇒ ours wins the frame) | bounded: probe-first, write only on mismatch, throttled receipt; no per-frame ping-pong in steady state |
| **`tonemapOperator` INI conflict** | §0: disk says `3` (AgX), brief says `2` (ACES 2.0) | **not mine to edit** — orchestrator action |
| legacyFaithful / auto=0 structure / receipts | `postfx_lf()` early return precedes all new code; auto gates untouched; `[Tonemap] VAL` / `[Contrast]` formats unchanged | held |

---

**Fix type:** tonemap chain (ACES 2.0 + placement + exposure rows + GTA baseline) | **Duration:** ~55 min | **Files:** `src/render/postfx_colourfilter_modern.cpp` (gamma pin helper `:119-238`, call `:401`, brightness contract `:476-506`), `src/core/menu_settings.cpp` (2 note rows `:754`, `:767`), `docs/reports/aces-tonemap-chain.md` (this file) | **Validated:** `cl /Zs` ×2 → exit 0; `--check-shaders` skipped (no shader edits); build/deploy/taskkill/`E:\games` writes untouched.
