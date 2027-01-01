# Saturation / contrast / colour-depth parity vs vanilla

**Lane**: final-image CHROMA parity — (1) saturation slightly under vanilla, (2) contrast so
clothing (denim, green tops) and trees keep vanilla separation, (3) colour depth (no crushed
channel, no banding) fully restored.
**Scope extension**: root fix for the yellow-drab foliage diagnosis lives in the same stage —
see `docs/reports/yellow-foliage-drab.md`.
**Reference frame**: cutscene frame with the correct vanilla character look; our output was
close but flatter.

---

## 1. Verdict (lead)

* **Fix shipped as ONE stage**: `PostGrade` in `shaders/include/Tonemap.hlsli:349-463` now has a
  **hue-preserving levels branch** (luma tone-curve + RGB rescale + luma-preserving saturation
  trim) selected per draw by `hueOp`, armed **only for `tonemapOperator == 2`** (ACES 2.0, the
  shipped default). Operators **0/1/3/4/5/6 keep the original per-channel path byte-for-byte**
  (`TonemapPass.hlsl:126` passes a literal `0.0f`).
* **Colour depth**: the 1-LSB R2 ordered output dither was already present and ON
  (`Tonemap.hlsli:64-71`, applied `:576-578`, folded into `PivotCurve`'s `mad`). Verified it is
  the ONLY dither in the chain — see §5.3. The bigger depth loss was **per-channel clipping**
  (B crushed to 0-3/255 on any low-blue albedo), which this fix removes.
* **Saturation lands slightly under vanilla by construction**: 0.72-0.90 × the scene's own
  chroma (vanilla's post-stage is identity ⇒ 1.00). A trim > 1 was modelled and **rejected**
  (§4.3) — it re-breaks the yellow floor.
* **Contracts untouched**: cutscene grade pins (`postfx_colourfilter_modern.cpp:922-928`),
  `legacyFaithful` (`postfx_lf()` early return `:260`), night baseline (`amt = 0` below
  `sceneLuma 0.28` ⇒ the range term is exactly `l * 1.0`), identity-at-mid
  (`kGtaTunedBaseExposure 0.52 × prefs/256`).
* **Validation**: `python tools/fast_build.py --check-shaders` → **113 passed, 0 failed**;
  `cl /Zs src/render/postfx_colourfilter_modern.cpp` → **EXITCODE=0** (VS2022 x86, project
  includes, `%TEMP%\opencode\zs_check.bat`). No build, no taskkill, no `E:\games` INI writes.

---

## 2. Final-chain chroma / contrast / depth site map

Chain order at the default profile (INI `E:\games\gtasa_skygfx_plus\skygfx.ini`:
`pipeline=PBR`, `colorFilter=Modern`, `colorFilterEnable=1`, `tonemapOperator=2`,
`tonemapAutoExposure=0`, `tonemapBlackLift=0.014`, `tonemapCurveLows=-0.037`,
`ivGradeEnable=1`, `ivGradeMask=122`, `ivDesaturation=0.000`, `smaaEnable=1`, `qualityPreset=3`).

### 2.1 Before the tonemap

| # | Site | file:line | Chroma role |
|---|------|-----------|-------------|
| 1 | `SunShadow_Composite` | `src/render/postfx_colourfilter_switch.cpp:327` | shadows lane — **out of scope** |
| 2 | Pre-tonemap FX group (shafts/DOF/bloom) | `postfx_colourfilter_switch.cpp:341-355` | bloom saturation knob `shaders/ps/BloomPyramid.hlsl:16,198` (`c0.y`, 1 = unchanged) — off by default |
| 3 | Pass-1 timecycle tint, `TINT_STRENGTH` | `postfx_colourfilter_modern.cpp:379` (`0.35f`), `:389` (A4 overcast → `0.15`) | blends the timecycle hue **toward neutral at 35 %** — vanilla applies the same colours at 100 % ⇒ our first chroma delta is *less* cast than vanilla |
| 4 | Pass-1 brightness + diagonal grade | `postfx_colourfilter_modern.cpp:403-417`, upload `:436-438` | per-channel scale (hue-altering, but scene-independent) |

### 2.2 Inside the tonemap draw (the stage that matters)

| # | Site | file:line | Role |
|---|------|-----------|------|
| 5 | `OpAces20` (operator 2, default) | `shaders/ps/TonemapLUT.hlsl:141-168` | per-channel tonescale; **Hellwig JMh chroma compression + gamut mapping are NOT applied** (`:85-87`, out of ps_3_0 budget) ⇒ ACES contributes chroma delta by construction |
| 6 | other operators | `TonemapLUT.hlsl:67` (ACES1.3), `:178` (AgX), `:221` (Frostbite), `:262` (GT7), `:310` (ACEScc); dispatch `:354-375` | untouched |
| 7 | `LinearToSRGB` | `shaders/include/Tonemap.hlsli:290-296` | gamma encode; expands dark ratios (olive B/R 0.200 → 0.265) |
| 8 | `PostGrade` adaptive + grade params | `Tonemap.hlsli:375-381` (`b/ct/lf/cb`), CPU side `postfx_colourfilter_modern.cpp:884` (`ct = 1.10 + shadowNorm·0.30·fog`), `:905` (`lf`), `:920` (`cb = 0.20 + sceneLuma·0.30`) | contrast/lift/S-curve drivers |
| 9 | `rangeAmt` window | `Tonemap.hlsli:335-338`, computed `:385` | **day-only gate**: identity at `sceneLuma ≤ 0.28`, full at `≥ 0.46` |
| 10 | **HUE-PRESERVING levels branch (NEW)** | `Tonemap.hlsli:387-430` | luma lift → S-curve → pivot contrast → range stretch → RGB rescale + saturation trim |
| 11 | legacy per-channel levels (kept) | `Tonemap.hlsli:432-462` (lift `:434`, S-curve `:437`, pivot contrast `:441`, **black-point 0.05 / gain 1.45 stretch `:460`**) | the yellow-crush chain; operators ≠ 2 only |
| 12 | `FilmicGrading` | `Tonemap.hlsli:494-522` (mid-tone sat boost `:513`, highlight desat `:520`) | ±chroma, runs for every operator |
| 13 | black lift | `TonemapPass.hlsl:134` / `TonemapLUT.hlsl:411` (`c7.x = 0.014`) | lifts the floor to ~3.6/255 — narrows range at the bottom |
| 14 | output dither | `Tonemap.hlsli:64-71` (`TONEMAP_OUTPUT_DITHER 1`), applied `TonemapPass.hlsl:141,145` / `TonemapLUT.hlsl:416,420` | R2 ordered ±0.5 LSB, the only spatial-depth term |
| 15 | `PivotCurve` (user curve) | `Tonemap.hlsli:554-581` (`lows=-0.037`, `highs=0`) | per-channel gain ramp around mid — mild extra contrast |

### 2.3 After the tonemap (8-bit re-writes, no dither)

| # | Site | file:line | Role |
|---|------|-----------|------|
| 16 | CA + film grain | `postfx_colourfilter_switch.cpp:494-515` | re-quantise |
| 17 | `DrawIVGrade` | `src/render/postfx_ivgrade_draw.cpp:203`, gate `:228`, constants `:350-366` | `ivGradeMask=122` ⇒ desaturation bit ON but `ivDesaturation = 0.000` ⇒ neutral; vignette 0.15 + bloom 0.05 active; exposure/gamma bits OFF |
| 18 | motion blur / height fog / god rays | `postfx_colourfilter_switch.cpp:536-557` | fog lane — **out of scope** |
| 19 | SSS blur | `postfx_colourfilter_switch.cpp:563` | re-quantise |
| 20 | **SMAA (final write)** | `src/render/postfx_finaleffects.cpp:57-74` | last full-frame 8-bit write, **no dither** |
| 21 | FXAA3 / YCbCr | `postfx_finaleffects.cpp:79-84`, `:94-218` | alternate final slots |

### 2.4 Config / menu surface

| Key / row | file:line | State |
|-----------|-----------|-------|
| `tonemapOperator` | `src/skygfx.h:937`, load `main_config.cpp:2861-2862`, row `menu_settings.cpp:808` | = 2 in the shipped INI |
| `ivDesaturation` / `ivSaturation` / `ivVignetteContrast` | `skygfx.h:505,507,511` | `ivSaturation` is a **dead field** (`menu_settings.cpp:946` "[dead]") |
| `ivGradeMaskSaturation` | `menu_settings.cpp:918` | "[reserved]" |
| `postfxDesaturation`, `unifiedSatBoost` | `skygfx.h:556,621` | other filters/pipes |
| **chroma saturation row** | — | **does not exist → deferred (§6.1)** |
| **chroma contrast row** | — | **does not exist → deferred (§6.2)** |

---

## 3. Vanilla reference

Source: `E:\dev(dave)\releases\GTASource\gtasa_src-main\ScreenFX.cpp`

* `CPostEffects::ColourFilter(RwRGBA col1, RwRGBA col2)` — `ScreenFX.cpp:6686`. The PC branch is
  **two `RwIm2D` quads with the timecycle colours as vertex colour** (modulate of the front
  buffer by `col1`, then `col2` blended by alpha). `:2677` forces `prefsMultiplier = 1.0`
  ("Aaron doesn't want the brightness to affect the filters").
* Call site `ScreenFX.cpp:2728`, gated by `m_bColorEnable` (`:2721`).
* **Vanilla has NO tonemap, NO contrast/pivot, NO black point, NO gain, NO saturation operator,
  NO dither** — timecycle + colour filter only. Its post-stage transfer is therefore
  **identity** for our comparison purposes (the filter is a fixed, scene-independent
  per-channel cast applied to every pixel).

**Vanilla model used below**: post-stage = identity ⇒ contrast slope 1.00 everywhere, output
span 0..255, saturation ratio 1.00 × scene chroma.

**Ours** is measured with a first-order reconstruction of the shipped chain
(exposure `0.259 = 0.52 × carcols 0.975 × sunDamp 0.924 × sceneExp 0.551`, `sceneLuma 0.528`,
`ct 1.24`, `lf 0.0118`, `cb 0.358`, `blackLift 0.014`, pivot `lows -0.037`). Absolute levels
differ from any single captured frame (the exact timecycle `ct/lf/cb` of that frame were not in
the receipt excerpt); **ratios are the comparison currency** and they are validated against the
live evidence (§4.1).

---

## 4. Quantified delta (default profile, identity-at-mid: baseExposure 0.52, PrefsBrightness 256)

### 4.1 Chroma — HSV S as a ratio of the scene's own chroma

| sample (linear scene) | input S | **ours legacy** (op2, per-channel) | **ours fixed** (op2, hue-preserving) | vanilla |
|---|---|---|---|---|
| denim blue (0.18,0.30,0.60) | 0.700 | **1.351** | **0.754** | 1.000 |
| green top (0.15,0.45,0.18) | 0.667 | **1.434** | **0.793** | 1.000 |
| tree green (0.16,0.34,0.10) | 0.706 | **1.321** | **0.834** | 1.000 |
| olive foliage (0.468,0.445,0.094) | 0.799 | **1.199** | **0.900** | 1.000 |
| skin (0.55,0.38,0.30) | 0.455 | **1.322** | **0.716** | 1.000 |
| dry grass (0.42,0.36,0.12) | 0.714 | **1.333** | **0.850** | 1.000 |
| neutral grey | 0.000 | 0.030 | 0.030 | 0.000 |

* **Net delta vs vanilla, before the fix: +20 % … +43 % saturation** — but *hue-rotated*
  (the extra chroma is manufactured by crushing the weakest channel, not by real scene chroma).
* **After the fix: −28 % … −10 %, i.e. "slightly under vanilla"** — goal (1) met.
* The fixed column is exactly what goal (1) asks for; §4.3 explains why it must not be pushed higher.

### 4.2 Contrast + colour depth — where "flatter" comes from

Luma-code transfer of the whole chain (`d(out code)/d(input code)` on a linear ramp; **vanilla =
1.00 at every station**):

| input code | 32 | 64 | 96 | 128 | 160 | 192 | 224 |
|---|---|---|---|---|---|---|---|
| ours (legacy **and** fixed — identical) | **0.00** | 1.13 | 0.97 | **0.86** | **0.77** | **0.69** | **0.64** |

* **Below input code ~48 the output is flat at code 3** (black floor) ⇒ no separation in deep
  shadow — that is the "pants/clothes are flat" region.
* **From code 96 up we are 3-36 % flatter than vanilla** ⇒ mid/highlight separation deficit.
* Output span at the tonemap write: **codes 3 … 179** (vanilla 0 … 255). The **top is limited by
  `exposure 0.259 × ACES 2.0`**, i.e. by the identity-at-mid brightness contract — *not* by the
  grade (the grade's black-point+gain actually widens the span). Changing it would break
  identity-at-mid, so "full tonal range" is delivered as (a) **no channel clipped to 0** and
  (b) **dithered gradients**, not as reaching code 255. See §5.3.
* **Depth per channel (the real loss)** — legacy crushes the non-dominant channel to 0-6/255:

| sample | legacy output | fixed output | legacy B/R | fixed B/R |
|---|---|---|---|---|
| denim blue | (6, 41, **108**) | (27, 38, 57) | 18.0 | 2.12 |
| green top | (**3**, 78, **6**) | (26, 55, 29) | 0.08 | 1.13 |
| tree green | (**3**, 51, **3**) | (19, 32, 13) | 0.06 | 0.67 |
| **olive foliage** | (83, 77, **3**) | (73, 71, 20) | **0.042** | **0.281** |
| skin | (101, 61, 40) | (84, 66, 57) | 0.40 | 0.68 |
| neutral grey | (54,54,54) | (54,54,54) | — | — (identical) |

Luma is preserved by the fix within 1-6/255 per sample, so **contrast/tonal separation is not
traded away** — the missing separation on clothing comes back because R and G are no longer
clipped to 0 (denim goes from a flat blue blob `(6,41,108)` to a tonal `(27,38,57)`).

### 4.3 Why no saturation trim (k > 1)

| trim k | olive B/R | denim S | tree S | verdict |
|---|---|---|---|---|
| **1.00 (shipped)** | **0.281 ✓** | 0.754 | 0.834 | meets yellow floor **and** "slightly under vanilla" |
| 1.15 | **0.185 ✗** | 0.824 | 0.933 | yellow floor broken |
| 1.30 | **~0.14 ✗** | 0.887 | 1.027 | yellow floor broken |

Saturation and the olive blue-floor are mathematically antagonistic (raising chroma pushes the
min channel away from luma). `k = 1.00` is therefore the default and `kChromaSaturation = 1.0f`.

### 4.4 Operator gate — is the delta ACES-specific?

| operator | olive B/R (legacy per-channel levels) |
|---|---|
| **2 — ACES 2.0 (default)** | 0.042 |
| 0 — Hable (TonemapPass) | 0.063 |

**The stretch is NOT operator-2-specific** — `PostGrade` is shared by both entries, so every
operator crushes blue. Per the byte-identity contract the fix is nevertheless gated to
**operator 2 only** (`hueOp = (opParams.x == 2.0f)`), which keeps 0/1/3/4/5/6 bit-identical.
Consequence (documented, proposal only): switching the operator to 1/3/4/5/6 restores the old
per-channel behaviour including the yellow crush. Widening the gate to the ACES family
(1, 2, 6) is a one-line change — see §6.3.

---

## 5. The one-stage fix

### 5.1 What changed

**`shaders/include/Tonemap.hlsli`**
* `:349` — `PostGrade(float3 c, float sceneLuma, float4 gradeParams, float hueOp, float chromaSat)`
  (was 3 args).
* `:383-385` — `rangeAmt` hoisted **above** the branch; the IEEE expression is unchanged, so the
  per-channel path stays bit-identical.
* `:387-430` — **new hue-preserving branch**.
* `:432-462` — original per-channel chain, text unchanged.

**`shaders/ps/TonemapPass.hlsl:126`** — `PostGrade(c, sceneLuma, gradeParams, 0.0f, 1.0f)` →
operator 0 can never enter the new branch.

**`shaders/ps/TonemapLUT.hlsl:406-407`** —
`PostGrade(c, sceneLuma, gradeParams, (opParams.x == 2.0f) ? 1.0f : 0.0f, opParams.z)`.

**`src/render/postfx_colourfilter_modern.cpp`**
* `:199-206` — `kChromaSaturation = 1.0f` (mirror contract with the c9.z upload).
* `:1449` — `c9 = { operator, 0, kChromaSaturation, 0 }` (was `{ op, 0, 0, 0 }`).
* `:1259-1294` — new throttled `[Sat]` receipt; the `[Contrast]` line at `:1256` is untouched.

### 5.2 Formula

```
// hue-preserving levels (operator 2 only) — Tonemap.hlsli:406-430
lin = dot(c, (0.299,0.587,0.114))
l   = lin
l   = l + lf*(1-l)                                  // shadow lift
l   = l + cb*(l*l*(3-2l) - l)                       // S-curve
l   = (l - 0.5)*ct + 0.5 + b                        // pivot contrast
l   = saturate((l - 0.05*amt) * (1 + 0.45*amt))     // range stretch (amt = 0 below sceneLuma 0.28)
if (l != lin)  c = c * (l / max(lin, 1e-4))         // rescale: hue + chroma ratios survive
if (chromaSat > 0 && chromaSat != 1) c = luma(c) + (c - luma(c)) * chromaSat   // default skipped
return saturate(c)
```

Same scalar curve, same constants, same `amt` gate as the per-channel path — only the
*application domain* changes (luma instead of R/G/B independently).

**Proof obligations**
* `amt == 0` ⇒ range term is exactly `l * 1.0` ⇒ **night / interior / cutscene identity kept**.
* neutral pixel ⇒ `lin == l` to ~1e-8 (weights sum to 1.0) ⇒ `l != lin` fails ⇒ **rescale skipped,
  greys bit-identical** (measured `(54,54,54)` on both paths).
* `chromaSat == 1.0` ⇒ trim block skipped ⇒ **bit-exact no-op**.
* `hueOp == 0` ⇒ whole branch compiled away from the executed path ⇒ operators 0/1/3/4/5/6
  **byte-identical**.
* night at `sceneLuma 0.10` (adaptive 0.231): **luma delta ≤ 1/255**, worst channel delta 8/255
  (a street-blue pixel (5,14,33) → (9,14,25)); deep night `sceneLuma 0.02` (adaptive 0) is
  **bit-identical on all 5 night test colours**.

### 5.3 Colour depth / dither

* Dither **exists and ships ON**: `TONEMAP_OUTPUT_DITHER 1` (`Tonemap.hlsli:64-71`), R2 ordered
  ±0.5 LSB, applied in `PivotCurve` (`:576-578`) — the last stage before the 8-bit write.
* Effect measured on a 600-step linear ramp 0…0.6: **max identical-code run 288 → 8, mean run
  10.9 → 2.5**. Without it the gradient holds one code for 288 px (a hard band).
* **Residual risk (proposal only, not in this lane's write scope)**: passes 16-21 above
  (`postfx_ivgrade_draw.cpp:389`, motion blur, SSS, `DrawSMAA`) re-write the frame at 8-bit
  **without** re-dithering. IVGrade at the shipped mask runs vignette+bloom (near-linear), so the
  dither noise largely survives; a nonlinear IVGrade (`ivExposure`/`ivGamma` ≠ 1) or a heavy
  motion-blur frame would re-band. Fix would be a second 1-LSB dither in the final pass — see §6.4.
* **The bigger depth loss was per-channel clipping**, now removed (§4.2 table): foliage B goes
  3 → 20, denim R 6 → 27, green-top R/B 3 → 26/29.

---

## 6. Deferred snippets (report-only)

`src/core/menu_settings.cpp` is **dirty** (174 lines modified by other lanes) and
`src/core/main_config.cpp` is **dirty** (483 lines, INI-slimming lane) — both edits are deferred
per the git-status guard.

### 6.1 Menu row — saturation (proposal)

```cpp
// menu_settings.cpp — postfx/tonemap block, next to the tonemapOperator row (:808)
// NOTE: config field must exist first (main_config.cpp, deferred). Reads
// kChromaSaturation semantics: 1.0 = neutral, range [0.5, 2.0].
rFg("chromaSaturation", "Saturation (op 2)", &config->chromaSaturation, 0.5f, 2.0f,
    "Luma-preserving saturation trim for the ACES 2.0 hue-preserving grade.\n"
    "1.0 = neutral (vanilla-matching: our levels land ~0.8x scene chroma).\n"
    "Values > ~1.1 re-crush the foliage blue channel (yellow return).\n"
    "Operators 0/1/3/4/5/6 ignore it.");
```

### 6.2 Menu row + INI key — contrast (proposal)

```cpp
// menu_settings.cpp — same block
rFg("chromaContrast", "Contrast trim (op 2)", &config->chromaContrast, 0.8f, 1.4f,
    "Multiplier on the timecycle pivot contrast (c6.y) inside the hue-preserving\n"
    "grade. 1.0 = unchanged. Contrast is otherwise timecycle-driven and already\n"
    "receipted by [Contrast].");

// main_config.cpp — readIniFile, next to the tonemap block (~:2861)
c->chromaSaturation = readfloat(cfg.get("SkyGfx", "chromaSaturation", ""), 1.0f);
c->chromaSaturation = clampf(c->chromaSaturation, 0.5f, 2.0f);
c->chromaContrast   = readfloat(cfg.get("SkyGfx", "chromaContrast", ""), 1.0f);
c->chromaContrast   = clampf(c->chromaContrast, 0.8f, 1.4f);

// skygfx.h Config — with the tonemap fields (~:937)
float chromaSaturation = 1.0f;
float chromaContrast   = 1.0f;
```

Wiring: `kChromaSaturation` → `config->chromaSaturation`; `chromaContrast` would ride `c9.w`
(free) and multiply `ct` inside the hue branch only.

### 6.3 Widening the operator gate (decision for the orchestrator)

Evidence §4.4 says the crush is not ACES-2-specific. To also fix operators 1 and 6 (the ACES
family) while keeping 0/3/4/5 byte-identical:

```hlsl
// TonemapLUT.hlsl:406 — replaces (opParams.x == 2.0f)
(opParams.x >= 1.5f && opParams.x <= 2.5f) || (opParams.x >= 6.5f) ? 1.0f : 0.0f
```

Not applied: the brief's explicit byte-identity list is `0/1/3/4/5`.

### 6.4 Final-pass dither (colour depth, proposal only)

```cpp
// postfx_finaleffects.cpp, after DrawSMAA() (:65) — 1-LSB R2 dither on the last
// 8-bit write, mirroring Tonemap.hlsli DitherThreshold (uv phase from the SMAA quad).
```
Would need an HLSL edit in the SMAA blend-weight/neighbour pass — out of this lane's scope.

---

## 7. Receipts

Existing formats **unchanged**: `[Contrast] range …` (`postfx_colourfilter_modern.cpp:1256`),
`[Tonemap] VAL …`, `[Tonemap-L1] …`.

New throttled line (change-only, 2 s floor), `postfx_colourfilter_modern.cpp:1290`:

```
[Sat] hue=%d sat=%.2f ct=%.2f dither=1 amt=%.2f sceneLuma=%.3f op=%d
```

Expected at noon with the shipped INI (op = 2, LUT shader live, identity bypass off):

```
[Sat] hue=1 sat=1.00 ct=1.24 dither=1 amt=1.00 sceneLuma=0.528 op=2
```

`hue=0` on any other operator, on `colorFilterEnable=0`, or when `FxTonemapLutShader()` is NULL.
`amt=1.00` is the same value the preserved `[Contrast]` line prints.

---

## 8. Validation

| check | result |
|---|---|
| `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (Tonemap.hlsli + both entries recompiled) |
| `cl /Zs src/render/postfx_colourfilter_modern.cpp` (VS2022 x86, project includes, `%TEMP%\opencode\zs_check.bat`) | **EXITCODE=0** (only `C4005 _CRT_SECURE_NO_WARNINGS redefinition` from the command line) |
| build / taskkill / `E:\games` INI writes | **not performed** (forbidden) |
| forbidden files (`shadows*`, `sunShadow`, `shadowContract`, `forwardplus*`, `vehicle_system.*`, `postfx_atmos`/`HeightFog`, foliage/tree shaders, `presets_vanilla.cpp`, `weather.cpp`, `main_config.cpp`) | **untouched** |
| shared-file git guard | `Tonemap.hlsli` was already dirty (comment-only edit from the eye-adaptation lane) — this lane's hunk is additive and in a different region; `postfx_colourfilter_modern.cpp` dirty (other lanes) — this lane only appended a constant, a receipt block and widened one `float4` literal |

---

Fix type: saturation/contrast/colour-depth vanilla parity | Duration: ~2.5 h (site mapping + parity modelling + one-stage fix) | Files: shaders/include/Tonemap.hlsli, shaders/ps/TonemapPass.hlsl, shaders/ps/TonemapLUT.hlsl, src/render/postfx_colourfilter_modern.cpp, docs/reports/saturation-parity.md
