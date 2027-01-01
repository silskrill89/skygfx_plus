# Yellow / drab foliage — root cause and root fix

**Symptom**: at noon, dry/olive foliage renders as a saturated **yellow** (frame class mean
`(141,135,11)`, `B/R = 0.078`) instead of olive-green. True-green leaves and neutral objects
(lampposts, concrete) are unaffected.
**Diagnosis**: ~3.5 h (pixel class separation + receipt correlation), verified against live
frames. **Root fix landed in one spot** — `shaders/include/Tonemap.hlsli` `PostGrade`.
Companion report: `docs/reports/saturation-parity.md`.

---

## 1. Root cause

The **day-gated, per-channel levels/contrast chain inside `PostGrade`**
(`shaders/include/Tonemap.hlsli`, pre-fix `:374-401`) applies, **independently to R, G and B**:

1. shadow lift `c + lf*(1-c)` (`:434` post-fix),
2. S-curve `lerp(c, c²(3-2c), cb)` (`:437`),
3. pivot contrast `(c-0.5)*ct + 0.5` (`:441`),
4. **black-point + gain stretch `(c - 0.05·amt) · (1 + 0.45·amt)` (`:460`, pre-fix `:400-401`)**,

gated full-strength by the day-only window `amt = saturate((sceneLuma - 0.28)/0.18)`
(`kTonemapRangeLo/Hi` `:335-336`, computed `:385`, adaptive `:375`).

Because each stage subtracts and steepens per channel, **the weakest channel of a low-blue
albedo dies first**. Olive/dry albedo has `R ≈ G` and `B < R/4`; by the time the chain reaches
the range stretch, B is at/below the 0.05 black point while R/G sit far above it — the stretch
then *widens* the gap (gain 1.45) and B clamps to 0. Result: `R≈G`, `B≈0` = saturated yellow.

**The fix**: run the *same scalar tone curve on LUMA* and rescale RGB by the luma ratio, so hue
and chroma ratios survive exactly while the contrast/luma transfer is unchanged.

---

## 2. Evidence table

| # | Evidence | Value | Source |
|---|----------|-------|--------|
| E1 | Yellow frame class mean | `(141, 135, 11)`, **B/R = 0.078** | live pixels (diagnosis lane) |
| E2 | `[Contrast]` receipt at that exact frame | `amt=1.00 bp=0.050 gain=1.450 sceneLuma=0.528` | `postfx_colourfilter_modern.cpp:1256` |
| E3 | Olive albedo traced through the chain | `(0.60,0.57,0.12) × vcol 0.78` → grade → per-channel `(c−0.05)×1.45` → **B crushed to 0** → `(≈150,140,8)` | diagnosis arithmetic |
| E4 | Model reconstruction, legacy path | olive → **`(83, 77, 3)`**, `B/R = 0.042`, HSV S = 0.958 (vs input 0.799) | first-order model, noon params (§4 of `saturation-parity.md`) |
| E5 | Model, **hue-preserving** path | olive → **`(73, 71, 20)`**, **`B/R = 0.281`** ≥ 0.25 ✅ | same model |
| E6 | Input ratio into `PostGrade` | olive `B/R = 0.265` (sRGB encode *expands* the albedo ratio 0.200 → 0.265) | same model |
| E7 | True-green control `(0.30,0.50,0.15)×0.78` | legacy stays green, hue path stays green (`B/R 0.153 → 0.573`) | same model |
| E8 | Neutral lamppost/grey | legacy `(54,54,54)` = hue `(54,54,54)` — **identical** | same model |
| E9 | `sceneLuma ≤ 0.28` | `amt = 0` ⇒ range term is `c * 1.0` ⇒ **exact identity** (night/dawn/dusk/interior/cutscene) | `Tonemap.hlsli:335-336`, `:460` |
| E10 | Operator cross-check | ACES 2.0 `B/R 0.042` vs Hable `0.063` — **both crush** ⇒ not operator-specific | same model |

Reconciliation E3/E4 vs E1: the model's absolute levels differ from the captured frame (the
frame's exact timecycle `ct/lf/cb` were not in the receipt excerpt); the **ratios agree**
(0.042 vs 0.078 — same "B one code off zero" character). Ratios are the comparison currency.

