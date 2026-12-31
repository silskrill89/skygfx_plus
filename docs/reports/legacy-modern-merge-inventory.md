# Legacy ↔ Modern merge inventory — what row 14 "Maximum (Default)" enables vs the legacy feature set

Date: 2026-12-26 · Lane: READ-ONLY analysis (no source/shader/INI edits, no build, no game-dir
writes; game pid 18576 running) · Tree: `C:\Dev\shaisse_hub\skygfx_plus`
User request (verbatim, binding): *"restore all the legacy functions we know and love and fixing
and merging them with modern ones to create a proper remastered maxed out look on our settings
and optimise it to run at 120 fps."*

## 0. Sources read & gaps

Read: `src/core/presets_table.cpp` (all 17 rows), `src/core/presets.cpp` + `presets_internal.h`
(ApplyPreset / PresetDivergentField), `src/core/main_config.cpp` (preset-ownership contract
:1484-1535, `applyLegacyFaithfulOverrides` :1103-1189, key reads), `src/skygfx.h` (GamePreset
enum :244-321, `struct Config` :327-1101), `docs/reports/dedupe-architecture-audit.md`
(freeze list §5), `docs/reports/master-findings-map.md`, `docs/reports/legacy-faithful-plan.md`,
`docs/reports/max-preset-overbright-audit.md`, `docs/reports/default-maxed-preset.md`,
`docs/reports/menu-parity-audit.md`, `docs/reports/ui-radar-square-accommodations.md`,
`docs/plans/ui-look-preset-plan.md`, `docs/reports/la1992-refs-fetch.md`, live
`E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (`[Preset]`/`[PresetOwn]` receipts @21:08:50–21:09:07,
build 2,779,136-class run) and live `E:\games\gtasa_skygfx_plus\skygfx.ini`.

**Gaps (skipped, reported honestly):** `docs/reports/oasis-*`, `carcols-*` and
`fixed-function*` reports **do not exist in this tree** (globbed `docs/**` — 0 hits); no
`docs/reports/*carcols*`/`*oasis*` at all. Old ref screenshots located at
`C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-06\` (811 files) and
`...\2026-09\gta_sa_48nxwJm2Vz.jpg` (verified on disk; not opened/compared in this lane).
"MM" in the orchestrator brief could not be resolved to a token in tree (no `MM` preset/effect
hit) — read as *Modern-Maxed (row 14)*; ACES = `tonemapOperator=2`, LA1992 = the
`tonemapCurve*/tonemapBlackLift` look keys.

---

## 1. Row 14 "Maximum (Default)" — what it actually sets today

`presetConfigs[14]` (`presets_table.cpp:98-131`), applied by `ApplyPreset()`
(`presets.cpp:19-92`), confirmed by runtime receipt:

```
[Preset] applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1
```

| Column | Row-14 value | Effect |
|---|---|---|
| buildingPipe | `BUILDING_PBR` (3) | modern PBR buildings |
| vehiclePipe | `CAR_MODERN` (10) | modern PBR vehicles |
| colorFilter | `COLORFILTER_MODERN` (8) | grading + ACES tonemap (op=2) |
| ps2ModulateGlobal | 0 | no PS2 modulation |
| dualPassGlobal | 1 | legacy PC double-draw on all asset classes (cascade :72-78) |
| radiosity / doRadiosity | 1 / 1 | AO-gated **shader** radiosity |
| vcsTrails | **0** | VCS trail composite OFF (else it hijacks radiosity dispatch, see §2) |
| pedShadows / stencilShadows | 1 / 1 | both shadow paths on |
| grainFilter | 1 (PC) | film grain on |
| infraredVision / nightVision | 0 / 0 | night/IR **variant = PS2** (0=PS2, 1=PC; effects still trigger in-game) |
| ssaoEnable / smaaEnable / smaaPreset | 1 / 1 / 3 | SSAO on, SMAA ULTRA |
| ivGradeEnable | 1 | IV grade folded in as a **component** (mask 0x7F; tone stage neutralized when a tonemap ran) |
| detailMaps / stochastic | 1 / 1 | building detail + tiling breakup |
| doglare (sunGlare) | **0** | sun glare OFF — "additive flare sprite caused pink/yellow chroma speckles at edges" (`presets_table.cpp:127`) |
| neoWaterDrops | 0 | rain-splash spam off (rain still works when enabled) |
| envMapSize / envMapFarClipMult | 256 / 1.0 | env map (explicitly *lower* than ULTRA case-3 defaults 512/2.0, `default-maxed-preset.md:71`) |

Everything else the "maxed look" shows comes from **INI keys that are NOT preset-owned**
(tonemap/IV-grade params, water, bloom, god rays, height fog, forward+, ambient, vehicle env
knobs, UI). That split is the whole merge surface.

### 1.1 Live INI vs preset ownership (`[PresetOwn]` log, 21:08:50)

Owned-and-ignored on load (user's explicit values silently discarded — receipts in log
lines 23–53): `ps2Modulate, dualPass, buildingPipe, vehiclePipe, detailMaps,
stochasticTexturing, ps2ModulateBuilding, dualPassBuilding, dualPassVehicle, envMapSize,
envMapFarClipMult, sunGlare, ps2ModulateGrass, dualPassDefault, dualPassPed, pedShadows,
colorFilter, infraredVision, nightVision, grainFilter, doRadiosity, **vcsTrails (raw=1)**,
neoWaterDrops, tagsBuildingPipe, ssaoEnable, smaaEnable, ivGradeEnable, ivMode`.

Notable conflicts: the live INI asks for `vcsTrails=1` (row 14 forces 0 — the wash fix) and
`infraredVision=PS2` / `nightVision=PS2` (variant selectors: 0=PS2, 1=PC — `ps2pcMap`,
`main_config.cpp:1865-1867,3698-3699`; row 14 also sets 0=PS2, so those two are ignored-but-equal,
not a behaviour conflict). Non-owned keys that still apply:
`tonemap*`, `iv*` grade params, `bloom*`, `godRays*`, `sunShafts*`, `heightFog*`,
`motionBlur*`, `water*`, `vehEnv*`, `ambient*`, `forwardPlusEnable`, `shadow*`, `ui_*`,
`legacyFaithful` (`sunGlare` is owned → 0, see §1). Confirmed applied: `tonemapMinExposure=0.15`
(the `.5→.15` fix; consumer also hard-floors at 0.15 — `postfx_colourfilter_modern.cpp:350-351`,
`config-audit-02h14.md` §3), `tonemapOperator=2`, `tonemapCurve*` LA1992 keys, `bloomEnable=1`,
`godRaysEnable=1`, `heightFogEnable=1`, `motionBlurEnable=1` (strength 0.0015 — effectively off),
`sunShaftsEnable=0`, `dofEnable=0`, `ssaoTemporalEnable=0`, `sssEnable=0`, `skinEnhanceEnable=0`,
`hairEnhanceEnable=1`, `vegetationEnhanceEnable=0`, `normalMapEnable=0`, `grassInstancing=0`,
`sunShadowEnable=0`, `depthPrepassEnable` absent (default 0), `reflectionMsaaLevel=0`,
`vehEnvFallback=0 / vehEnvStrengthMode=0 / vehEnvMask=0` (**below code defaults 1/1/1**,
`main_config.cpp:2222-2224`), `vehEnvIntensity=0.4` (clamped ceiling), `vehEnvGlint=0.38`,
`envFresnel=0.4`, `bldEnvReflect=1`, `bldSkyReflect=0.15`, `forwardPlusEnable=1`,
`waterStyle=V waterQuality=3`, `customSkinning=1 ui_preset="V"`, `legacyFaithful=0`.

---

## 2. Legacy feature families → status in row 14 → merge path → risk

Status legend: **ON** = active under preset 14 · **OFF** = preset/INI disables it ·
**ABSENT** = no Config field / never wired · **FROZEN** = look-fidelity variant that must stay
its own preset (dedupe audit §5 freeze list).

| # | Legacy family (skygfx / skygfx_plus heritage) | Row-14 status | Mergeable into maxed profile via config/preset column? | Risk |
|---|---|---|---|---|
| 1 | **Building pipes PS2 / Xbox / GTAIV** (`buildingPipe.cpp` CB family) | FROZEN (row 14 = PBR) | **No** — freeze list row: look callbacks are the product; keep rows 1–12 as presets | HIGH if merged |
| 2 | **Vehicle pipes PS2/PC/Xbox/Spec/Mobile/Leeds/VCS/Neo/Env/GTAIV** (`vehiclePipe.cpp:4762-4841` dispatch) | FROZEN (row 14 = CAR_MODERN) | **No** — same freeze; Neo/Env distinct looks kept | HIGH if merged |
| 3 | **Colour filters** PS2/PC/Mobile/III/VC/VCS/GTAIV (`postfx.cpp` dispatch) | FROZEN (row 14 = MODERN + ACES) | **No** as replacement; IV-grade already folded as component | HIGH if merged |
| 4 | **GTAIV grade** (exposure/desat/gamma/vignette/bloom) | **ON** (`ivGradeEnable=1`, mask 0x7F; tone stage neutralized when tonemap runs) | Already folded — keep; retune only via non-owned `iv*` keys | LOW |
| 5 | **Radiosity — classic fixed-function** (`Radiosity` 0x702080, `radiosity=0`) | OFF (row 14 = shader path) | Config-only (`radiosity=0` owned) but **do not fold**: shader path is the bounded modern one | LOW (look change) |
| 6 | **Radiosity — shader + AO gate** (`postfx_radiosity*.cpp`) | **ON** (`radiosity=1 doRadiosity=1 radiosityAO=1`) | Already the maxed default; bounded ≤35/255 | LOW |
| 7 | **VCS trails / Radiosity_VCS** (256×128 additive composite) | OFF by preset (`vcsTrails=0`); user's `vcsTrails=1` ignored | **Not safely foldable**: dispatch `postfx_radiosity_body.cpp:73-80` *returns before* shader radiosity → ~0.90× additive veil = the documented milky wash (`max-preset-overbright-audit.md` §1) | HIGH (wash) |
| 8 | **Film grain** (PC/PS2 variants, `Grain`) | **ON** (`grainFilter=1`, `grainIntensity=0.015`) | Already folded; PS2 grain stays a legacy-preset choice | LOW |
| 9 | **Night / infrared vision** (variant selectors 0=PS2 / 1=PC) | PS2 variant selected (`infraredVision=0 nightVision=0`; the presets_table comment "No infrared" is misleading — effect activates when the game triggers night/IR vision) | Keep the PS2 variant in maxed (legacy-faithful uses PC); no fold needed | LOW |
| 10 | **SSAO** (overhaul quarter-res + temporal) | **ON** but `ssaoTemporalEnable=0` in live INI (code default 1) | Config-only → restore temporal accumulation (quality ↑, noise ↓) | LOW |
| 11 | **SMAA ULTRA / FXAA** | SMAA **ON** (preset 3); FXAA off | Already folded; FXAA would double-pay AA cost — keep off | LOW |
| 12 | **Sun glare / corona flare (`doglare`)** | OFF (row 14 column, speckle bug) | Preset column `doglare=1` **only after** the pink/yellow chroma-speckle defect is fixed in code (`presets_table.cpp:127` rationale; glare path in `main.cpp`/postfx) | MED (artifact) |
| 13 | **God rays** | **ON** (`godRaysEnable=1`, 20 samples) | Already folded via INI (non-owned) | LOW |
| 14 | **Sun shafts** | OFF (`sunShaftsEnable=0`) | Config-only → golden-haze candidate for the dusk refs; ~20-tap radial pass cost | MED (perf) |
| 15 | **Height fog** (Crytek exp) | **ON** | Already folded | LOW |
| 16 | **Bloom** | **ON** (`bloomThreshold=1.25, intensity=0.42`) | Already folded | LOW |
| 17 | **DOF / chromatic aberration** | OFF | Keep off (cinematic-only; costs full-screen blur) | LOW |
| 18 | **Motion blur** (velocity buffer) | ON but strength 0.0015 ≈ off; `velocityBufferEnable=1` | Config-only; class-J defect history (smear) — tune only with `[MBOut]` receipts | MED |
| 19 | **Water rewrite** (Xbox/IV/V styles, quality tiers, parallax, foam, caustics, Gerstner) | **ON** via non-owned keys (`waterStyle=V`, `waterQuality=3`, parallax/foam/caustics/sss/volume all 1, `waterWaveHeight=0`) | Config-only — already maxed; vanilla/PS2 water lives in Vanilla preset | LOW |
| 20 | **Clouds / timecycle expansion** (sky/cloud/light keys, `cloudRenderFix`) | ON (defaults; 6 cloud render-state sub-fixes default 1) | Config-only — already folded | LOW |
| 21 | **Grass** (`ps2ModulateGrass`, `dualPassGrass`, `grassAddAmbient`, `grassFixPlacement`, `grassBackfaceCull`, `grassInstancing`) | modulate=0, dualPass=1, addAmbient=1, fixPlacement=0, backfaceCull=1, **`grassInstancing=0`** | `grassInstancing` is a *perf* lever (default 0, W8-3, readiness unproven) → candidate for the 120 fps budget, MED risk; rest already folded | MED |
| 22 | **Wheels / rim-hub rubber path** (`[WheelSpec]` receipts, `vehiclePipe.cpp:2094-2159,3559,4532`) | ON as part of CAR_MODERN (no toggle) | Nothing to merge — receipt family only | n/a |
| 23 | **Trails buffer knobs** (`trailsLimit/Intensity/Resolution`) | present in INI, inert while `vcsTrails=0` (`compF` saturates ≥32 anyway) | Only useful with #7 — keep inert | LOW |
| 24 | **Env / sphere reflections** (env map, `RenderSphereReflections`, Neo env, PS2 spec) | ON; `envMapSize=256` / `farClip=1.0` **owned-low**; `reflectionMsaaLevel=0` | Preset columns `envMapSize/envMapFarClipMult` → 512/2.0 (the ULTRA defaults) = crispier paint/sky reflection; +perf cost | MED (perf) |
| 25 | **Modern vehicle env safety knobs** (`vehEnvFallback`, `vehEnvStrengthMode`, `vehEnvMask`) | **OFF in live INI (0/0/0) vs code defaults 1/1/1** | Config-only restore → empty-env can no longer darken paint, energy-consistent strength, CarReflectionMask applied (rich paint, no black bodies) | LOW |
| 26 | **PBR building env/sky reflect** (`bldEnvReflect`, `bldSkyReflect`) | ON (1 / 0.15) | Already folded | LOW |
| 27 | **Normal maps** (`normalMapEnable`, external plugin gate) | OFF (`normalMapEnable=0`; `gHasExternalNormalMapPlugin`) | Config-only, but plugin-dependent + PBR path interaction unverified → MED | MED |
| 28 | **Ped superset** (SSS per-material, SSS post-blur, skin/hair/vegetation enhance, ped dual-pass/contract) | mixed: `sssEnable=0`, `sssPostProcess=0`, `skinEnhance=0`, `hairEnhance=1`, `vegetationEnhance=0`, ped dualPass=1 | SSS post-blur is a **full-screen** pass (P8) — fold only if budget allows; hair already on | MED (perf) |
| 29 | **Shadows**: ped + stencil decals, stored shadows, legacy composite | **ON** (`pedShadows=1 stencilShadows=1 shadowMode=1 shadowFilterQuality=2 shadowContractEnable=0`) | Already maxed for legacy paths | LOW |
| 30 | **Sun shadow map M1** (`sunShadowEnable`, `sunShadow.cpp`) | OFF | Config-only → deep directional shadows (ref "deep foreground"); caster pass + 4-tap PCF = real GPU cost | MED (perf) |
| 31 | **Shadow bias model / contract** (`shadowBiasModel`, `shadowContractEnable`) | 0 / 0 (today's proven path) | Keep — black-blob campaign evidence depends on current defaults (`master-findings-map` B/C/N) | HIGH if flipped |
| 32 | **Forward+ tiled lighting** (`forwardPlusEnable`) | ON (INI) | Already folded; biggest single perf line-item to *measure* before trimming | MED (perf) |
| 33 | **Depth prepass** (`depthPrepassEnable`) | OFF ("default 0 until verified on hardware", `skygfx.h:449-451`) | Not yet safe — hardware-unverified | MED |
| 34 | **PC QoL fixes** (coronaZtest=1, cutscene glare fix, point-light sprite fix, interior ambient fix, dualPass) | **ON** | Already folded (Vanilla+QoL keeps them as their own row) | LOW |
| 35 | **legacyCompat / legacyFaithful masters** | both 0 | **Keep separate** — byte-identical bisect lever, freeze list row 14 | HIGH if folded |
| 36 | **Alt timecyc (weathers2 / exp-19)** (`altTimecycEnable`) | OFF | Separate look variant — keep its own config, don't fold | MED |
| 37 | **UI skin / radar** (`customSkinning`, `ui_preset="V"`, `ui_radar_*`) | ON (V look, radar auto→square) | **Separate axis** — not a graphics-preset column (`ui-look-preset-plan.md`, `ui-radar-square-accommodations.md`) | LOW |
| 38 | **Menu (native + ImGui dual frontend)** | ON, 30 sections/7 categories, parity audited | Separate from look presets; preset rows come from `presets_table.cpp` | LOW |
| 39 | **Legacy compat keys** (`disableClouds`, `cloudRenderFix`, `disableGamma`, `fixShadows`, `transparentLockon`, `YCbCrCorrection`, `offLeft..offBottom` colour-filter offsets, `bYCbCrFilter`) | parse/persist, defaults = hygiene on / effect off | Config-only, keep as legacy-INI surface (`legacyCompat`) | LOW |
| 40 | **Race / World expansion (MCLA)** (`raceEnable`, `worldAssetPackEnable`, `betaRestoreEnable`) | OFF (default; legacyFaithful forces 0) | Keep off in maxed look — content, not look | LOW |
| 41 | **Frozen GTAIV CSO pair** (no HLSL source) | reachable only via IV presets | **Freeze — never regenerate** (dedupe §5) | HIGH if touched |
| 42 | **[Effects] stack** (fire/smoke/ember FX) + `Shadows_*` facade + `particles_gpu` | INERT by design (parsed, no consumer) | Nothing to merge until their render lanes land | n/a |

---

## 3. Broken / disabled / frozen legacy items worth restoring or merging (concrete keys + sites)

### 3.1 Config-only (no code) — safe first wave

| Item | Key(s) → value | Code site / evidence | Expected effect |
|---|---|---|---|
| Vehicle env safety trio restored | `vehEnvFallback=1`, `vehEnvStrengthMode=1`, `vehEnvMask=1` (INI; not preset-owned) | reads `main_config.cpp:2222-2224`; contract `skygfx.h:729-745` | Paint keeps body colour when env capture empty (no black bodies), strength slider stops darkening, CarReflectionMask shapes reflections → **richer paint, closer to refs**; ~0 perf |
| Temporal SSAO back on | `ssaoTemporalEnable=1` | `main_config.cpp:2253` (default 1 for non-legacy INI) | Less AO noise at same 16 samples; slight history cost |
| Env map back to ULTRA | preset columns `envMapSize 256→512`, `envMapFarClipMult 1.0→2.0` (`presets_table.cpp:129-130`) — **code edit (row)** | `default-maxed-preset.md:71` documents 256/1.0 as below ULTRA | Sharper vehicle/building env reflections, deeper horizon in paint; env render cost ↑ (measure) |
| Sun shafts (golden haze) | `sunShaftsEnable=1` | `DrawSunShafts` `postfx.cpp:5255`, read `main_config.cpp` (default 0) | Dusk golden haze matching `2026-09` ref; one radial pass |
| Depth/quality knobs | `reflectionMsaaLevel=2` (env supersample) | `main_config.cpp:2613-2615` | Softer reflection edges; env pass cost ×4 on that blit — budget-gated |

### 3.2 Preset-column edits (row 14 — require code edit + build)

| Item | Column → value | Site | Risk / gate |
|---|---|---|---|
| Env map ULTRA | `envMapSize=512`, `envMapFarClipMult=2.0f` | `presets_table.cpp:129-130` | MED perf; `[EnvMap]` receipts + FPS |
| Sun glare after fix | `doglare=1` | `presets_table.cpp:127` (currently 0 for speckles) | MED — the speckle defect must be fixed first (flare sprite additive path); golden corona is a ref signature |
| (explicitly NOT folded) | `vcsTrails` stays **0** | `presets_table.cpp:106-115` rationale | HIGH wash risk; `max-preset-overbright-audit.md` §3 forbids |

### 3.3 Code-required (feature fixes/restores)

| Item | Why code | Site(s) | Risk |
|---|---|---|---|
| **Sun-glare chroma speckles** (blocks `doglare=1`) | additive flare sprite produces pink/yellow edge speckles (row-14 comment) | glare/flare path in `main.cpp` (`iCanHasSunGlare`, `doglare` asm-pinned `Config.doglare` offset 12, `skygfx.h:332,1080`) | MED — touch asm-pinned offset only via existing field; freeze-list byte-verified hooks |
| **VCS-trails modern variant** ("best of legacy" trail shimmer without the wash) | dispatch returns before shader radiosity; composite gain fixed at 2 draws × 127/255; `trailsIntensity≥32` saturates (`postfx_radiosity_vcs.cpp:391-407`) | would need a bounded gain + dispatch coexistence | HIGH — only as an opt-in, never in row 14 |
| **Normal-map pipeline** (`normalMapEnable`) | external plugin gate + PBR interaction unverified | `normalmap_init/tryAttach` (`skygfx.h:1152-1155`) | MED |
| **Grass instancing** (perf) | default 0, W8-3, unproven | `main_config.cpp:2628-2629`, consumer gate | MED — perf win *if* it works |
| **Depth prepass** | explicitly "0 until verified on hardware" | `skygfx.h:449-451`, `depthPrepass.cpp` | MED |
| **Class-I whiteout still OPEN** | must not be aggravated by any grade/veil change | `master-findings-map.md` §2 row I (`[WhiteFrame]`, no runtime closure) | gate every wave |

### 3.4 Frozen — do NOT restore/merge (dedupe §5 freeze list)

Vehicle/building look-callback families (PS2/Xbox/Mobile/leeds/Neo/IV/Modern), frozen GTAIV
CSO pair, receipt contracts (`[CMP2]`, `[WhiteFrame]`, `[RadOut]`, `[Preset]`, `[PresetOwn]`,
`[LegacySync]`…), byte-verified hook sites + asm-pinned Config offsets, `legacyFaithful`
parity paths, `pipeUploadPBR()` c22/c23 contract, SM3.0 ceilings, INI compat aliases
(`sunGlare`, `stochasticTexturing`, `ivMode`, `[GTAIV]` keys), per-asset ambient owners,
`Shadows_*` M2/M3 seam.

---

## 4. What stays a separate preset vs what folds into the maxed profile

**Stays separate (never folded):**
- Rows 0–12: III/VC/SA/LCS/VCS PS2·Xbox·PC, IV Xbox360/IV PC — the look-fidelity product
  (freeze list). `VCS PS2` keeps `vcsTrails=1`; `Best PC (Default)` row 13 stays as the
  mid-tier default; `Vanilla` / `Vanilla+QoL` rows 15/16 stay as baselines.
- `legacyFaithful=1` master (memory-only overrides, `main_config.cpp:1103-1189`) — bisect lever.
- Alt-timecyc/exp-19 and `legacyCompat` INI surfaces.
- UI skin axis (`customSkinning`/`ui_preset`/`ui_radar_*`) and menu frontends — orthogonal to
  graphics presets.
- Race/World content gates.

**Folds into the maxed profile (row 14 or its INI):** IV grade (done), shader radiosity+AO
(done), SSAO/SMAA-ULTRA/grain/ped+stencil shadows/dual-pass/detail+stochastic (done),
PC QoL fixes (INI), water-V/quality-3 + cloud fixes (INI), god rays + height fog + bloom (INI),
vehicle env safety trio + temporal SSAO (INI restore), env-map ULTRA + (after fix) sun glare
(preset columns).

**Suggested naming:** keep row 14 `Maximum (Default)` as-is and, if the restores land, either
bump row 14 in place (all owned columns explicit) or add a row 17 `Remastered Maxed` cloning
row 14 + the restored columns — **do not** disturb rows 0–13/15/16 (PresetDivergentField and
menu lists depend on the enum order; `presetNames[]`/`NUM_PRESETS` are append-only surfaces).

---

## 5. Prioritized merge plan (proposal only — no edits in this lane)

**P0 — look correctness, ~0 perf (INI, next launch):**
`vehEnvFallback/StrengthMode/Mask 0→1`, `ssaoTemporalEnable 0→1`; confirm `tonemapMinExposure=0.15`
(the `.5→.15` fix already in file; consumer floor is also 0.15). *Effect:* deeper blacks, intact
paint under empty env, less AO noise → directly attacks "washed pale". *Validation:* receipts
`[Tonemap]` `[CopTrim]` `[VehBlack]` `[RadOut] path=PS` (proves shader radiosity now runs);
`[WfStage] cf_tonemap` mean ≈0.05 lower (per overbright-audit §2 prediction).

**P1 — legacy flavor restores (row-14 columns / small code):**
(a) fix sun-glare speckles → `doglare=1`; (b) `envMapSize 512 / farClip 2.0`; (c)
`sunShaftsEnable=1`. *Effect:* golden dusk haze, glinting horizon, richer reflections = the
`2026-09` ref signatures (warm desert sand, blue→pale horizon, golden haze, taillight glow via
bloom). *Cost:* env render + one radial pass.

**P2 — perf tail for the 120 fps budget:** measure first with `profilerEnable=1
(profilerGpuTimers=1)` and the existing `[LogVol]`/tag census; candidates in order:
`forwardPlusEnable` A/B, `waterQuality 3→2`, `reflectionMsaaLevel` off, `dualPassGlobal` A/B
(it is a legacy double-draw — the single biggest structural cost owned by row 14; dropping it
fades a legacy alpha-fidelity feature, so only with user sign-off), `grassInstancing` if proven,
`sssPostProcessEnable` stays off. *Never* trim receipts/logging (log is the test suite).

**P3 — do-not-touch list while tuning:** VCS trails (wash), `shadowContractEnable/shadowBiasModel`
(black-blob evidence), frozen IV CSOs, look-preset rows, `legacyFaithful`, class-I whiteout
open path.

### Validation gates per wave (orchestrator runs; this lane ran none)

1. Build: `python tools/fast_build.py` (green; orchestrator only — game pid 18576 must be
   closed first); `--check-shaders` whenever any HLSL is touched (none expected in P0–P1
   except the glare fix).
2. Receipts: `[Preset] applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1`,
   `[PresetOwn]` set unchanged, `[RadOut] path=PS ... addMax=0.137` (no `path=VCS`),
   `[IVGrade] mask=0x7F`, `[Tonemap] VAL exp=…`, `[WhiteFrame]` probes **must stay clean**
   (class I open), `[CopTrim]`/`[VehBlack]` for paint.
3. Screenshots vs old refs: same weather/hour/spot as
   `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-06\` and `2026-09\gta_sa_48nxwJm2Vz.jpg`
   — target: warm desert sand, dark brush, blue→pale horizon, dusk pink-orange cloud bands,
   golden haze, deep foreground, rich paint, taillight glow, palm+cloud paint reflection;
   **reject** magenta/neon/flat-cyan regressions.
4. 120 fps budget: profiler GPU-timer read at 1080p, same corner + driving route; record
   frame-time before/after each P-step; any step costing >~1.5 ms GPU gets reverted or
   budget-offset (e.g. drop `reflectionMsaaLevel` before touching look columns).

---

## 6. Skips / caveats

- No edits, no build, no taskkill, no game-dir writes (read-only lane; game pid 18576 live).
- `oasis-*`, `carcols-*`, `fixed-function*` reports: **not present in tree** — not read.
- Ref screenshots located but not visually diffed in this lane.
- "MM" unresolved as a token; interpreted as Modern-Maxed/ACES row 14.
- Doc drift flagged: `docs/reports/default-maxed-preset.md:19` still documents row-14
  `vcsTrails=1`; `presets_table.cpp` is now 0 (`max-preset-overbright-audit.md` §3).

objective | inventory legacy skygfx/skygfx_plus feature families vs preset-14 maxed state, mergeability, freeze-list compliance, prioritized restore/merge plan with keys/sites/validation | file:line evidence: `src/core/presets_table.cpp:31-181,106-115,127,129-130`; `src/core/presets.cpp:19-92,104-151`; `src/core/main_config.cpp:1103-1189,1484-1535,1598-1601,1653-1658,1703-1744,1923,1973-1989,2222-2224,2253,2613-2628`; `src/skygfx.h:244-321,327-1101,449-451,729-758,1037,1080`; `docs/reports/dedupe-architecture-audit.md` §5; `docs/reports/max-preset-overbright-audit.md` §1-3; `docs/reports/default-maxed-preset.md:15-43,71`; `docs/reports/legacy-faithful-plan.md` §1-2; `docs/reports/master-findings-map.md` §2 I/N; `E:\games\gtasa_skygfx_plus\skygfx_dbg.log:22-53,766`; `E:\games\gtasa_skygfx_plus\skygfx.ini` (tonemapMinExposure=0.15, vehEnv*=0, ssaoTemporalEnable=0, gamePreset=14); refs `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-06\`, `2026-09\gta_sa_48nxwJm2Vz.jpg` | status: docs written, no source touched

Fix type: analysis | Duration: 2026-12-26T21:14:00Z-2026-12-26T21:24:00Z | Files: docs/reports/legacy-modern-merge-inventory.md
