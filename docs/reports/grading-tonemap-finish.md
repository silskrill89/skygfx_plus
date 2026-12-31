# Grading / Tonemap Finish Plan (read-only analysis)

Date: 2026-12-27. Goal: final grading/tonemap polish so the game "looks good and we're
basically done". **Read-only: only this file was written. No source/shader/INI edits, no
build, no taskkill, no `E:\games` writes.** RE5 R1 decision = **option A (auto stays 0
live)** per `docs/reports/re5-r1-decision.md:35-47`.

Inputs measured/inspected:
- Live INI `E:\games\gtasa_skygfx_plus\skygfx.ini` 8,150 B @ 00:14:14, byte-identical to
  `configs\LA 1992.ini` (cmp OK). vs backup `skygfx.ini.bak_bldsky_20261227` (8,150 B @
  22:36 = the §4.1 accepted-night snapshot) only **two** deltas: `tonemapBlackLift
  0.020→0.015`, `vcsTrails 1→0` (both deliberate this round — `building-sky-code-fix.md:6-7`,
  `final-receipt-reconciliation.md:105`).
- Deployed ASI `skygfx.asi` 2,798,080 B @ 01:38 (banner `DrawSMAA-hoist d0886dd+1`); session
  pid-4984 01:40:36→01:55:41, `[Tonemap] VAL bl=0.0150 lift=0.018 toe=0.550 ct=1.10-1.12
  br=0.000 curve=0.35-0.37 night=0.00`, cutscene pin `exp=0.797`; bloom receipt
  `threshold=1.80 intensity=0.12`; `[RadOut] path=PS int=35` — but **P0 radiosity composite
  fault active all run** (see `final-receipt-reconciliation.md` §5: `composite RT bind failed`
  ×23,567, repair @ 01:59 NOT in this ASI).
- Reference reports: `tonemap-config-ref-match.md` (§2 recs), `change-playbook.md` §4.1
  (accepted night baseline), `brightness-balance-final.md` (old-ref target stats).