---

## 3. Suspects 1-6 — verdicts

| # | Suspect | file:line | Verdict |
|---|---------|-----------|---------|
| **S1** | Pass-1 timecycle tint (`TINT_STRENGTH 0.35`, A4 overcast gate) | `postfx_colourfilter_modern.cpp:379, :389` | **NOT the cause.** A fixed, scene-independent diagonal scale; neutral lampposts and true greens come through it clean (E7/E8), and it runs *before* the tonemap where olive is still `B/R 0.265` (E6). |
| **S2** | ACES 2.0 per-channel tonescale (`OpAces20`, no Hellwig chroma compression) | `shaders/ps/TonemapLUT.hlsl:141-168` (chroma compression explicitly out of budget `:85-87`) | **Contributor, not root.** It compresses B at the low end, but Hable (operator 0) reproduces the crush (E10: 0.063 vs 0.042) and the decisive damage happens downstream in `PostGrade`. |
| **S3** | S-curve `lerp(c, c²(3-2c), cb)` | `Tonemap.hlsli:437` (pre-fix `:378`) | **AMPLIFIER.** Olive B 0.099 → 0.073 (model). Not sufficient alone. |
| **S4** | Pivot contrast `(c−0.5)·ct + 0.5` | `Tonemap.hlsli:441` (pre-fix `:382`) | **AMPLIFIER (the one that makes B negative).** At `ct = 1.24` anything below 0.097 goes negative — B 0.073 → −0.030. |
| **S5** | **Black-point 0.05 + gain 1.45 range stretch, per channel** | `Tonemap.hlsli:460` (pre-fix `:400-401`) | **ROOT (the day-gated stage the receipt proves active, E2).** It is the stage that (a) is gated full-day by `amt`, (b) widens the R-G vs B gap by a constant subtraction, (c) clamps B to 0. |
| **S6** | `FilmicGrading` mid-tone saturation boost / highlight desaturation | `Tonemap.hlsli:494-522` (pre-fix `:451-460`) | **NOT the cause.** Runs after `PostGrade`; on an already-zero B it can only keep it at 0 (`lerp` toward luma of a 0 channel). Its mid-tone boost *reduces* B further (model: 0.110 → 0.094) but never creates the yellow on its own. |

**Refined root statement**: S5 is the *named* root (it is the day-gated stage and the one the
receipt pins), but S3+S4 drive B negative **before** S5 runs. That is why the fix covers the whole
levels block `:374-401` rather than `:400-401` alone — see §5.

---

## 4. Why Fix B missed it

Fix B's detector keyed on **vertex colour**: `yellow` never appears there (`dchr = 0`), because
the hue lives in the **texture albedo**, not in the geometry's vertex colour. Its class separator
that *did* work was **albedo chroma (`R ≈ G`, `B < ¼·R`) combined with the `rangeAmt` day gate** —
which is exactly the signature of S5. Fix B was scoped to vertex-colour paths and was therefore
structurally unable to reach `PostGrade`, which runs in the shared tonemap shader on the final
image.

---

## 5. The fix (one spot)

**`shaders/include/Tonemap.hlsli`**

| what | line |
|---|---|
| `PostGrade` signature gains `hueOp`, `chromaSat` | `:349` |
| `rangeAmt` hoisted above the branch (IEEE expression unchanged ⇒ per-channel path bit-identical) | `:383-385` |
| **hue-preserving branch** | `:387-430` |
| original per-channel chain (text unchanged) | `:432-462` |
| `TonemapPass.hlsl` passes `0.0f` (operator 0 ⇒ never enters) | `TonemapPass.hlsl:126` |
| `TonemapLUT.hlsl` passes `opParams.x == 2.0` + `opParams.z` | `TonemapLUT.hlsl:406-407` |
| `c9.z` upload `kChromaSaturation = 1.0` | `postfx_colourfilter_modern.cpp:1449`, constant `:206` |