Contact sheets / montages built under `%TEMP%\opencode\tm\` and viewed:
`new_batch_sheet.png` (27 shots >01:40), `mid_batch_sheet.png` (00:55–01:13 samples),
`ref09_sheet.png` (2026-09 refs), `roi_check.png`, `old_vs_new.png`, `yellow_check.png`.

---

## 1. Measurements (PIL + numpy, Rec709 luma, ≤960 px, 0..255)

Method: global stats for all groups; band ROIs (sky 2–14 %, horizon 20–35 %, ground
65–95 %); targeted ROIs (car/facade/sand) after visual box confirmation. `clip85` = %
luma >216.75, `crush` = % luma <30.6, sat = HSV (max−min)/max, R−B = mean red−blue.

### 1a. Global

| Group | n | mean | p5 | p50 | p95 | std | sat | R−B | clip85 | crush |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **NEW >01:40 (post-01:38 ASI)** | 28 | **65.6** | 28.8 | 67.9 | **90.9** | **24.3** | 0.30 | +11.3 | 0.2 % | 12.6 %* |
| NEW day-gameplay subset (excl. 7 tunnel + 2 cutscene) | 19 | ~68 | ~33 | ~71 | ~93 | ~20 | ~0.28 | +10 | ~0.2 % | ~4 % |
| NEW cutscene pair (BLZ0pz2h7 / lYgWBeAfD) | 2 | **144 / 127** | 43–49 | **177 / 134** | 181–195 | 46–51 | 0.23 | +27/+12 | 0.0 % | 1–2 % |
| MID 00:55–01:13 (pre-fix ASI) | 10 | 100.7 | 36.2 | 108.2 | 150.6 | 35.9 | 0.30 | +4.0 | 0.3 % | 4.9 % |
| OLD 06-30/09-30 day+desert refs | 5 | **81.8** | 22.8 | 82.1 | **129.5** | **34.6** | 0.31† | −9.6 | 0.1 % | 8.5 % |
| OLD 06-30 dusk refs | 6 | 58.4 | 14.1 | 55.7 | 123.4 | 31.9 | 0.20 | +13.1 | 0.0 % | 19.4 % |
| 2026-09 latest gta_sa refs | 12 | 75.0 | 22.2 | 70.7 | 133.1 | 35.5 | 0.20 | −1.6 | 0.6 % | 11.9 % |

\* entire crush mass is the 7 tunnel shots (crush 30–53 %, mean 32–42) — expected for
tunnel interiors; no old-ref tunnel exists. † prior report's 4-shot day set = sat 0.40;
adding the low-sat `48nxwJm2Vz` pulls the 5-shot average to 0.31.

**Read vs the Dec-26 21:xx wash** (prior report: mean 110.6, p95 146.9, p5 42.2): the wash
is **gone** — mean is now *below* old refs (−16), blacks are healthy (p5 28.8 vs old 22.8),
highlight clipping ≈ 0 (no blown road/sky), no over-bloom. The pendulum has swung to the
other side.

### 1b. Bands + targeted ROIs (0..255)

| Region | NEW | OLD film refs |
|---|---|---|
| Sky band | luma **76–78**, sat **0.36–0.53**, R−B **−15…−41**, std 28–30, clip85 1.9 % | clear sky luma 105–129, sat 0.46–0.81, R−B **−78…−186** (desert1/day2) |
| Ground band | luma 61–69, std **17–19**, sat 0.15–0.29 | desert 91 (std 29–33, sat 0.42–0.45); day1 60 (std 19); day2 61 (std 22) |
| Car (black, `fNLLNGSz1`) | m 63.3, p5 24.8, **p95 86.2**, std 19.2, crush 7 % | day1 car m 60.5, p95 94.6, crush 14.5 % |
| Car (red, `smQmZAYvoG`) | m 46.0, p5 19.0, **p95 71.4**, crush 20 % | day2 taxi m 72.0, **p95 152**, crush 10 %; paint1 p95 155 |
| Facade (`XjR1yVAI7X`) | m 81.7, **std 13.8**, sat 0.17 | old facades std 18–37 (prior report) |
| Sand (`d5Qn7dvKZ6`) | m **72.6**, sat 0.32, R−B +24.7 | desert terrain m ~90–98, sat 0.44, R−B +49…+55 (prior report) |

### 1c. What is still unfinished (diagnosis)

1. **Flat / low highlight headroom — the primary grading gap.** Street shots std 14–24
   vs old 34–39; p95 tops out at 85–97 vs old 107–133; car/facade speculars absent
   (car p95 71–86 vs old 94–155). The image reads grey-on-grey: not crushed, not washed,
   but with no "pop".
2. **Sky pale, dark, under-saturated** (sat .36–.53 vs .46–.81; R−B −15…−41 vs −78…−186;
   luma 76 vs 105–129). Biggest single visual difference vs the 06-30/09-30 frames
   (`old_vs_new.png`). *Confounders:* morning (in-game 09:55–11:47) + mixed/overcast
   weather (log `cloud=1.00` at hour 15) vs clear-noon refs; code-side warm tints.
3. **Environment desaturated & ~20 luma dark** (sand 72.6 vs ~90–98; R−B +25 vs +49).
4. **Residual yellow foliage — visual proof, still live in the newest batch.**
   `yellow_check.png` (full-res strip of `d5Qn7dvKZ6` @01:46): several palms render neon
   yellow (trunks + fronds) beside normal green palms. The log guard never fired
   (`[BldPrelight] yellow=0` ×16, `yellowDay` branch 0 lines — `final-receipt-reconciliation`
   §4 NOT-SEEN ⚠). This is a **bug, not a palette tune**; it blocks "basically done".
5. **Cutscene brightness** (mean 144/127, p50 177, pale-yellow sky wash) — pinned
   `exp=0.797` vs gameplay 0.388. Eyeball item; policy is deliberate (determinism), do not
   tune blind.
6. **Tunnel crush 30–53 %** — no old-ref tunnel; eyeball readability only.
7. **Mid-batch (00:55–01:13) is stale**: pre-01:38 ASI → yellow foliage + washed bright
   roads; superseded by the new batch. Do not tune against it.

**Confounders to respect before over-correcting:** (a) the whole measured session ran with
the **P0 radiosity composite broken** — indirect light missing ⇒ flatness is partly a bug,
not grading; (b) weather/time-of-day differ from refs; (c) `gradeLift` halving and Overcast
A1/A2/A4 shipped in this ASI and had <1 session of soak. **Re-measure after the P0 repair
build before applying the highest-risk tweaks (rank 3 below).**

---

## 2. `tonemap-config-ref-match.md` recs → applied vs remaining

| Rec (report §) | Recommended | Live now | Status |
|---|---|---|---|
| `tonemapOperator` → 0 (§2a) | 0 | **0** | ✅ applied |
| `tonemapCurveLows/Highs/Mid` → 0/0/0.5 | 0/0/0.5 | **0/0/0.5** | ✅ applied (= §4.1 baseline) |
| `tonemapBlackLift` → 0.02 | 0.02 | **0.015** | ✅ applied, then deliberately lowered (building-sky); baseline was 0.02 → night p5 watch |
| `tonemapAutoExposure=0` keep | 0 | **0** | ✅ (RE5 R1 option A) |
| adaptSpeed/keyStrength/min/maxExp keep | — | same | ✅ |
| `ivGradeMask` → 122, `ivGamma` → 1.0 | 122 / 1.0 | **122 / 1.0** | ✅ |
| `ivVignetteIntensity` → 0.08 | 0.08 | **0.08** | ✅ |
| `ivBloomIntensity` → 0.08 | 0.08 | **0.04** | ✅ exceeded (0.04 is the accepted-night value, `change-playbook` §4.1 — keep) |
| `bloomIntensity` → 0.22, `bloomThreshold` → 1.5 | 0.22 / 1.5 | **0.12 / 1.8** | ⚠ **superseded**: §4.1 accepted-night = 0.12/1.8; measured clip85 ≈ 0.2 % (no over-bloom) → **keep baseline, do not re-raise** |
| `grainIntensity` → 0.008, `caIntensity` → 0.01 | same | ✅ applied |
| `godRaysExposure` → 0.0015 | same | ✅ |
| `heightFogDensity/TimecycleScale/R-G-B` → .0018/.5/0 | same | ✅ applied |
| `pbrIblAmbientWeight` → 0.5 | 0.5 | ✅ |
| `vehEnvGlint` → 0.15 | 0.15 | ✅ (fallback/mask/strengthMode/intensity/prelightFallback also as rec) |
| `bldSplatTerrainOnly` → 1 (optional §2c) | 1 | **0** | ❌ remaining (optional; latest `[BldSplatRoll]` still rolls `Gen_Log`/LOD detail) |
| `ivSaturation` → 0.30, `ivCurves` → 1.0 (dead-key cleanup §2b) | 0.30 / 1.0 | **0.02 / 1.58** | ❌ remaining (no visual effect) |
| `[SkyGfx] ambientMult` → 1.0 hygiene (§2c) | 1.0 | **0.965** | ❌ remaining (shadowed by `[Ped]`, no visual) |
| `envMapSize` → 512, `envMapFarClipMult` → 2.0 (§2d/§3.1) | 512 / 2.0 | **256 / 1.0** | ❌ remaining — **now INI-appliable**: live contract is explicit-INI-wins (`final-receipt` §7 shows `envMapSize`/`envMapFarClipMult` under `[PresetOverride]`), so a plain INI edit applies; verify receipt `[PresetOverride] envMapSize=512` (fallback: preset row 14, §4 code #5) |
| gradeLift halve (§3.3) | ~0.017 | `postfx_colourfilter_modern.cpp:637` = `clouds*0.010+(1-fog)*0.008`, receipt `lift=0.018` | ✅ shipped in 01:38 ASI |
| Overcast A1/A2/A4 tint gate (building-sky) | — | shipped (`strength=0.35−0.20·gate`, gate 0→0.96) | ✅ shipped |
| FilmicGrading warm tints / desat 0.2, `TINT_STRENGTH` base 0.35 (§3.3) | reduce | unchanged at base | ❌ remaining → §4 code #1-2 |
| Fresh-INI defaults: autoExposure 1→0, blackLift 0→0.015 (§3.2) | change | `main_config.cpp:1710` still `legacyIni?0:1`; `:2243/:3144` still 0.0 | ❌ remaining → §4 code #3-4 |
| Dead-key removal / `kFogMax` config / preset UX (§3.4-6) | — | unchanged | ❌ remaining (optional) → §4 code #6-7 |

Night-baseline check (`change-playbook.md` §4.1): all §4.1 keys intact **except the two
deliberate this-round moves** (`vcsTrails 1→0`, `tonemapBlackLift .02→.015`) — both already
flagged as "touches night" by `building-sky-consistency.md:288-290,321`.

---

## 3. Ranked INI-only tweak table (every row night-safe or explicitly flagged)

`night-risk` uses §4.1 as the contract: any §4.1 key move **requires explicit user sign-off
+ night A/B receipt** (`change-playbook.md:196`).

| # | Key | Current | Recommended | Why (evidence) | Night-risk |
|---|---|---|---|---|---|
| 1 | `envMapSize` | 256 | **512** | Old-ref INI value; sharpens paint reflections — direct lever for the measured specular deficit (car p95 86 vs old paint1 155, §1b). Applies from INI under the current override contract (verify `[PresetOverride] envMapSize=512`) | **FLAGGED** — §4.1 key (256). Night cars get sharper/denser reflections. Low brightness change (vehEnvIntensity stays 0.4) but needs night car A/B + sign-off |
| 2 | `envMapFarClipMult` | 1.0 | **2.0** | Old-ref 2.0; pulls skyline/palms into reflections (paint1 look) | **FLAGGED** — §4.1 key. Distant night lights enter paint reflections (more sparkle on cars). Night A/B + sign-off |
| 3 | `tonemapCurveHighs` | 0 | **+0.05** (≤ +0.10) | The only INI lever for the headline gap: gain ramps 1 → 1+highs above pivot 0.5 (`Tonemap.hlsli:429-468`); +0.05 lifts top-end ~5 % → p95 91 → ~100+, restores sky/specular/sign pop | **FLAGGED / HIGH** — §4.1 key (0); raises night highlights (signs, headlights, coronas) near white; also brightens already-bright cutscenes (p50 177). **Defer until after the P0-radiosity relaunch re-measurement** (flatness may partly be the bug); requires sign-off; optional code clamp to 0 on cutscene frames (§4 #9) |
| 4 | `YCbCrCorrection` (+`lumaScale`/`lumaOffset`/`CbScale`/`CrScale`) | 0 (+0.858824 / 0.062745 / 1.23 / 1.50) | **1** with `lumaScale=1.0`, `lumaOffset=0.0`, `CbScale=1.15`, `CrScale=1.25` | Only INI saturation lever left (global sat 0.28 vs old 0.40; sky sat 0.36–0.53 vs 0.46–0.81). Prior report's conditional recipe (`tonemap-config-ref-match.md` §2b) | **MEDIUM-HIGH** — chroma boost hits night neon/signs globally; not a §4.1 key but a visible night shift. Run **last**, A/B both day and night; skip if code-tint proposals (§4 #1-2) recover saturation first |
| 5 | `tonemapBlackLift` | 0.015 | **keep 0.015**; restore **0.02** only if night p5 crushes below baseline | Deliberate this-round contrast gain (sign depth); 0.015 vs §4.1 0.02 = ~1–2 level lower floor | LOW as-is (already shipped & measured); raising back to 0.02 = **FLAGGED** §4.1 move (safe direction: lifts night blacks) |
| 6 | `bldSplatTerrainOnly` | 0 | **1** (optional) | Latest `[BldSplatRoll]` still shows non-terrain detail rolls (`Gen_Log`→Detail_WoodVert etc.); bounds splat detail to terrain class | **MEDIUM** — changes night ground/foliage detail shading; not §4.1, but verify night foliage A/B; defer behind the yellow fix |
| 7 | `ivSaturation` | 0.02 | **0.30** | Dead-key hygiene (no shader consumer — `main_config.cpp:1085`, `postfx_ivgrade_draw.cpp`) | **None** (dead key) |
| 8 | `ivCurves` | 1.58 | **1.0** | Dead-key hygiene | **None** |
| 9 | `[SkyGfx] ambientMult` | 0.965 | **1.0** | Shadowed by `[Ped] ambientMult=1.0` (effective); aligns file to effective value | **None** (shadowed) |
| — | **Do NOT touch** | `tonemapOperator=0`, `tonemapAutoExposure=0` (RE5 R1-A), `tonemapMinExposure=0.15`, `tonemapCurveLows=0`, `tonemapCurveMid=0.5`, `tonemapAdaptSpeed=0.12`, `tonemapKeyStrength=1`, `tonemapMaxExposure=1.0`, `bloomIntensity=0.12`, `bloomThreshold=1.8`, `ivBloomIntensity=0.04`, `vcsTrails=0`*, `grainIntensity=0.008`, `caIntensity=0.01`, `godRaysExposure=0.0015`, `heightFog*=.0018/.5/0`, `pbrIblAmbientWeight=0.5`, `ivVignetteIntensity=0.08`, `ambientFloor=0.092`, `pbrAmbientFloor=0.135`, `ivGradeMask=122`, `ivGamma=1.0` | — | §4.1 accepted-night / applied-and-measured recs / RE5 R1-A. Bloom trio shows **no** over-bloom (clip85 ≈ 0.2 %) — do not re-raise | — |

\* `vcsTrails=0` is a **already-moved** §4.1 key (was 1): night A/B for lost trail glow is
mandatory on the final launch; fallback if night regresses = restore `1` +
`trailsIntensity 38→18` (`building-sky-consistency.md:288`).

Sequencing: apply 7-9 immediately (zero visual risk) → relaunch post-P0 build → re-measure
day clear-weather → decide 1-2 (sign-off) → decide 3 only if flatness persists → 4 last
(only if saturation still short) → 6 after yellow fix.

---

## 4. Code-level proposals (PROPOSALS ONLY — no edits made)

1. **`shaders/include/Tonemap.hlsli:393-412` — `FilmicGrading`**: halve warm-shadow /
   warm-highlight weights (`shadowFactor*0.3` → `*0.15`, `highlightFactor*0.2` → `*0.10`)
   and highlight desat (`*0.2` → `*0.10`). Targets the pale warm sky + low sky saturation
   (§1b) and the global warmth noted in `tonemap-config-ref-match.md` §3.3. Night impact:
   mild (acts on pixel luma; night frames mostly shadow-side) — verify night/dusk A/B.
2. **`src/render/postfx_colourfilter_modern.cpp:224` — `TINT_STRENGTH` base `0.35` →
   ~0.22** (the Overcast A4 gate at `:234` already reduces it to 0.15 under full gate; the
   base still multiplies the whole frame by the warm timecycle CF hue on clear days —
   logged `r=1.040 g=0.960 b=0.809`). Night risk: small (tint also applies at night; A/B).
3. **`src/core/main_config.cpp:1710`** — fresh modern-INI default
   `tonemapAutoExposure` `legacyIni ? 0 : 1` → **0** (RE5 R1 option A alignment; shipped
   path unchanged, receipts `[Tonemap-L1] auto=0` must stay).
4. **`src/core/main_config.cpp:2243` + `:3144`** — fresh-INI `tonemapBlackLift` default
   `0.0` → `0.015` (matches live deliberate value so fresh installs don't drift).
5. **`src/core/presets_table.cpp:106-116` (preset row 14)** — `envMapSize` 256 → **512**,
   `envMapFarClipMult` 1.0 → **2.0** (old-ref defaults; belt-and-braces if an INI edit ever
   logs `[PresetOwn] ignored` instead of `[PresetOverride]`).
6. **`src/render/postfx_ivgrade_draw.cpp:40-43` / `src/core/main_config.cpp:2113-2118`** —
   remove `ivSaturation`/`ivCurves` from parse/save, or wire a real stage; today they are
   dead fields that invite false tuning.
7. **`src/render/postfx_atmos.cpp:215,268`** — optional `heightFogMaxFrac` config key
   (0..0.15) replacing hard `kFogMax=0.15`, only if dusk haze needs finer matching after
   the density change.
8. **`src/render/buildingPipe.cpp:690-835` (yellow detector)** — `yellowDay` never fired
   while palms visibly render yellow (`yellow_check.png`; `yellow=0` ×16): classification
   coverage gap. Extend the scan to the residual asset class (`vegaspalm01_128`,
   `planta256`, `kb_ivy2_256`, `veg_bevtreebase`). **Bug lane, not a grading tune** —
   must close before "done".
9. **Cutscene exposure (measurement first)** — `postfx_colourfilter_modern.cpp:660` pin
   `exp=baseExposure` (=0.797 here) yields cutscene p50 177 (washed). The pin is deliberate
   policy (intro-flash determinism, `intro-flash-exec-postfx.md`); proposal is **only** to
   measure 2-3 cutscenes post-P0 and, if the user calls it washed, add a bounded park (e.g.
   clamp outdoor cutscene exposure ≤ ~0.6) as a separate signed-off change. If `CurveHighs`
   (§3 #3) is adopted, clamp `curveHighs=0` while `PostFxCutsceneActive()`.

---

## 5. Definition of done — one final launch checklist

**Pre-launch (build lane, not this lane):**
- [ ] Build + deploy the in-tree `src/render/postfx_radiosity.cpp` (01:59) repair; relaunch
      and require `composite RT bind failed`=0, `[GUARD FAULT]`=0, `[RadComp] fails=0
      iters=4`, `[UISkin] radar draw RT=` = camera raster, fps tail back to ≥30
      (`final-receipt-reconciliation.md` §Top1). **All grading judgements below are invalid
      until this passes** — the measured session had radiosity composites skipped 23,567×.
- [ ] Apply only the §3 rows the user signed off; mirror to `configs\LA 1992.ini`; `cmp`
      both files → identical.
- [ ] RE5 R1 option A present in the build; `[Tonemap-L1] auto=0` on boot.

**Capture set (one session, ~15 shots, clear weather where possible):**
- [ ] Day clear-noon LS street + highway (match day1/day2): global mean **75–95**, p95
      **≥115**, std **≥30**, sky sat **≥0.55** / R−B **≤−70**, clip85 <1 %, crush <10 %.
- [ ] Desert/beach (match desert1/2): sand m **≥85**, sat **≥0.40**, warm R−B ≥+40.
- [ ] Dusk (match dusk refs): global mean **54–65**, R−B **+5…+15** (sky warm, ground near
      neutral — no global sepia veil), p95 ≤~150.
- [ ] **Night exterior + interior (accepted baseline)**: p5 ≥ ~8 (compare against
      `.bak_bldsky_20261227` night batch), no new crush on streets/tunnels; bloom unchanged
      (`threshold=1.80 intensity=0.12` receipts); **`vcsTrails=0` trail-glow A/B** (fallback
      `1` + `trailsIntensity=18`); **`blackLift .015` p5 vs .02 baseline**; if §3 #1/#2
      applied → night car-reflection A/B; if §3 #3 applied → night sign/headlight A/B.
- [ ] Cutscene/intro: `cutscene exposure pinned` receipts fire once; eyeball p50-177 wash
      accepted or logged as follow-up (§4 #9).
- [ ] **Yellow foliage visual A/B** at Beach/Grove palms (`vegaspalm01_128`, `planta256`,
      `kb_ivy2_256`): **zero** yellow fronds/trunk (`yellow_check.png` is the current
      failing baseline).
- [ ] Tunnel drive-through: current crush 30–53 % — must stay readable, else flag (no
      old-ref target exists).
- [ ] Receipts: `[Tonemap] VAL bl=0.015 exp≈0.39` gameplay, `[FX] Bloom … 1.80/0.12`,
      `[RadOut] path=PS`, `[PresetOverride]` rows match signed-off §3 edits, `[Overcast]
      gate≤0` on clear day, `[SMAA-DIAG]`, **0 ERROR / 0 WARN**, clean `[PROBE] TERM code=0`.
- [ ] Stat-diff vs this report's NEW group: mean ↑ into 75–95, p95 ↑ ≥115, std ↑ ≥30,
      sky sat ↑ ≥0.55, clip85/crush unchanged (±noise).

**Decision gates:**
- [ ] Any §4.1 night-baseline key moved (`envMapSize`, `envMapFarClipMult`,
      `tonemapCurveHighs`, already-moved `vcsTrails`/`tonemapBlackLift`) carries an explicit
      user sign-off + night A/B receipt in the final report.
- [ ] If flatness persists **after** P0 repair + clear-weather re-measure → adopt §3 #3
      (`CurveHighs +0.05`) as the highest-lever remaining change; otherwise leave curves at
      identity (= baseline).
- [ ] Saturation still short after §4 #1-2 → §3 #4 (YCbCr) last; otherwise skip.
- [ ] Yellow fix (bug lane) closed; P0 counters at zero; then declare grading/tonemap
      **done** — no further palette tuning without a new measured regression.

Fix type: analysis (grading/tonemap finish plan) | Duration: ~40m (read-only PIL/numpy measurement, contact-sheet review, INI/log/report cross-check) | Files: docs/reports/grading-tonemap-finish.md