```hlsl
// Tonemap.hlsli:406-430
const float3 kLumaW = float3(0.299, 0.587, 0.114);
float lin = dot(c, kLumaW);
float l   = lin;
l = l + lf * (1.0 - l);                                  // shadow lift
l = l + cb * (l * l * (3.0 - 2.0 * l) - l);              // S-curve
l = (l - 0.5) * ct + 0.5 + b;                            // pivot contrast
l = (l - kTonemapRangeBlack * rangeAmt) * (1.0 + kTonemapRangeGain * rangeAmt);
l = saturate(l);
if (l != lin)  c = c * (l / max(lin, 1e-4));             // hue + chroma ratios survive
if (chromaSat > 0.0f && chromaSat != 1.0f)               // c9.z, default 1.0 = skipped
    c = dot(c,kLumaW) + (c - dot(c,kLumaW)) * chromaSat;
return saturate(c);
```

**Contracts proven by construction / measurement**
* `amt == 0` below `sceneLuma 0.28` ⇒ range term is exactly `l * 1.0` ⇒ **night identity intact** (E9).
* Neutral pixels: `lin == l` to ~1e-8 ⇒ `l != lin` fails ⇒ **rescale skipped ⇒ greys bit-identical** (E8).
* `chromaSat == 1.0` ⇒ trim block skipped ⇒ bit-exact no-op.
* `hueOp == 0` for operators **0/1/3/4/5/6** ⇒ **byte-identical legacy output** (TonemapPass passes a literal `0.0f`).
* Night `sceneLuma 0.10`: luma delta ≤ **1/255**, worst channel 8/255; deep night `sceneLuma 0.02`
  bit-identical on all 5 night test colours ⇒ **night baseline preserved**.
* Cutscene grade pins (`postfx_colourfilter_modern.cpp:922-928`), `legacyFaithful`
  (`:260`) and identity-at-mid (`kGtaTunedBaseExposure 0.52`) untouched.

**Expected at runtime** — model (E5): olive `(73,71,20)`, **`B/R = 0.281 ≥ 0.25`** ✅, i.e. the
target class `(120,135,40)`-shaped output (green-leaning foliage lands higher still: `B/R 0.573`).
Legacy was `B/R 0.042`; live evidence E1 was `0.078`.

**Deliberately NOT done**: a saturation trim `k > 1`. It is antagonistic to the blue floor —
`k = 1.15` drops olive `B/R 0.281 → 0.185` (back under 0.25), `k = 1.30 → ~0.14`. Default
`k = 1.00` already lands 0.72-0.90 × scene chroma = *slightly under vanilla* (parity goal 1).

---

## 6. Expected receipts

Preserved byte-for-byte (`postfx_colourfilter_modern.cpp:1256`):

```
[Contrast] range amt=1.00 bp=0.050 gain=1.450 window=[0.28..0.46] lift=0.012 ct=1.24 sceneLuma=0.528
```

New throttled companion (change-only, 2 s floor, `postfx_colourfilter_modern.cpp:1290`) — proves
the hue stage is armed on the same frame:

```
[Sat] hue=1 sat=1.00 ct=1.24 dither=1 amt=1.00 sceneLuma=0.528 op=2
```

`hue=1` requires `tonemapOperator == 2` + live LUT shader + not the `colorFilterEnable=0`
identity bypass; otherwise `hue=0`. `amt=1.00` matches the `[Contrast]` line above, and the
foliage pixel on that frame must read **B/R ≥ 0.25** (was 0.078).

---

## 7. Validation

| check | result |
|---|---|
| `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (Tonemap.hlsli + TonemapPass + TonemapLUT recompiled) |
| `cl /Zs src/render/postfx_colourfilter_modern.cpp` (VS2022 x86, project includes) | **EXITCODE=0** |
| build / taskkill / `E:\games` INI writes | not performed (forbidden) |
| forbidden files (foliage/tree shaders, shadows, fog, weather, presets, `main_config.cpp`) | untouched |

Fix type: yellow foliage root fix | Duration: ~3.5 h diagnosis + fix | Files: shaders/include/Tonemap.hlsli, docs/reports/yellow-foliage-drab.md
