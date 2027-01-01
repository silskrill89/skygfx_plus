# ACES 2.0 / ACEScc official alignment + settings exposure + eye-adaptation design

**Lane:** ACES official-doc alignment (3 scope messages: ACES 2.0 tone-mapping + settings, ACEScc + white point, eye-adaptation design)
**Write scope used:** `shaders/ps/TonemapLUT.hlsl`, `shaders/include/Tonemap.hlsli`, `src/core/menu_settings.cpp` (rows/enum-label only), `src/render/postfx_luminance.cpp`, `src/render/postfx_colourfilter_modern.cpp`, this report.
**Not touched:** `skygfx.ini` / any INI or config write, `gta_sa.set`, GTA memory, `main_config.cpp` (clamp follow-up §3.3), `TonemapPass.hlsl`, `menu_core.cpp`, `menu_sections.cpp`, operators 0/1/3/4/5 bodies, `tonemapAutoExposure=0` default path, cutscene pin, `legacyFaithful` (early-returns above every edit), receipt formats (`[Tonemap] VAL`, `[Contrast]`, `[EyeAdapt] mode`).
**Validation held:** `--check-shaders` **113 passed, 0 failed**; `cl /Zs` ×3 **exit 0** (§9). Game not built/launched (pid 9296, read-only logs).

---

## 1. Official docs read (authoritative quotes)

| # | URL | Key content used |
|---|---|---|
| D1 | https://docs.acescentral.com/system-components/output-transforms/technical-details/tone-mapping/ | ACES 2.0 tone-mapping requirements + function + preset values table (§2) |
| D2 | https://docs.acescentral.com/system-components/output-transforms/ | Rendering-Transform structure, ACES 1 vs ACES 2 terminology, Hellwig 2022 JMh (§2.4) |
| D3 | https://docs.acescentral.com/encodings/acescc/ | ACEScc encode/decode equations, AP1 primaries, Appendix B CDL (§3) |
| D4 | https://docs.acescentral.com/white-point/ | ACES white point x=0.32168 y=0.33767 derivation + scope statement (§4) |
| D5 | https://raw.githubusercontent.com/aces-aswf/aces-core/main/lib/Lib.Academy.Tonescale.ctl | OFFICIAL Academy CTL: `init_TSParams` / `tonescale_fwd` (§2.2) — the reference implementation of D1 |

(`…/output-transforms/technical-details/` itself 404s; D1 is the sub-page that resolves.)

### D1 — Tone-mapping (verbatim)

- Flow: `ACES RGB Input → ACES to JMh → Tonescale (J Only) → Chroma Compression (M Only) → Gamut Compression (J & M) → White Limiting → Display Encoding → Display RGB Output`.
- Requirements: "S-shaped: Tone scale shall have an 'S-shaped' curve with a toe and shoulder"; "Monotonic: … continuously increasing"; "Non-asymptotic"; "Continuity"; "Domain: Tone scale shall be defined for all float values"; "**Contrast**: Tone scale shall have a log-log slope (gamma) through 18% mid-gray **less than 1.55**, which was the mid-slope contrast in ACES 1"; presets for "48 nit cinema / 100 nit video / 108 nit Dolby Cinema / 1000 nit HDR".
- "The tone mapping function is based off a **Michaelis-Mentin** curve, and parameterized such that certain control values are derived from a single control parameter based on the peak luminance value."
- "In the display encoding step, the algorithm allows for a '**linear scale**' value, which is used to compress." (the official page text is truncated mid-sentence there — quoted as-is).
- Values table (peak-luminance rows × ACES-value columns 0 / 0.18 / 1.0 / 2.0, nits): row **100** = 0.000 / **10.000** / **45.757** / **63.988**; row **500** = 0.000 / 13.193 / 89.098 / 158.949; row 1000 = 0.000 / 14.512 / 106.564 / 205.783; row 2000 = 0.000 / 15.747 / 121.664 / 248.779; row 4000 = 0.000 / 16.824 / 133.883 / 284.433.

### D2 — Output Transforms structure (verbatim)

- Rendering Transform progression: `ACES to JMh → Tonescale (J Only) → Chroma Compression (M Only) → Gamut Compression (J & M) → JMh to Limiting RGB`.
- "While **ACES 1 applied tonemapping directly to AP1 RGB channels**, the **ACES 2** Rendering Transform translates ACES RGB into an intermediary '**JMh**' color correlate space derived using a simplified version of the **Hellwig 2022** Color Appearance Model … Applying the tone-mapping to only the J component and adjusting M independently allows for the hue of the original ACES value to be maintained."
- ACES 1 terminology: RRT+ODT concatenated → "Output Transform"; ACES 2 keeps "Output Transform" as the umbrella term.

### D3 — ACEScc (verbatim)

- "ACEScc provides a 32-bit single precision floating-point **logarithm encoding** of ACES … intended to be used within **color grading systems**." — it is an *encoding*, not an output transform.
- Encode (Equation 1), piecewise on `lin_AP1`:
  - `lin <= 0 → (log2(2^-16) + 9.72) / 17.52`
  - `lin < 2^-15 → (log2(2^-16 + lin × 0.5) + 9.72) / 17.52`
  - `lin >= 2^-15 → (log2(lin) + 9.72) / 17.52`
- Decode (Equation 3): `cc <= (9.72-15)/17.52 → (2^(cc×17.52-9.72) − 2^-16)×2`; middle range `→ 2^(cc×17.52-9.72)`; top `→ 65504` at `cc >= (log2(65504)+9.72)/17.52`.
- Eq.2 matrix `TRA1 = NPM_AP1^-1 · NPM_AP0 = [1.4514393161 -0.2365107469 -0.2149285693; -0.0765537734 1.1762296998 -0.0996759264; 0.0083161484 -0.0060324498 0.9977163014]` (ACES → linear AP1). AP1 white = **x 0.32168, y 0.33767** (same as D4).
- Appendix B (ASC CDL in ACEScc): `ACEScc_out = ACEScc_in × slope + offset` when `slopeoffset <= 0`, `(…)^power` when `> 0`; saturation uses luma weights 0.2126/0.7152/0.0722, "no limiting function".
- Appendix A: negative ACEScc values (below 7¼ stops under 18% grey) "should be preserved".

### D4 — White point (verbatim)

- "The white point of ACES2065-1 is specified in SMPTE ST 2065-1 as **x = 0.32168, y = 0.33767**", derived from CIE Daylight SPD at 6000 K rounded to 5 dp (Table 2: CIE 6000K = 0.32169/0.33780 — deliberately *not* used).
- "The white point used in the ACES encodings **does not dictate the white point of the reproduction** … may match the ACES white point, the display calibration white point, or any other white point preferred."
- It exists "to enable accurate conversion to and from other color encodings such as CIE XYZ."

---

## 2. ACES 2.0 (`OpAces20`) audit vs D1/D5

### 2.1 Design requirements — verified, no code delta

| D1 requirement | Status | Evidence |
|---|---|---|
| S-shaped, monotonic, non-asymptotic, continuous | ✅ | `f = m2·(x/(x+s2))^g` strictly increasing for x≥0; `h = f²/(f+t1)` has no pole for f≥0 (denominator ≥ t1 = 0.0449); `max(...,0)` keeps it continuous at 0 |
| Domain: all float values | ✅ | `max(x,0)` + `min(x,1e6)` + NaN→0 SM3.0 compare guards (`TonemapLUT.hlsl:156-157`) |
| Mid-grey log-log slope **< 1.55** | ✅ **1.220** | `dlnh/dlnx at x=0.18 = (g·s2/(x+s2))·(2 − f/(f+t1)) = 1.0789 × 1.1305 = 1.2196` (computed this lane) |
| Michaelis-Mentin + single peak-luminance parameter | ✅ same family | D5 `tonescale_fwd`: `f = m_2·pow(max(0,x)/(x+s_2), g); h = max(0, f·f/(f+t_1))` — **identical functional form** to ours (`TonemapLUT.hlsl:159-160`) |
| Preset values (100-nit row) | ⚠️ different preset, now switchable | see §2.2 |

### 2.2 The real delta: preset constants — fixed with `ACES20_OFFICIAL_SDR` (ships OFF)

Our constants (`m2=24.9763073, s2=9.93461981, g=1.09839444, t1=0.0448692404` + `invWhite=1/1.7616`) are the community **"ACES 2 Bright" SDR fit** (OpenOSV docs/COLOR.md) — same curve family, different parameter set. I fetched the **official Academy CTL (D5)** and re-derived `init_TSParams(n=100)` (n_r=100, g=1.15 surround, c=0.18, c_d=10.013, w_g=0.14, t_1=0.04, r_hit=128):

```
m_2 = 1.047104, s_2 = 0.919858, g = 1.15, t_1 = 0.04   (n = 100 nits SDR preset)
```

Plugging those into `tonescale_fwd × n_r` reproduces the **D1 values table exactly** (verified numerically this lane):

| x | official CTL → nits | D1 table (row 100) | ours (Bright fit + invWhite) → display-linear |
|---|---|---|---|
| 0.18 | **10.000** | 10.000 | 0.1476 (would be 0.100 official) |
| 1.0 | **45.757** | 45.757 | 1.0000 (official 0.4576) |
| 2.0 | **63.988** | 63.988 | 1.0000 (official 0.6399) |
| row 500: 0.18/1.0/2.0 | **13.193 / 89.098 / 158.949** | 13.193 / 89.098 / 158.949 | — |

**Fix implemented:** `#define ACES20_OFFICIAL_SDR` (`TonemapLUT.hlsl:138-139`, **ships 0**) compiles the official preset + the official display mapping (`display-linear = h·n_r/n = h`, i.e. **no `invWhite`**, `TonemapLUT.hlsl:163-165`). Ships OFF on purpose: the tuned pipeline (baseExposure 0.30, SoftKnee, PostGrade) is calibrated to the Bright fit, and the official preset maps scene white to 0.4577 — flipping the default re-looks the whole game. Same pattern as the existing `ACES20_TOE_FLOOR` (also ships 0). Runtime key `aces20Preset` = report-only proposal (§7).

### 2.3 Missing steps vs the full D1/D2 transform (documented, out of ps_3_0 budget)

| Full ACES 2.0 Output Transform step | Our operator 2 | Status |
|---|---|---|
| ACES RGB → Hellwig 2022 JMh | per-channel fit (no JMh) | out of budget — documented `TonemapLUT.hlsl:80-82` |
| Tonescale on J only | ✅ the tonescale itself | verified §2.1/§2.2 |
| Chroma compression (M) | none | out of budget (zentone #14 class) |
| Gamut compression (J&M) | none | out of budget |
| **White limiting** | `saturate()` after the scale | per-channel approximation of D1's White Limiting |
| Display encoding + linear scale | `invWhite` (linear scale) + shared `LinearToSRGB` in `main()` | ✅ `TonemapLUT.hlsl:164/166`, `Tonemap.hlsli:290` |

No other documented *tone-mapping* step is implementable inside operator 2 without breaking the SM3.0/operator-0-parity contracts.

### 2.4 Operator 1 vs 2 surround/limiting-white difference (D2)

ACES 1's fit (`OpAces13`, Hill/O3DE) bakes RRT+ODT normalization into the rational itself and saturates at 1 — no separate white-limit or linear-scale stage. ACES 2 has an explicit White Limiting stage (D1/D2) which our `saturate(h·invWhite)` mirrors per-channel. **No code delta required for operator 1** (untouched by scope).

---

## 3. ACEScc integration (D3)

### 3.1 Decision: new operator row `6 = ACEScc`

ACEScc is a **grading encoding**, not an output transform — exposing it as a selectable display mode therefore means: encode the scene-linear frame into ACEScc (the space grades live in, Appendix B), run the tone work **in log space**, decode back, and let the shared `LinearToSRGB` finish. That is implementable in one operator and gives the user a real, visibly different, spec-anchored mode. The alternative (an input/output working-space path around the whole chain) needs a new config key + `main_config.cpp` read — out of this lane's write scope; documented as the correct long-term exposure in §7.

### 3.2 What is spec-exact vs ours (`OpAcescc`, `TonemapLUT.hlsl:268-339`)

| Piece | Value | Source |
|---|---|---|
| Encode Eq.1 branches | `2^-16`, `2^-15`, `+9.72`, `/17.52`, low-arm constant `(log2(2^-16)+9.72)/17.52 = -0.358447` | D3 spec-exact |
| Decode Eq.3 branches | threshold `(9.72-15)/17.52 = -0.301369863` (verified continuous: both arms give `2^-15` there), `exp2(cc·17.52-9.72)`, low-tail `−2^-16)×2` | D3 spec-exact |
| Anchors | `ACEScc(0.18) = 0.413588`, `ACEScc(0.5) = 0.497717`, `ACEScc(1.0) = 9.72/17.52 = 0.554795`, span `ACEScc(1.0)−ACEScc(0.5) = 1/17.52` (so shoulder `1/(span)` term is exactly `17.52`) | derived from D3 |
| Tone step 1 | `cc' = 1.15·cc + (1−1.15)·midGrey` — the **Appendix B linear CDL form** (power 1), pivoted so mid-grey 0.18 is a **fixed point** (0.18 in → 0.18 out, numerically verified) | D3 Appendix B + our pivot |
| Tone step 2 | exponential shoulder above `ACEScc(0.5)`, asymptote `ACEScc(1.0)` (decoded white), slope-1 join | ours (ACEScc defines no curve) — documented in-shader |
| Primaries | `TRA1` matrix **deliberately not applied**: input is Rec.709-ish scene data, not ACES2065-1; matrixing would invent a hue shift — same per-channel approximation `OpAces13` documents | documented; full-spec matrixed variant = proposal |

Transfer (verified numerically): `0 → 0`, `0.05 → 0.0413`, `0.18 → 0.18`, `0.3 → 0.324`, `0.5 → 0.574`, `1.0 → 0.839`, `3.7 (SoftKnee max) → 0.980` — a log-space S with mid-grey fixed and a filmic shoulder; negatives in the deep toe saturate to 0 in `LinearToSRGB`.

### 3.3 ⚠️ Persistence follow-up (ONE line, outside this lane's write scope)

`main_config.cpp:2714` — `c->tonemapOperator = clampInt(c->tonemapOperator, 0, 5);` must become `0, 6`. Until then ACEScc (6) **works in-session** (menu combo, `c9.x` upload, shader dispatch all handle 6) but is clamped back to GT7 (5) on the next launch. Cannot be fixed from this lane (menu_settings is rows-only; no INI/config writes allowed). Flagged in-shader (`TonemapLUT.hlsl:15-20`), in the menu tooltip (`menu_settings.cpp:751-758`) and here.

---

## 4. White point (D4) vs our `invWhite`

| Question | Verdict |
|---|---|
| Is `invWhite = 1/1.7616` (`TonemapLUT.hlsl:157`) a "white point" per D4? | **No** — D4's white point is a **chromaticity** (x 0.32168, y 0.33767) used for RGB↔XYZ matrices. Our pipeline has **no primaries matrix in the tonemap** (per-channel, §3.2), so there is no chromaticity white to verify. `invWhite` is a **luminance renormalisation / linear scale** — the D1 "linear scale value" in the display-encoding step. |
| D4 scope statement | "The white point used in the ACES encodings **does not dictate the white point of the reproduction**" — directly authorises our display-white choice (scene white → display white for an LDR buffer). |
| ACES 1.3 vs 2.0 limiting-white difference | ACES 1.3's fit self-normalizes and saturates (§2.4); ACES 2.0 has an explicit White Limiting stage → we mirror it with `saturate()` after the scale. No delta to fix. |
| Real white delta found | The **preset** delta (§2.2), not the chromaticity — fixed via `ACES20_OFFICIAL_SDR` (ships 0). |
| ACEScc white | D3 AP1 white is the same 0.32168/0.33767 — irrelevant to our per-channel path; our decode's white anchor is `ACEScc(1.0)=0.554795` (spec-derived). |

---

## 5. Code diff table (file:line)

| File:line | Change | Why |
|---|---|---|
| `shaders/ps/TonemapLUT.hlsl:12-21` | header operator list +6 = ACEScc; stale `debugmenu_ui.cpp` label reference corrected to `menu_settings.cpp`; clamp caveat noted | D3 integration |
| `shaders/ps/TonemapLUT.hlsl:90-106` | `OFFICIAL-DOC VERIFICATION` block on `OpAces20` (requirements met, mid-slope 1.220, preset-table delta + switch) | D1 audit |
| `shaders/ps/TonemapLUT.hlsl:124-167` | `ACES20_OFFICIAL_SDR` switch (**default 0 = bit-identical shipped path**): official aces-core constants `1.047104/0.919858/1.15/0.04`, display = `h` (no `invWhite`) | §2.2 — official preset available |
| `shaders/ps/TonemapLUT.hlsl:268-339` | **NEW `OpAcescc`** (operator 6): spec Eq.1/Eq.3 encode/decode, CDL-linear log contrast (slope 1.15, mid-grey fixed point), exponential shoulder → `ACEScc(1.0)`, guards documented | §3.2 |
| `shaders/ps/TonemapLUT.hlsl:370-374` | dispatch: `op < 5.5 → OpGt7`, else `OpAcescc`; ops 0-5 resolve to the same functions as before | §3.1 |
| `shaders/include/Tonemap.hlsli:315-320` | contract comment: `c5.z` sceneLuma is slew-limited CPU-side at 0.5/s (constants/receipt unchanged) | §8.4 |
| `src/core/menu_settings.cpp:27-34` | `s_tonemapOps` += `"ACEScc"`; comment updated (0..6) | D3 row |
| `src/core/menu_settings.cpp:774-782` | Operator tooltip += `6 = ACEScc` + restart-clamp NOTE | §3.3 |
| `src/core/menu_settings.cpp:784-793` | **NEW rN row** `aces20Tonescale` (constants, mid-slope, official switch) | §7 |
| `src/core/menu_settings.cpp:795-802` | **NEW rN row** `acesccMode` (spec anchors, slope/shoulder, persistence caveat) | §7 |
| `src/core/menu_settings.cpp:803-812` | **NEW rN row** `eyeAdaptEase` (deadband/rates/thresholds/receipts) | §8 |
| `src/render/postfx_luminance.cpp:484-491` | **NEW** `kAdaptLightBoost = 8.0`, `kAdaptLightMax = 10.0` | §8.3 |
| `src/render/postfx_luminance.cpp:526-548` | `ComputeCEAdaptSpeeds`: LIGHT rate = `min(eyeRate·8, 10)` (default **8.00/s**), DARK stays `eyeRate·0.5` (default **0.50/s**); receipt already prints both | §8.3 (auto=1 only; default path untouched) |
| `src/render/postfx_colourfilter_modern.cpp:558-590` | **NEW sceneLuma slew** (`kEyeLumaRate` 0.5/s, dt-normalized, dt≤0 snap) | §8.4 |
| `src/render/postfx_colourfilter_modern.cpp:627-657` | **NEW dark-zone latch** (hysteresis enter/exit) hoisted above `garageDampen`; shelter dampen gated by the latch (`s_eyeDark ? shelterBlend : 0`) | §11.3 |
| `src/render/postfx_colourfilter_modern.cpp:1009-1079` | **NEW asymmetric eye-adaptation ease** (deadband ±15 %, shared dark latch, rates 9.0/0.8, cutscene/auto gates, throttled `[EyeAdapt] ease … garage=` receipt) | §8, §11.3 |

---

## 6. Modes completeness table (all menu operators)

| # | Menu label | Implementation | vs official spec | Status |
|---|---|---|---|---|
| 0 | Filmic | Hable/Uncharted2 × `1.372511`, `c8.w`→RAGE (`TonemapPass.hlsl`) | not ACES — RAGE source-verified (`docs/reports/rage-source-tonemap.md`) | ✅ verified (own/RAGE) |
| 1 | ACES 1.3 | Hill RRT+ODT fit, `OpAces13` (`:67`) | O3DE `Tonemap.azsli` fit; per-channel (no AP1 matrix) caveat documented; full RRT+ODT out of budget | ✅ verified (community/O3DE), documented delta |
| 2 | ACES 2.0 | `OpAces20` (`:141`) | form identical to official CTL D5; requirements all met (§2.1); preset = Bright fit with official preset behind `ACES20_OFFICIAL_SDR=0/1` (§2.2); JMh/chroma/gamut out of budget | ✅ verified vs D1+D5, delta fixed via switch |
| 3 | AgX | `OpAgx` (`:178`) | sobotka/AgX + filament fit via O3DE — not ACES | ✅ own (documented provenance) |
| 4 | Frostbite | `OpFrostbite` (`:221`) | Hable 6.2 — not ACES | ✅ own (documented provenance) |
| 5 | GT7 | `OpGt7` (`:262`) | Polyphony MIT port — not ACES; ICtCp blend out of budget | ✅ own (documented provenance) |
| 6 | **ACEScc** | **`OpAcescc` (`:310`)** — **NEW this lane** | encode/decode spec-exact (D3 Eq.1/Eq.3), tone steps = Appendix B linear + documented shoulder; not an output transform (§3.1) | ✅ **NEW — spec-exact core, restart-clamp follow-up §3.3** |

---

## 7. Settings: audit, rows added, new-key proposals

### 7.1 Existing-key audit (live `E:\games\gtasa_skygfx_plus\skygfx.ini`, read-only)

All **10** `tonemap*` keys in the INI (`tonemapAdaptSpeed, tonemapAutoExposure, tonemapBlackLift, tonemapCurveHighs, tonemapCurveLows, tonemapCurveMid, tonemapKeyStrength, tonemapMaxExposure, tonemapMinExposure, tonemapOperator`) **already have ImGui rows** (`menu_settings.cpp:736-758`) — **0 missing** (re-confirmed this lane; matches `aces-tonemap-chain.md` §6). Display-adjacent keys also have rows (`colorFilter :147`, `disableGamma :1249`, bloom group, IV-grade group). Nothing to add for existing keys.

### 7.2 Rows added (all `rN` note rows — RK_NONE, never persisted, no INI key created)

| Row key | Label | Surfaces |
|---|---|---|
| `aces20Tonescale` | ACES 2.0 tonescale [hard-coded] | OpAces20 constants, `invWhite`, toe-floor, mid-slope 1.220 proof, `ACES20_OFFICIAL_SDR` switch |
| `acesccMode` | ACEScc mode [hard-coded] | operator 6, spec anchors 9.72/17.52, slope 1.15 / shoulder, restart-clamp caveat |
| `eyeAdaptEase` | Eye adaptation (asymmetric) [hard-coded] | deadband ±15 %, rates 9.0/0.8, latch 0.08/0.14, slew 0.5/s, `[EyeAdapt] ease` receipt |
| (updated) `tonemapOperator` tooltip | Operator | `6 = ACEScc` + persistence NOTE |

### 7.3 New-key proposals (report-only — no INI writes in this lane)

| Proposed key | Default | Why |
|---|---|---|
| `aces20Preset` | 0 (Bright fit) | runtime switch for `ACES20_OFFICIAL_SDR` — 1 = official aces-core 100-nit preset (§2.2) |
| `aces20WhiteScale` | `1/1.7616` | expose the white renormalisation (official alternative: 0.457573 mapping) |
| `aces20ToeFloor` | 0 | runtime version of compile-time `ACES20_TOE_FLOOR` (P-4.6) |
| `acesccSlope` | 1.15 | log-space contrast of operator 6 (fixed point at 0.18 stays) |
| `acesccShoulder` | 0.5 | shoulder start in linear units (spec anchor `ACEScc(0.5)`) |
| `eyeDeadband` | 0.15 | exposure hold band (§8.2) |
| `eyeLightRate` / `eyeDarkRate` | 9.0 / 0.8 | asymmetric rates (§8.2) |
| `eyeDarkEnter` / `eyeDarkExit` | 0.08 / 0.14 | dark-latch hysteresis (§8.2) |
| `eyeLumaRate` | 0.5 | sceneLuma slew (§8.4) |
| (carry-over) `tonemapRangeGain` / `tonemapRangeWindow` | 0.45 / 0.28..0.46 | `aces-tonemap-chain.md` §6 proposals, still valid |

All need `main_config.cpp` read+clamp+save wiring → out of this lane.

---

## 8. Eye-adaptation design (asymmetric, dark-only, stable)

User directive: stable mid-bright gameplay, adaptation only in dark spaces, instant-bright / slow-dark rates, instant return-to-normal, no `[Contrast]` bucket jumps.

### 8.1 Model (three cooperating stages)

1. **sceneLuma slew** (§8.4) — kills the noise at the source that fed `[Contrast]`/PostGrade jumps.
2. **Dark-zone latch with enter/exit hysteresis** — decides *where* slow adaptation may happen.
3. **Deadbanded asymmetric ease on the final exposure** — decides *when/how fast* exposure moves.

### 8.2 Constants (all hard-coded; report-only keys §7.3)

| Constant | Value | Meaning |
|---|---|---|
| `kEyeDeadband` | **0.15** (±15 %) | while raw target stays within ±15 % of the eased value: **hold, no movement** → mid-bright gameplay cannot drift (random-swing fix) |
| `kEyeLightRate` | **9.0 /s** (τ 0.11 s, 95 % in 0.33 s) | BRIGHT direction — always instant, latch or not (leaving a tunnel snaps back) |
| `kEyeDarkRate` | **0.8 /s** (90 % in **2.9 s**) | DARK direction — only while the dark latch is set (slow fade to dark) |
| `kEyeDarkEnter` | sceneLuma **< 0.08** | latch ON |
| `kEyeDarkExit` | sceneLuma **> 0.14** AND interior/shelter blend < 0.5 | latch OFF — the 0.08/0.14 gap + eased blends = anti-flap hysteresis |
| latch inputs | `interiorBlend ≥ 0.5` OR `sceneLuma < 0.08` (release: `interiorBlend < 0.5` AND `sceneLuma > 0.14`) | one shared latch (`s_eyeDark`, hoisted at `postfx_colourfilter_modern.cpp:627-657`); deliberately **excludes** `shelterBlend` (circular — §11.3), so a bright-noon shelter flicker cannot arm it. Reuses the dwell+ease zone state (`cfZoneEase`, 150 ms dwell, 3.0/s ramp) |
| `kEyeLumaRate` | **0.5 /s** | sceneLuma slew (§8.4) |
| CE auto rates (`postfx_luminance.cpp`) | LIGHT `min(eyeRate·8, 10)` = **8.00/s** at default, DARK = **0.50/s** at default | matches the 8-10 / 0.5-1.0 design bands (auto=1 only; default `tonemapAutoExposure=0` path never runs it) |

### 8.3 Behavior table

| Scenario | latch | rate | result |
|---|---|---|---|
| Normal daylight play, ±<15 % jitter | off | hold | **no movement** (stability) |
| Daylight dip > 15 % | off | 9.0/s | follows immediately, no lingering |
| Enter tunnel/interior (or any genuinely dark scene, luma < 0.08) | ON (interior blend ≥ 0.5 or luma < 0.08) | **0.8/s** | slow fade to dark, ~2.9 s, cannot flap (hysteresis) |
| Bright-noon `PlayerNoRain`/shelter flicker | **OFF** (latch excludes shelterBlend) | hold (deadband) | `garageDampen ≡ 1.0` — no 35 % dip (§11.3 fix) |
| Exit dark → bright | any | **9.0/s** | instant return-to-normal (never a slow climb) |
| Night exterior (luma < 0.08) | ON | 0.8/s for dips | dark = slow, as designed |
| Cutscene | — | ease bypassed | `s_eyeExpSm` synced → pin byte-identical |
| `tonemapAutoExposure=1` | — | ease bypassed (shader EMA owns it); CE LIGHT/DARK rates fixed §8.3 | default path byte-identical |
| `legacyFaithful` | — | never reaches any edit | `postfx_lf()` returns above |

### 8.4 `[Contrast]` bucket-jump fix (directive 5)

`amt = saturate((sceneLuma − 0.28)/0.18)` (`Tonemap.hlsli:399`) is continuous, but **raw** sceneLuma could jump the whole 0.18 window in one tick (weather/interpolation jitter), snapping the bucketed receipt between 0.00 and 1.00 and visibly re-grading the frame. Fix: **slew-limit sceneLuma at its source** (`postfx_colourfilter_modern.cpp:558-590`, 0.5/s, dt-normalized) — every consumer (exposure reciprocal, toe/grade/night floor, `c5.z` → PostGrade + `[Contrast]`) now sees the smoothed signal. A real zone change (0.4 → 0) still completes in ~0.8 s (reads as a fade), a 0.05 spike moves 0.008/frame and never reaches a bucket edge. No HLSL constant or receipt format changed; contract documented at `Tonemap.hlsli:315-320`.

### 8.5 Receipts to expect (formats preserved; new line throttled 2 s)

| Receipt | Expect |
|---|---|
| `[EyeAdapt] ease exp=… tgt=… sm=… dark=0 rate=0.0/s band=+-15% luma=… int=… shl=… garage=1.000` | every 2 s in normal play: **rate=0.0, exp==sm, garage=1.000** = no-swing proof (`garage` field added §11) |
| same line in a tunnel | `dark=1 rate=0.8/s`, `exp` glides toward `tgt` over ~3 s |
| leaving the tunnel | `rate=9.0/s`, `exp` reaches `tgt` within ~0.3 s |
| `[EyeAdapt] mode=… int=… shl=…` (existing) | unchanged format — zone transitions still logged |
| `[Tonemap] dt-adapt CE: … lightRate=8.00/s darkRate=0.50/s …` (auto=1) | unchanged format, new rate values |
| `[Contrast] range amt=… … sceneLuma=…` | unchanged format; bucket steps ≥ ~0.36 s of real travel apart |
| `[Tonemap] VAL exp=… …` | unchanged format; `exp` now = eased value |
| `[Tonemap] cutscene exposure pinned: exp=… base=… sceneExp=1.000` | **unchanged** (ease gated off in cutscenes) |
| `[GtaPrefs] slider=… baseExp=…` | unchanged — brightness contract untouched |

---

## 9. Validation

| Check | Command | Result |
|---|---|---|
| Shader validation (TonemapLUT/TonemapPass recompile) | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (run twice: after ACEScc, after the official-preset switch) |
| Syntax check, `postfx_colourfilter_modern.cpp` | `cl /Zs …` (VS2022 x86, project include set, `%TEMP%\opencode\zs_aces20.bat`) | **MODERN_EXIT=0** (only pre-existing `C4005` redefinition warning) |
| Syntax check, `postfx_luminance.cpp` | same bat | **LUMINANCE_EXIT=0** (same benign warning) |
| Syntax check, `menu_settings.cpp` | same bat | **MENU_EXIT=0** (same benign warning) |
| Numerical proofs (report numbers) | Python this lane | mid-slope 1.2196/official 1.1873 (<1.55); official CTL reproduces D1 table exactly (10.000/45.757/63.988; 13.193/89.098/158.949); ACEScc anchors + transfer curve; decode-arm continuity at −0.301369863 |
| Build / deploy / game | — | **SKIPPED by brief** (game running pid 9296; no build/taskkill/INI writes) |

---

## 10. Risks / follow-ups

1. **REQUIRED one-liner (outside scope):** `main_config.cpp:2714` `clampInt(tonemapOperator, 0, 5)` → `0, 6`, else ACEScc reverts to GT7 after restart (§3.3).
2. Deadband holds exposure up to ±15 % off the raw target by design (stability trade, §8.2).
3. `ACES20_OFFICIAL_SDR=1` is a compile-time re-look of operator 2 — ships 0; validate visually in its own change if ever enabled (never together with a preset key landing).
4. ACEScc renders ~16 % under white at input 1.0 (0.839) by construction; SoftKnee headroom (input 3.7 → 0.980) reaches display white for blown highlights — intended shoulder behavior.
5. Eye-adapt state resets on level load only via seed logic (`s_eyeExpSm < 0`); a future camera-cut snap (CE-style) could hook `PostFxCutsceneActive` edges — not needed for the current pin policy.

---

## 11. Auto-darkening/muting at noon (12:34→12:40)

Evidence set: user screenshots @135@/@137@/@141@ + live log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (session 00:26:54–01:09+, pid 19244) + running binary `skygfx.asi` mtime 2026-12-27 04:58:52.

### 11.1 Screenshot ↔ log correlation (measured, not eyeballed)

| Image | File (ShareX 2026-12) | Saved (real) | HUD clock | Scene mean RGB / luma | Sky RGB | HUD glyphs (clock white / health red) |
|---|---|---|---|---|---|---|
| 12:34 | `gta_sa_1jTbeK6v8v.png` | 01:02:17.536 | 12:34 | (123.4, 132.9, 132.6) / **130.0** | (126, 155, 177) | 188.6 / 167.6 |
| 12:40 | `gta_sa_bIlwbR25fu.jpg` | 01:02:37.031 | 12:40 | (82.0, 84.2, 78.5) / **82.9** | (74, 89, 100) | **187.9 / 171.0** |
| 12:45 | `gta_sa_yQu30uabpj.jpg` | 01:02:45.989 | 12:45 | (124.6, 127.3, 119.2) / **125.6** | (133, 155, 168) | 188.1 / 171.5 |

- 12:40 frame ≈ **12:34 frame × 0.60–0.64 in sRGB** across sky (0.59), road (0.63), background (0.58) → a **uniform multiplicative darkening ≈ 0.33× linear**, i.e. a global scene exposure/light change, NOT a hue-only effect.
- **HUD is identical** (clock glyphs 188.6 vs 187.9; health red 167.6 vs 171.0) → the change is downstream of the 3D scene and **upstream of the HUD draw** (display gamma ramp / GPU colour — pre-HUD — excluded).
- 12:45 is back to 12:34 brightness (125.6 vs 130.0) → transient, ~seconds scale.

Log clock map (in-game clock is running ~60× real: `[SysDump] clk=`): 12:35:32 @ 01:02:30.66, 12:36:58 @ 32.15, **12:40:00 @ 01:02:35.16**, 12:41:06 @ 39.91, 12:45 @ ≈01:02:42–45.
Log gaps (game frozen while ShareX captured/covered the window) start exactly at each screenshot mtime: **01:02:17.5→30.66 (13.0 s)**, **01:02:37.0→39.91 (2.9 s)**, 01:02:45.75→01:06:09. The first frame after each resume logs `[SMAA] SKIP: paused/menu` + `[Pipeline] pipeApplyWorldBaseline: [Final]`. The dark 12:40 frame is captured **6.4 s after the first resume**, the bright 12:45 frame **5.9 s after the second resume** — so no simple "dark after resume" rule; the state came and went inside 01:02:31–12:41.

### 11.2 What CHANGED vs what DID NOT (receipts)

| Candidate (brief) | Verdict | Receipt evidence (01:02:0x–45) |
|---|---|---|
| Timecycle weather transition | **RULED OUT** | `[WxHour] w=2->2 wi=0.585→0.724` (same weather id, blend of a weather with itself), `tcAmb=(0.031,0.017,0.005)` const, `tcSkyTop=(90,145,246)→(90,144,244)`, `tcSkyBot=(125,147,182)→(124,147,182)`, `dir=(1.000,1.000,1.000)`; `[wx_dir] src=timecyc.dat`. No weather change across 12:34→12:45. |
| `[EyeAdapt]` zone ease at noon | **RULED OUT (for 12:34→12:40)** | Last `[EyeAdapt]` events 01:00:11.3–01:00:16.2 (mode shelter→exterior, garage 1.000→0.650→1.000, exp 0.277→0.181→0.281). Then **no `[EyeAdapt]` line until 01:06:19** → mode=exterior, `shlBlend=0.000`, `garage=1.000`, `settled=1` through the whole noon window. |
| `[Contrast]` amt flip | **RULED OUT** | `[Contrast]` receipt fires on bucket change; only two lines in the whole session (00:27:05 amt=0.00 → 00:27:10 **amt=1.00** bucket) — pinned at amt=1.00 for the entire noon window, no flip. |
| R1-A exposure drift (auto path) | **RULED OUT** | `[Tonemap-L1]` 01:01:42: `baseExp=0.52 carcols=0.978 sunDamp=0.920 garage=1.000 sceneExp=0.556 exp=0.26 auto=0 minE=0.150 maxE=1.000 key=1.00` → auto-exposure OFF (`tonemapAutoExposure=0`), static-exposure path only. |
| cfModern exposure / gamma pin | **RULED OUT** | `ColourFilter_Modern grading: r=1.034 g=0.965 b=0.789 luma=0.328 bright=0.966 tint=0.3` identical at 01:02:08.5, 01:02:31.0, 01:02:40.9; `[PostFX] DrawIVGrade: desat=0.00 gamma=1.00 exposure=1.00 vig=(0.08,0.72,1.25)` constant. (The running binary has **no `[GtaPrefs]` lines at all** → it predates the brightness-contract build; gamma pin not in the running binary, and the HUD-identical measurement excludes any display-gamma change anyway.) |
| Tonemap params | **RULED OUT at samples** | Only `[Tonemap] VAL` sample: 01:01:42 `exp=0.260 toe=0.550 ct=1.11 br=0.000 lift=0.026 curve=0.36 night=0.00`; next 3600-frame slot did not fire before the log end. |
| World ambient path (P1 vanilla guard) | **NOT EXCLUDED** | `[PBR-Ambient]` samples are throttled: 01:02:30.984 `src world=(0.031,0.017,0.005) obj=(0.824,0.761,0.714) lightsMult=1.00 pAmbient=(0.031,…) -> (0.824,0.761,0.714)` and 01:02:40.990 `-> (0.824,…)`; **no sample between 12:36:58 and 12:40:00** (the `[PBR-Ambient]` raw throttle at `pipeline_ambient.cpp:1243` needs `changed && gap>=5000 ms`, and `[PBR-Ambient] src` (`:1120`) is a 2 s throttle that hit the pause gap) → a sub-5 s world-ambient dip in that hole would not appear. |

### 11.3 Root cause

Two separate findings, one in-lane (fixed), one out-of-lane (documented):

**(A) IN-LANE — confirmed auto-darkening event & fix.** The log shows a real "random darker" event **in our own exposure path** at 01:00:11.2–16.2 (`[EyeAdapt] mode=shelter … shlBlend=1.000 garage=0.650 exp=0.181` vs `0.277` before/after — a **35% dip for ~2.5 s**): `garageDampen = 1 + (0.65−1)·shelterBlend` fires on every `CCullZones::PlayerNoRain()` flicker (pier/beach/awning), even in a bright noon scene (sceneLuma ≈ 0.50–0.52). This is the same class as the 12:34→12:40 complaint and is entirely in our lane.
**Fix (applied):** `postfx_colourfilter_modern.cpp:627-657` — the **dark-zone latch** (enter: `interiorBlend ≥ 0.5` or `sceneLuma < 0.08`; release: `interiorBlend < 0.5` AND `sceneLuma > 0.14`, enter/exit hysteresis) now gates the shelter dampen: `garageDampen = 1 + (0.65−1)·(s_eyeDark ? shelterBlend : 0)`. At mid-bright noon the latch is off → a `PlayerNoRain` flicker (or any shelter flag) **cannot darken the frame at all** (garageDampen ≡ 1.0, exposure holds constant). Night/dusk shelters and interiors keep the exact 0.65 dampen (same blend math, bit-identical when `s_eyeDark` is true). The same latch drives the slow dark rate of the eye-adaptation ease (`:1009-1079`, latch hoisted so both consumers share one state; receipt gained `garage=%.3f`).
Deliberately the latch does **not** include `shelterBlend` itself (circular: the flag would enable its own dampen). Consequence documented: a full-daylight underpass keeps base exposure (no 35 % dip) — the "mid-bright must be persistent" contract wins over the underpass dim.

**(B) OUT-OF-LANE — the 12:40 frame itself is not explained by any logged tonemap/eye-adapt/grading parameter; the world-ambient path is the suspect.** Per the user's reference anchor (@141@: at 12:45 the vehicle, sky and pedestrians look correct — only "the rest of the world" mismatches), the drifting path is the P1 vanilla ambient guard (`pipeline_ambient.cpp`, tree lane — NOT edited):
- `pipeline_ambient.cpp:677-700` `GameAmbientRaiseToObjectAmbient` raises every world-ambient observation to `tc.ambientObj × CCoronas__LightsMult`; at noon the timecycle **world** ambient is `(0.031,0.017,0.005)` while **object** ambient is `(0.824,0.761,0.714)` (`[PBR-Ambient] src …` 01:02:30.984) → the world path gets a **26× raise with a warm tint (R/B = 1.15)** = the world goes flat/warm (muted) while vehicles/peds/sky keep their own balance.
- `pipeline_ambient.cpp:1108-1112` `ApplyVanillaGuard` (stage 4b, `:988-994`) re-applies that raise to the whole ambient chain; `:449-495` `GameAmbientSlew` (τ 350 ms, dt clamp 250 ms, resync after 1000 ms gap at `:439-440`) and `:821-884` zone ease are the only temporal filters on the world ambient.
- **Receipt blind spot (why the 12:40 dip cannot be proven/denied):** `:1243` logs `[PBR-Ambient] raw/final` only on `changed ≥0.001` **and gap ≥ 5000 ms** (or 60 s); `:1120` logs `src …` on a 2 s throttle. The 12:37–12:40 window sits in a 10 s hole between the 01:02:30.984 and 01:02:40.990 samples (pause gap), so a short world-ambient dip is invisible.
**Proposal for the orchestrator (tree lane, not edited here):**
1. `pipeline_ambient.cpp:1223-1257` — lower the raw-receipt gap `5000u` → `2000u`, and emit one sample on the first frame after a pause/resume (`dtMs > kAmbSlewMaxGapMs` at `:468`) so screenshot windows can be correlated.
2. `pipeline_ambient.cpp:677-700` — decouple the world raise target from the *object* ambient: either use a neutral (luminance-matched) or world-ambient-scaled target for `GameAmbientRaiseToObjectAmbient`, or apply the warm object tint only to peds/vehicles, so the world is not flooded by the 0.824 warm ambient (matches the "world must be matched to vehicle/sky/peds" anchor).
3. Investigate resume-transition state in `GameAmbientSlew` (`:449-495`): after a pause gap > 1000 ms it resyncs; add a receipt on resync.

**Scope rule honoured:** no edit to vehicle/ped ambient or sky (`pipeline_ambient.cpp` untouched); the in-lane fix is confined to the exposure/shelter path (`postfx_colourfilter_modern.cpp`).

### 11.4 Receipts to expect after this change

| Receipt | Expect |
|---|---|
| `[EyeAdapt] ease … dark=0 rate=0.0/s … shl=0.xx garage=1.000` every 2 s at noon | `garage=1.000` even while a `PlayerNoRain`/shelter blend is ramping (the 12:34–12:45 fix) |
| `[EyeAdapt] mode=shelter … shlBlend=… garage=1.000 exp=…` (mid-bright shelter flicker) | garage **stays 1.000** (was 0.650); no 35 % dip |
| `[EyeAdapt] mode=interior … garage=0.650 …` or night `dark=1 garage=0.650` | dampen still applies in genuinely dark places (unchanged blend math) |
| `[Tonemap] VAL` / `[Contrast]` / `[Tonemap-L1]` | formats unchanged |

### 11.5 Validation (this extension)

| Check | Command | Result |
|---|---|---|
| Syntax, `postfx_colourfilter_modern.cpp` (edited) | `cl /Zs …` (`%TEMP%\opencode\zs_aces20.bat`) | **MODERN_EXIT=0** (only the pre-existing `C4005` redefinition warning) |
| Syntax, `postfx_luminance.cpp` / `menu_settings.cpp` (unchanged this round) | same bat | **LUMINANCE_EXIT=0**, **MENU_EXIT=0** |
| Shaders | not re-run — no HLSL touched this extension (last run after §2–§3 edits: **113 passed, 0 failed**) | SKIPPED (correctly, HLSL untouched) |
| Build / deploy / game | — | SKIPPED by brief (game running; read-only log inspect) |

Note: the 12:34→12:40 capture came from the running old binary (`skygfx.asi` 2026-12-27 04:58 — no `[GtaPrefs]`, no `[EyeAdapt] ease`, `baseExp=0.52` old slider formula); the §8 ease + §11 latent-gate fix ship in the next build.

---

## 12. Waterproof bounds + four-capture root cause (12:28 / 23:01 / 23:12 / 23:17)

Evidence: user captures @135@ (12:28 midday pitch black), @227@ (23:01 night crushed), 23:12 car cabin extra-dark, 23:17 night bright + orange sky + pink palm (no caption) — all from the deployed Dec-28 build, correlated against live logs `skygfx_dbg_2026-12-31_080549.log` (noon session) and `skygfx_dbg_2026-12-31_082750.log` (evening/night session, clk 10:24→23:17).

### 12.1 The ONE upstream (proved by receipts)

All three DARK captures are the same defect: **the exposure TARGET itself sat pinned at the 0.150 `minExpFloor`** — not the latch, not the deadband, not the Contrast amt:

| Capture | Receipt evidence | Verdict on the four candidates |
|---|---|---|
| **12:28 midday pitch black** | `[EyeAdapt] ease exp=0.150 tgt=0.150 sm=0.150 dark=0 rate=0.0/s luma=0.519 int=0.00 shl=0.00 garage=1.000` (08:09:37); `[Tonemap-L1] baseExp=0.26 carcols=0.975 sunDamp=0.924 garage=1.000 sceneExp=0.551 exp=0.15` → product **0.149 < 0.150 floor** | latch `dark=0` ✓ innocent; deadband `tgt==sm` (holding ON target, no trap) ✓ innocent; `[Contrast] amt=1.00 gain=1.450` (bright end) ✓ innocent. **Cause: brightness-contract baseline** (below) |
| **23:01 night crushed** | same floor pin through the whole night window: `ease exp=tgt=sm=0.150` at 22:53/23:09/23:12 with `luma=0.585…0.593 dark=0`; `[Tonemap] VAL … night=0.00 nfloor=0.00` at hour 22 (`TC sceneLuma=0.554 amb=(0.077,0.042,0.052) dir=(1.000,1.000,1.000)`) | the **2.0 night floor never engages at normal night**: `nightFactor = 1−clamp((sceneLuma−0.04)/0.26)` = 0 because the timecycle **Dir column is 1.0 at night** → `sceneLuma = amb + 0.5 ≈ 0.55 > 0.30`. This was equally true in the ACCEPTED old build — accepted night was the plain product level (old prefs 133: 0.52·0.96·0.92·0.516 = **0.234**), new build product = **0.117 → floored 0.150 = 0.64× of accepted = crushed**. Same upstream as noon |
| **23:12 car cabin dark** | `ease … int=0.00 dark=0` and `[InteriorSun] active=0 reason=exterior` throughout 08:26 → **eye-adapt did NOT latch on car entry** (candidate (a) ruled out); global exposure at the same 0.150 floor | SECOND, out-of-scope defect on top of the shared crush: the cabin gets no direct light (`[VehGlass2] … light=0`), glass tint + opaque-path demotions darken it further vs the lit body — vehicle path: `vehicle_glass.cpp:730` (BODY-named glass → opaque), `vehiclePipe.cpp:4609` (demoted-glass draw, dash `shaderAlpha=0.00` at 08:26:09), `vehicle_specular.cpp` glass opacity. **Route to vehicle lane — not edited here** |
| **23:17 night bright + orange sky** | `ease exp=0.150` (last sample 08:26:30, clk 23:09) → exposure is at the FLOOR, i.e. **cannot be pushing highlights**; `[WxHour] h=23:13 tcSkyTop=(84,61,40) tcSkyBot=(84,47,34) street=1.00 w=2->3 wi=0.219` | orange/brown horizon = **timecycle sky colours themselves** (light-pollution night rows + weather 2→3 blend) — normal, exposure innocent. Bright tank/wall = street lamps (`street=1.00`) on a low-exposure frame |

**Root cause (single):** `kGtaTunedBaseExposure = 0.30` (brightness contract) × slider 221 (0.863) = `baseExp 0.259`; × `carcols·sun·sceneExp (0.497 noon / 0.515 night)` = **0.129–0.149 < the 0.150 floor** → every exterior frame (noon AND night) rendered at the floor: 0.58× the accepted noon (0.26) and 0.64× the accepted night (0.234). The 0.30 anchor was taken from the old *slider-0* clamp floor, but the old build the user tuned against ran `max(0.3, prefs/256)` = **0.863 absolute at slider 221** — the contract's re-base halved-to-thirded the user's actual level.

### 12.2 Fixes (this round)

| # | Fix | file:line | Effect |
|---|---|---|---|
| 1 | **`kGtaTunedBaseExposure 0.30 → 0.52`** — anchored to the empirically-good exposure: 0.52 × 0.497 = **0.259 ≈ the good 12:34 noon 0.26**; also restores the intro-flash validated cutscene pin (old log `exp=0.520 base=0.520`) and the accepted night product (0.235 at slider MID vs accepted 0.234) | `postfx_colourfilter_modern.cpp:193` (+ contract block `:141-160`, AFTER-comment `:496-505`) | noon target **0.223** at slider 221 (was 0.149) → off the floor; night **0.208–0.235** (was 0.150); slider 0 unchanged (0 → floor 0.150); gamma pin untouched (residual ≈12% mid-tone vs the old unpinned ramp — slider headroom covers it) |
| 2 | **Waterproof bounds in the eye-adapt ease** (constants `:1081-1088`, logic `:1104-1147`): BOUND1 `kEyeDtMax=0.10s` (pause/spike-proof — slow-dark survives a resume frame); BOUND2 band `kEyeBandLo/Hi = 0.60/1.60 × raw target` with rate-limited return (light rate up, dark rate down — never a snap); BOUND3 absolute `kEyeAbsLo/Hi = [0.15, 8.0]` on the eye state + seed sanitize (`cfFiniteOr` + ordered compares) | `postfx_colourfilter_modern.cpp:1081-1147` | adaptation can never render the frame darker than 60% or brighter than 160% of what the timecycle/exposure chain asked for, whatever any latch/deadband/hold state does; the 2.0 night-rescue target is itself inside the band (≤3.2) |
| 3 | **Receipt proof**: `clamp=0/1` appended to the throttled `[EyeAdapt] ease` line (plus `base=`/`sExp=` added earlier this lane) | `:1154-1159` | every 2 s: `clamp=1` only while a bound is actively walking the eye back; steady state must show `clamp=0, exp==tgt==sm` |
| 4 | Menu note row updated (bounds + corrected latch description — shelterBlend is no longer a latch input since §11) | `menu_settings.cpp:803-816` | user-visible contract in the pane |

Intermediates audited for the "clamp everything" requirement: `brightnessFactor [0,2]` (`:503-507`), `sceneExposure [0.5,1.5]` (`:707-708`), `carcolsAdapt [0.95,1.05]`, `sunDampen [0.92,1.0]`, `garageDampen [0.65,1.0]` + latch gate (`:657`), `minExpFloor [0.15,1.0]` (`:754-756`), night blend `nightFactor ∈ [0,1]` (`:1016-1018`), eye state bounded (new), final `cfFiniteOr` + `>0` guard before upload (`:1219-1224`), shader-side `max(abs,0.15) min(,64)` (Tonemap.hlsli) — every hop finite and bounded.

### 12.3 Expected receipts after rebuild (proof plan)

| Receipt | Expect at noon | Expect at night 23:01 | Expect in dark zone |
|---|---|---|---|
| `[EyeAdapt] ease … base=0.449 sExp=0.551 …` (slider 221) | `exp≈0.223 tgt≈0.223 clamp=0` (no floor pin) | `exp≈0.208 tgt≈0.208 clamp=0` (readable, ≈accepted 0.234 at MID) | `dark=1 rate=0.8/s`, `exp` glides, `clamp=0/1` while walking the band |
| `[Tonemap] VAL … night=… nfloor=…` | `night=0.00 nfloor=0.00` (unchanged) | `night=0.00 nfloor=0.00` — night readability now comes from the restored product, **not** the 2.0 rescue (which stays a black-timecycle rescue) | unchanged format |
| transition frames | — | — | `clamp=1` only while the eye is outside 0.60–1.60× target; must settle to `clamp=0` |

### 12.4 Out-of-scope items documented (not edited)

1. **Vehicle cabin extra-dark** (23:12): `vehicle_glass.cpp:730`, `vehiclePipe.cpp:4609` (demoted-glass/dash `shaderAlpha=0.00`), `vehicle_specular.cpp` glass opacity/`light=0` — follow-up vehicle lane; note the global 0.150 crush amplified the delta and fix #1 removes the amplification.
2. **Pink/magenta palm trunk + yellow-green traffic light at 23:17**: night ambient is warm-shifted — `[WxHour] tcAmb=(0.115,0.084,0.084)` (R/B = 1.37) — and foliage prelight is channel-scaled (`[BldPrelight] foliageDim … ambScale=0.150 c20=(0.150,0.000,1.000)`), the same class as the yellow-drab foliage bug → **route to yellow lane `ses_d34d91134ffe68PzYlAPZM8Ce2`**; no tree/foliage/traffic-light files touched here.
3. **Orange night horizon**: timecycle rows themselves (`tcSkyTop=(84,61,40) tcSkyBot=(84,47,34)`, street lights 1.00, weather 2→3 blend) — normal light-pollution look, no code change.

### 12.5 Validation (this round)

| Check | Command | Result |
|---|---|---|
| Syntax, `postfx_colourfilter_modern.cpp` (edited: baseline + bounds + receipt) | `cl /Zs …` (`%TEMP%\opencode\zs_aces20.bat`, VS2022 x86) | **MODERN_EXIT=0** (only pre-existing `C4005`) |
| Syntax, `menu_settings.cpp` (edited: note row) | same bat | **MENU_EXIT=0** |
| Syntax, `postfx_luminance.cpp` (unchanged) | same bat | **LUMINANCE_EXIT=0** |
| Shaders | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (no HLSL touched — run to confirm tree green) |
| Build / deploy / game | — | SKIPPED by brief (no build/taskkill; receipts above to verify next run) |

---

## 13. Camera-turn brightness jump (peak-hold)

Evidence @252@/@253@: the SAME dusk scene (game 21:11 BRIGHT vs 21:27 darker) jumps between two brightness states when the camera turns; contract: smooth it out, and the frame must **never lose its brightest point** — brightness may only go up immediately, never drop suddenly on a view change. Deployed build B 12-28 02:17; correlated against `skygfx_dbg_2026-12-31_082750.log` window 08:22:55–08:23:20 (clk 21:08→21:29).

### 13.1 What actually changes on camera turn (measured)

| Candidate | Receipt evidence in the 21:11↔21:27 window | Verdict |
|---|---|---|
| Our exposure target (eye-adapt) | `[EyeAdapt] ease exp=0.150 tgt=0.150 sm=0.150` at **both** moments (08:23:02.939 and 08:23:12.928) — identical | **camera-invariant** (and note: masked by the §12 floor-pin — on the fixed 0.52 baseline the target WOULD move with its inputs, so hardening is still required) |
| sceneLuma / Contrast amt feed | `luma=0.541 → 0.542` (timecycle-only: `tc.ambient* + Weather__Dir*`, `postfx_colourfilter_modern.cpp:575-576`) | camera-invariant source; jitter-prone (weather/interp) → slew hardened below |
| CF pass-1 grading | `r=1.026 g=0.962 b=0.884 luma=0.362 bright=0.972` → `1.025/0.965/0.893/0.373/0.975` (drift ≤ 0.011, timecycle colour-cycle) | not a jump |
| Display gamma | `[GtaPrefs] gamma baseline in place … gamePower=0.898 pinned=1.20 wrote=0` (both sides) | pin holding, no device writes → not the jump |
| **Game directional light `pDirect` (slot-0)** | **`[PipeLights] col0` (= pDirect, `pipeline_lights.cpp:8`) swings 1.000 ↔ 0.123 ↔ 0.156 ↔ 0.500 ↔ 0.126 ↔ 0.223 ↔ 0.096 every second through the window** — the vanilla per-entity rewrite `SetLightColoursForPedsCarsAndObjects(fMult 0.05..1.0)` (`main_lights.cpp:457-458`, hook `:875/:1007`); the canonical ONE-state pin (`main_lights.cpp:452+`) is cutscene-gated | **ROOT CAUSE (upstream, out of my files):** which value a world/vanilla draw samples depends on render order — turning the camera reorders the frame → whole-frame brightness jumps between discrete pDirect states. Vehicles already escape it (`[VehSun] used=pin col=(0.260,…)` stable through the whole window — why the car in the user's pair reads consistent); peds have `chars_ambient`; **world/vanilla draws sample the live value** |
| Bloom / radiosity / height fog | `threshold=1.80 intensity=0.12`, `RadOut … addMax=0.137`, `hfog=1` — continuous content dependence (sky share in frame), not discrete jumps | contributing shading, not the jump; no change (not my files) |

So: on this build our postfx chain produced **identical** exposure/grade at both moments (receipts above); the discrete two-state jump lives in the **light path** (pDirect per-entity fMult), and the target-side invariance is partly an artifact of the §12 floor-pin — hence hardening on BOTH sides: in-scope target smoothing/peak-hold here, pDirect pin proposal routed out.

### 13.2 In-scope fix — mechanism chosen

Per the brief's two options, **both** were implemented (they compose):

1. **Asymmetric sceneLuma slew** (`postfx_colourfilter_modern.cpp:578-613`): UP `kEyeLumaUpRate = 8.0 /s` (near-instant — brightening follows immediately), DOWN `kEyeLumaDownRate = 0.5 /s` (dusk/zone/jitter darkening can only ease). Kills bucket snaps in `[Contrast]`/PostGrade on any timecycle jitter, and makes the grade feed rotation-robust even if a future path feeds it a view-sensitive signal. Contract comment mirrored at `Tonemap.hlsli:315-322`.
2. **Peak-hold on the eye target** (`:1091-1153`): `effTgt = s_eyePeak` where a rising raw target updates the peak **instantly**; a falling one is **held at 100 % for `kEyePeakHoldMs = 3000 ms`, then decays toward the live target at the dark rate `kEyeDarkRate = 0.8 /s`** (τ 1.25 s). The deadband/rate step, the 0.60–1.60× band and the [0.15, 8.0] absolute clamp all measure against `effTgt`, so:
   - any upward target change → eye follows at 9.0/s (instant) — *brightness only goes up immediately*;
   - any downward target change → held 3 s at the recent max, then eased at 0.8/s — *the brightest point is never lost and never jumps down*;
   - the stage remains inside every §12 bound (band vs peak-held target, absolute clamp, dt cap 100 ms) — cutscene/auto still bypass and now also **reset the peak state** (`:1114-1116`) so a pin can never leak a 3 s bright hold into gameplay; `legacyFaithful` never reaches this code.

Constants: `kEyeLumaUpRate 8.0/s` (`:598`), `kEyeLumaDownRate 0.5/s` (`:599`), `kEyePeakHoldMs 3000` (`:1096`), peak decay = `kEyeDarkRate 0.8/s` (`:1147`), band 0.60–1.60× / abs [0.15, 8.0] / dt 0.10 s unchanged (§12).

### 13.3 Receipts to expect (proof plan)

| Scenario | `[EyeAdapt] ease … pk=… clamp=…` (throttled 2 s) proves |
|---|---|
| Steady dusk | `exp == tgt == sm == pk`, `rate=0.0/s`, `clamp=0` — **no drift, no jump** |
| Target drops (camera-turn content change / dusk travel) | same line first shows `pk > tgt` held (3 s), `exp` still at `pk` → subsequent lines show `pk` walking down slowly (~0.8/s) — **brightest point held, descent slow** |
| Target rises (turn toward bright / zone exit) | `pk == tgt` on the same line, `exp` catches at `rate=9.0/s` — **instant bright** |
| Cutscene → gameplay | no `pk` residue from the pin (peak reset on the gated path) |
| Any bound hit | `clamp=1` (existing §12 field) |

### 13.4 Routed upstream (not edited — lane ownership)

**Proposal for the light lane (main_lights.cpp):** extend the canonical ONE-state pin (`main_lights.cpp:452+`, currently cutscene-gated via `CutsceneLight_GateActive`) to gameplay world draws — pin `pDirect` once per `CTimeCycle::Update` tick for all vanilla/world consumers (vehicles already have the local pin `vehicle_specular.cpp:221-322`, receipts `[VehSun]`), so `[PipeLights] col0` stops swinging 0.096↔1.000 (`pipeline_lights.cpp:8` receipt is the ready-made proof line). This is the discrete two-state frame jump itself; the §13.2 mechanisms guarantee our target side can never amplify or re-introduce it.

### 13.5 Validation (this round)

| Check | Command | Result |
|---|---|---|
| Syntax, `postfx_colourfilter_modern.cpp` (slew + peak-hold + receipt) | `cl /Zs …` (`%TEMP%\opencode\zs_aces20.bat`) | **MODERN_EXIT=0** (only pre-existing `C4005`) |
| Syntax, `menu_settings.cpp` (note row) | same bat | **MENU_EXIT=0** |
| Syntax, `postfx_luminance.cpp` (unchanged) | same bat | **LUMINANCE_EXIT=0** |
| Shaders (`Tonemap.hlsli` contract comment touched) | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** |
| Build / deploy / game | — | SKIPPED by brief |

### 13.6 §13.4 follow-through — gameplay pDirect colour pin (light-fmult-pin lane, 2026-12-31)

The routed upstream item (§13.4) is implemented in `src/core/main_lights.cpp` (report: `docs/reports/light-fmult-pin.md`): the canonical ONE-state value (`0.5 × DirectionalLightColourForFrame` = the 0.498 modal class) now also governs `pDirect` **colour** in gameplay, applied after the byte-exact original at the two per-entity lighting choke points (`0x735D90` setlcol → `glpGameplayPin("setlcol")`, `0x735D30` setamb → `glpGameplayPin("setamb")`, `main_lights.cpp:1023-1054`). Colour only: `pAmbient`, `rpLIGHTLIGHTATOMICS` flags and heading keep their vanilla gameplay owners; the cutscene path (`CutsceneLight_GateActive` / `CutsceneLight_Enforce`) and `legacyFaithful` are untouched. The value is re-read from the timecycle scalar on every call, so the day/night cycle is preserved and only the per-entity `fMult` micro-swing is removed (the `1.000 ↔ 0.096` `[PipeLights] col0` alternation). Receipts: `[PipeLights] … col0=(…) anyNaN=0 anyZero=0 pin=2` (pin: 0 none / 1 cutscene / 2 gameplay; `pipeline_lights.cpp:46`) and a throttled `[DirPin] pin=1 mode=gameplay col=(…) pins=… corr=…` line. `cl /Zs` exit 0 for both files. Residual routed: `weather_dir.cpp:52-57` still writes the full `1.0×` scalar at `Weather_Update` (only skips under the cutscene gate) — constant per frame, not order-dependent; see `light-fmult-pin.md` §6.

---

**Fix type: camera-turn brightness jump (peak-hold) | Duration: ~55 min | Files: src/render/postfx_colourfilter_modern.cpp (asymmetric slew @:578-613, peak-hold @:1091-1205), shaders/include/Tonemap.hlsli (contract comment @:315), src/core/menu_settings.cpp (eyeAdaptEase row @:803), docs/reports/aces20-official-alignment.md §13**

---

## 14. Tonemap output verification vs timecycle sky

User directive @426@: prove on-screen what the tonemap/post chain does to the timecycle sky colour ("doesn't end up looking all unreal engine"). Deliverable = the end-to-end path audit + a runtime CPU-side verification receipt.

### 14.1 Sky path audit (every hop, file:line, verdict)

Chain order is fixed by `postfx_colourfilter_switch.cpp`: 3D sky draw → pass-1 CF tint → tonemap (`ColourFilter_Modern`, :462) → CA/grain (:504/:511) → IV grade (:530) → motion blur (:539) → **height fog (:547, AFTER tonemap)** → god rays (:555).

| # | Hop | file:line | Effect on the sky | Verdict |
|---|---|---|---|---|
| 1 | Timecycle sky source (hour+weather interp) | game `CTimeCycle`; receipt `[WxHour]` | noon `tcSkyTop=(90,145,246)` = **deep blue** ✓ | source ✓ |
| 2 | A1 overcast sky lift (in-place `tc.skyTop/Bot` override) | `weather.cpp:160-216` | daylight + low-chroma only; noon gate = **−4.42 → 0 → NO-OP** (`[Overcast] A1 … gate=-4.42`) | gated override; blue sky untouched ✓ |
| 3 | Vanilla sky draw + cloud/sun sprites | game `CClouds` | grey cloud sprites are timecycle/weather content (legit "as blue as clouds allow") | content |
| 4 | **Pass-1 CF tint + brightness** | `postfx_colourfilter_modern.cpp:518,528,399-415` (TINT_STRENGTH 0.35, gains incl. `brightness`) | noon `tint=(1.034,0.965,0.789)` → sky (90,145,246)→(93,140,194): **blue −52 codes, chroma B−R 156→101 (−35%)** ← largest single hue hop | timecycle-derived (colorcycle.dat warm midday grade) but **overrides toward warm** |
| 5 | Colour-cycle evening quadratic ease | `postfx_colorcycle.cpp:97-106` (buckets 5-7 = 19-24 h) | reshapes rgba1/rgba2 ONLY in the evening; endpoints preserved (0→0, 1→1); **noon bucket unaffected** ✓ | timecycle-table shaping (evening only) |
| 6 | Exposure contract | `postfx_colourfilter_modern.cpp:660-700` + ease `:1245+` | neutral scale of ratios; noon exp = 0.185 @ slider 191 (MID → 0.248) | preserving (hue), brightness per §12 contract |
| 7 | SoftKnee | `Tonemap.hlsli` shared stage | tiny highlight compression | preserving |
| 8 | **OpAces20 per-channel curve** | `TonemapLUT.hlsl:141+` | per-channel chroma reshape = ACES-inherent hue drift (§2) | reshaping (inherent, documented) |
| 9 | LinearToSRGB | `Tonemap.hlsli:290-296` | monotone per-channel encode | preserving (encode) |
| 10 | **PostGrade hue-preserving levels (op2)** | `Tonemap.hlsli:406-437` (`hueOp>0.5`, yellow lane) | luma-only curve + RGB rescale → **hue/chroma ratios survive exactly**; noon amt=1.00 gain 1.45 | preserving ratios on op2; ops 0/1/3/4/5/6 keep the per-channel path (`hueOp=0`) |
| 11 | FilmicGrading | `Tonemap.hlsli:494-530` | warm shadow/highlight tints (small at noon sky luma≈0.55: shadow0, highlight≈0.02), **midtone saturation ×1.3 (`:514` — RE-saturates)**, highlight desat 0.2 (kicks ≥0.7 luma) | mild reshaping; partly counteracts desaturation ✓ |
| 12 | blackLift + PivotCurve | `TonemapLUT` main; `Tonemap.hlsli:550+` | bl=0.014 lift, lows=−0.037 | minor |
| 13 | IV grade | `switch:530` (`desat=0 gamma=1 exposure=1 vig=(0.08,0.72,1.25)`) | vignette only | preserving ✓ |
| 14 | CA / film grain | `switch:504/511` | local high-frequency | preserving |
| 15 | **Height fog (downstream of tonemap)** | `switch:547`; `postfx_atmos.cpp:503` `kFogMax=0.94`, resolver `:440-660` (new 2027-01-01 hybrid) | noon receipt `fogFracFar=0.940 colour=timecycle (0.36,0.25,0.19)` → far field / horizon veiled **94 % warm-grey** ← prime grey-sky suspect | timecycle-coloured but **overrides sky heavily** |
| 16 | A4 CF tint gate | `postfx_colourfilter_modern.cpp:528` | noon gate<0 → strength fixed 0.35 | gated ✓ |

### 14.2 `[SkyCheck]` runtime verification receipt (NEW)

`postfx_colourfilter_modern.cpp:208-370` (CPU model, mirror contract) + `:1583-1627` (throttled `dbglog_throttle("sky_check")` ≈2 s), placed after the c5-c8 uploads so it models **exactly the uploaded constants**:

```
[SkyCheck] tcSky=(90,145,246) exp=0.185 op=2 tint=(1.034,0.965,0.789)
           srgb=(a,b,c) post=(d,e,f) delta=47.3 hue=1 model=1
```

- Model chain (mirrors `TonemapLUT.hlsl main()`): `tcSkyTop/255 → pass-1 tint gains (gated on pass-1 actually drawing) → exposure → SoftKnee → operator → LinearToSRGB → PostGrade (hue branch iff op==2) → FilmicGrading → blackLift → PivotCurve`.
- Operators modelled: **0, 1, 2 (Bright-fit, `ACES20_OFFICIAL_SDR=0` mirror), 4** — `model=1`; ops 3/5/6 print `model=0`, `delta=-1`.
- `delta` = max |post×255 − tcSkyTop| (8-bit units) = total sky travel; `tint`/`srgb`/`post` localise the hop; `hue` = PostGrade hue-preserving branch active.
- **Height fog is NOT in postEst** (it runs after the tonemap) — its hop is read from the existing `[DrawHeightFog] … fogFracFar=… colour=…` line.
- No GPU readback; `[Tonemap] VAL` / `[Contrast]` / `[Sat]` formats untouched; new tag on purpose.

Mirror contract: any constant change in `TonemapLUT.hlsl`/`Tonemap.hlsli` (operator constants, grade, FilmicGrading, PivotCurve) must be mirrored in the `cfSky*` helpers — same rule as `kRange*C`/`kChromaSaturation`.

---

## 15. Mid-day brightness + noon sky desaturation

Evidence @442@: noon 12:50 beach — (1) scene not "mad bright", (2) sky flat grey with no blue. Correlated against the live session `skygfx_dbg.log` (2027-01-01 11:33+, **new build with baseline 0.52 + peak-hold + hue-preserving PostGrade all live**).

### 15.1 Noon brightness — contract verified, suspects ruled out

| Check | Receipt (real 12:04-12:05, clk 12:35-12:52) | Verdict |
|---|---|---|
| Brightness contract identity | `[GtaPrefs] slider=191 factor=0.746 baseExp=0.388 (mid 256 -> 0.520 identity)` | §12 baseline live ✓ |
| Noon exposure | `[EyeAdapt] ease exp=0.185 tgt=0.192 sm=0.185 dark=0 garage=1.000 base=0.388 sExp=0.551 pk=0.192 clamp=0` | **NOT floor-pinned** (0.185 > 0.150 — §12 fix works) |
| At MID slider | 0.185 / 0.746 = **0.248** | ≈ the shown-good 12:34 exposure 0.26 ✓ identity-at-mid holds |
| Eye-adapt dark-latch | `dark=0`, and `shl=0.54/1.00` flickers with **`garage=1.000`** | §11 latch gate live — shelter flicker does NOT darken noon ✓ |
| night floor | `VAL … night=0.00 nfloor=0.00` | not engaged ✓ |
| Contrast amt | `[Contrast]` amt=1.00 (gain 1.45) at noon | brightening, not the cause ✓ |
| Gamma pin | `gamePower=0.939 pinned=1.20 wrote=0` | by design (single application via exposure): pinned curve ≈0.84× the game's own curve at slider 191 — moving brightness into the slider is the contract |

**Root cause of "not mad bright":** the user's slider sits at **191 (75 % of MID)** under the relative-to-MID contract — noon then runs exp 0.185 instead of the identity 0.248. Nothing is broken; **fix = raise the in-game brightness slider to MID (256)** (then noon exp ≈ 0.248 ≈ the reference-good frame). Contributing veil: the 0.94 height fog (§15.2) + warm pass-1 tint also read as "dim/hazy".

### 15.2 Noon sky desaturation — where the blue goes (budget for tcSkyTop (90,145,246))

| Hop | Blue after | Loss | Owner |
|---|---|---|---|
| Pass-1 tint `(1.034,0.965,0.789)·0.966` | (93,140,194) | **−52 codes, chroma −35 %** ← biggest single hop | `postfx_colourfilter_modern.cpp:518-415` (tint constants) — my file but behaviour edit beyond this lane's receipt scope → snippet B |
| Exposure + SoftKnee + OpAces20 + sRGB | quantified live by `srgb=` | per-channel ACES drift (mild, inherent) | documented §2 |
| PostGrade (op2 hue branch) | ratios preserved exactly | 0 | `Tonemap.hlsli:406-437` ✓ already fixed (yellow lane) |
| FilmicGrading | midtone sat ×1.3 restores some | partial offset | `Tonemap.hlsli:494-530` |
| **Height fog after tonemap** | `fogFracFar=0.940 colour=(0.36,0.25,0.19)` | **94 % warm-grey veil on far field/horizon** ← prime "flat dead grey" suspect | `postfx_atmos.cpp:503` + resolver — orchestrator/atmos lane → snippet A |

The `[SkyCheck]` receipt proves this split live: `tint=` shows the warm gain, `srgb=` vs `post=` shows what our tonemap+grade add, and the `[DrawHeightFog]` line shows the downstream veil.

Also noted in the shot (tracked elsewhere, NOT edited here): **neon-yellow palms/trees** (fix-B headroom blend unbuilt — yellow lane `ses_d34d91134ffe68PzYlAPZM8Ce2`) and the **horizontal mid-screen band** (height-fog viewport leak, atmos lane, fix unbuilt).

### 15.3 Recommended corrections (precise snippets for orchestrator-owned files)

**Snippet A — sky/fog veil (`postfx_atmos.cpp`, atmos lane):** the analytic fog has no sky exclusion; at `kFogMax=0.94` the far field/horizon takes a 94 % warm wash. Either fade the far fraction by view-ray elevation (sky rays → 0), or drop `kFogMax` toward the previous 0.15-0.35 band for rays above the horizon:
```cpp
// postfx_atmos.cpp resolver, after fogFracFar is computed (~:651):
float elev = ...; // normalized view-ray elevation (0 horizon .. 1 zenith)
fogFracFar *= (1.0f - smoothstep(0.15f, 0.45f, elev)); // sky gets ~0 fog
```
(keep the tracked viewport-band leak fix separate).

**Snippet B — pass-1 blue cut (`postfx_colourfilter_modern.cpp:518`, my file, needs orchestrator sign-off as a look change):** gate the warm CF tint by sky chroma exactly like A1 does:
```cpp
// after TINT_STRENGTH is set (~:528):
if(tc.skyTopB - tc.skyTopR > 48)      // blue-sky frame (A1's own threshold)
    TINT_STRENGTH *= 0.5f;            // 0.35 -> 0.175: keeps noon sky blue
```
Measure with `[SkyCheck] tint=` before/after; `delta` must drop toward the sRGB-only floor.

**User-side:** brightness slider → MID 256 for the identity-peak noon (§15.1).

### 15.4 Validation (this round)

| Check | Command | Result |
|---|---|---|
| Syntax, `postfx_colourfilter_modern.cpp` (SkyCheck model + receipt) | `cl /Zs …` (`%TEMP%\opencode\zs_aces20.bat`) | **MODERN_EXIT=0** (only pre-existing `C4005`) |
| Syntax, `postfx_luminance.cpp` / `menu_settings.cpp` (unchanged) | same bat | **LUMINANCE_EXIT=0**, **MENU_EXIT=0** |
| Shaders | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (no HLSL touched this round — run to confirm tree green) |
| Build / deploy / game | — | SKIPPED by brief (no build/taskkill; `[SkyCheck]` lines to verify next run) |

**Fix type: noon sky/brightness evidence | Duration: ~40 min | Files: src/render/postfx_colourfilter_modern.cpp (SkyCheck model @:208-370, receipt @:1583-1627), docs/reports/aces20-official-alignment.md §15**

**Fix type: tonemap output verification | Duration: ~35 min | Files: src/render/postfx_colourfilter_modern.cpp ([SkyCheck] CPU model + receipt), docs/reports/aces20-official-alignment.md §14**

---

**Fix type: ACES2.0 official alignment + eye-adaptation design (final sections) | Duration: ~75 min | Files: src/render/postfx_colourfilter_modern.cpp (baseline 0.52 @:193, bounds @:1081-1159), src/core/menu_settings.cpp (eyeAdaptEase note row @:803-816), docs/reports/aces20-official-alignment.md §12**

**Fix type: eye-adaptation asymmetric design + noon auto-darkening fix | Duration: ~55 min | Files: src/render/postfx_colourfilter_modern.cpp (dark latch + garage gate, ease), docs/reports/aces20-official-alignment.md §11**

**Fix type: ACES2.0/ACEScc official alignment + settings exposure | Duration: ~95 min | Files: shaders/ps/TonemapLUT.hlsl, shaders/include/Tonemap.hlsli, src/core/menu_settings.cpp, src/render/postfx_luminance.cpp, src/render/postfx_colourfilter_modern.cpp, docs/reports/aces20-official-alignment.md**

**Fix type: eye-adaptation asymmetric design | Duration: ~40 min (of the above) | Files: src/render/postfx_colourfilter_modern.cpp, src/render/postfx_luminance.cpp, shaders/include/Tonemap.hlsli (contract comment), src/core/menu_settings.cpp (eyeAdaptEase note row), docs/reports/aces20-official-alignment.md §8**

---

## 16. Sky fixes A+B (signed off)

User signed off **both** §15.3 snippets (A = height-fog veil on sky rays, B = warm CF tint on a blue sky). Implementation lane only — game CLOSED, no build/deploy/INI/GTA writes; runtime receipts below are the expected lines for the next launch. `HeightFog.hlsl` was edited (sanctioned by the brief for fix A: the fade is per-pixel view-ray elevation, which only the shader can evaluate); the landed family split (`skyCap=0.40`, `geoFam`, `farRamp`) is **not** restructured — fix A multiplies the sky-family value *after* `min(totalFog, skyCap)`.

### 16.1 Fix A — elevation fade of the far-field veil on SKY rays

| file:line (working tree) | change |
|---|---|
| `src/render/postfx_atmos.cpp:336-360` | fix-A contract block + `kSkyElevFadeLo = 0.15`, `kSkyElevFadeHi = 0.45` |
| `src/render/postfx_atmos.cpp:424-430` | `[PostFX] DrawHeightFog` appends ` elevFade=%.2f..%.2f` (all legacy fields + order unchanged; append-only, same contract as `skyCap`) |
| `src/render/postfx_atmos.cpp:717-734` | c2 upload: `.z/.w` now carry the fade bounds (the former `-nf/(f-n)` / `f/(f-n)` pair was uploaded there but **never read** by `HeightFog.hlsl`, which uses only `.xy`). c0-c8 are saved before the draw and restored after it (`atmosRestorePSConsts`, incl. the SEH path) → no other pass observes these slots |
| `shaders/ps/HeightFog.hlsl:76-81` | c2 contract comment |
| `shaders/ps/HeightFog.hlsl:127-136` | bound guard: stale/zero/non-finite upload → fallback `0.15..0.45` (same pattern as the `skyCap` guard) |
| `shaders/ps/HeightFog.hlsl:217-227` | the fade itself (after `fogSky = min(totalFog, skyCap)`) |

**Math** (far sky ray, EXTRASUNNY_LA-class `tau0≈2.99 → f0≈0.95`; `horizon = e^(−8z)`, `z = sin θ`; distance term only — the height term rides the same `horizon` weight and is scaled by the same factor):

* before: `fogSky = min(0.95 · e^(−8z), 0.40)`
* after: `fogSky × (1 − smoothstep(0.15, 0.45, z))` (manual `t²(3−2t)` form, C0/C1 like every other smoothstep in the file)

| elevation θ | z = sin θ | before | after | note |
|---|---|---|---|---|
| 0° (horizon) | 0.00 | 0.400 (cap) | **0.400** | horizon/cloud band unchanged (factor exactly 1) |
| 5.7° | 0.10 | 0.400 (cap) | **0.400** | unchanged |
| 8.6° | 0.15 | 0.286 | **0.286** | fade start (factor 1) |
| 11.5° | 0.20 | 0.192 | **0.178** | |
| 15° | 0.26 | 0.119 | **0.083** | −30 % |
| 17.5° | 0.30 | 0.086 | **0.043** | −50 % |
| 22.3° | 0.38 | 0.045 | **0.006** | |
| 26.8°+ | ≥0.45 | 0.026 | **0.000** | graded sky colour fully restored |

**Preserved / proven**
- **`skyCap=0.40` family split untouched** (`postfx_atmos.cpp:534`, `HeightFog.hlsl` `geoFam`/`farRamp`/`fogSky=min(...)`): the cap is applied *before* the new multiply, and every ray at/below the fade start gets factor `1.0` — the fog lane's horizon-haze/cloud-layering look (`fog-cloud-blend.md` F2/F3) is byte-identical.
- **Geometry family byte-identical**: `geoFam` requires a downward ray (`planeHit` needs `down>0`), so `max(rayDir.z,0)=0 → efT=0 → factor 1`; the far-edge swallow to 1.0 and the mid-field hybrid calibration are untouched.
- **Deep-night anchor untouched**: `postfx_atmos.cpp:301-331` (`skyLuma`/`night`/`fogDensityMult`) is in `Atmos_Resolve`, upstream of and unedited by this lane (first edit lands at :336); `fogFracFar` keeps its documented curve meaning (`fog-cloud-blend.md` last section) — it is a receipt value only, no uploaded constant changed for it.
- **legacyFaithful**: the fix lives after the `postfx_lf()` early return (`postfx_atmos.cpp:441`) and in a shader that legacy never binds (the pass returns before any draw/upload), so legacy frames are byte-identical.
- **Weather/night colour shifts**: fog colour, `wxMult`, `distBeta`, `kSkyFalloff=8.0` (`:541`) and all resolver inputs unchanged.

### 16.2 Fix B — chroma-gated CF tint

| file:line (working tree) | change |
|---|---|
| `src/render/postfx_colourfilter_modern.cpp:538-571` | gate block, **after** the A4 block + its `[Overcast]` receipt (so that line keeps printing the pre-gate strength) and immediately before the `red.r/green.g/blue.b` gain build |
| `src/render/postfx_colourfilter_modern.cpp:1746-1751` | `[SkyCheck]` appends ` tintGate=%d` (`tintGateB`) |

```cpp
int tintGateB = 0;
if(!PostFxCutsceneActive()){
    const CColourSet &bTc = CTimeCycle__m_CurrentColours;
    const float bTopL = (0.299f*bTc.skyTopR + 0.587f*bTc.skyTopG + 0.114f*bTc.skyTopB)/255.0f;
    if((float)(bTc.skyTopB - bTc.skyTopR) > 48.0f && bTopL > 0.25f){
        TINT_STRENGTH *= 0.5f;      // 0.35 -> 0.175
        tintGateB = 1;
    }
}
```

- chroma threshold `48` = A1's own `kOvercastChromaNone` (`weather.cpp:109`); luma floor `0.25` = A1's own `kOvercastSkyLMin` (`weather.cpp:107`) — both gates are the timecycle sky signal already read in this file (`tc.skyTop*`, :845/:1711+).
- **Math (noon, `tcSkyTop=(90,145,246)`, pass-1 gains incl. brightness `(1.034,0.965,0.789)` from §14.1):** the luma-normalised tint (`luma(u)=1`) forces `b = Σ wᵢ·gᵢ = 0.299·1.034 + 0.587·0.965 + 0.114·0.789 = 0.9656` (brightness, i.e. `luma = 0.328` — consistent with `brightness = 0.90+0.20·luma`). Halving the strength maps every gain `g → (g + b)/2`, so:

| gain | before (S=0.35) | after (S=0.175) |
|---|---|---|
| red.r | 1.034 | **1.000** |
| green.g | 0.965 | **0.9653** |
| blue.b | 0.789 | **0.8773** |

  sky pixel after pass 1: before `(93,140,194)` → after `(90,140,216)` = **+22 blue codes** (−52 → −30 vs the timecycle source), chroma B−R 156→101 (−35 %) → 156→126 (**−19 %**). `[SkyCheck] delta` (max |post−tcSkyTop|) must drop toward the sRGB-only floor — runtime-confirm next launch.
- **Night identity proof** (static scan of the shipped `E:\games\gtasa_skygfx_plus\data\timecyc.dat`, 184 rows = 23 weathers × 8 hour slots): the chroma test alone passes **2 night rows** — EXTRASUNNY_SF Midnight `(10,36,65)` B−R 55 / luma 0.124 and 5AM `(4,32,66)` B−R 62 / luma 0.108 — both **blocked by the luma floor**, and 10PM never passes chroma (max B−R 40). Gate fires on 38/184 rows only: 6AM 10, 7AM 9, Midday 10, 7PM 4, 8PM 5 → **0 night fires**, so night tint gains, `[SkyCheck]` values, `[Overcast] A4` and `[PostFX] ColourFilter_Modern grading` are value-identical at night.
- **Preserved:** exposure contract untouched (`kGtaTunedBaseExposure` :193, `gradeLuma` daylight gate :840, dark-latch, peak-hold, asym slew — zero edits in that region); `brightness`/clamp computed after the gate are unchanged in structure; cutscene pin excluded exactly like A4; `legacyFaithful` never reaches the line (`postfx_lf()` early return :411).
- **Interaction note (flagged, not a bug):** an A1-lifted overcast sky `(80,80,80)→(90,130,185)` has B−R 95 > 48 and luma 0.51, so the gate also fires there and composes with A4 → effective strength `0.35 − 0.20·gate` then `×0.5` = **0.075 at full A1 gate** (A4's own receipt still prints `0.150`, pre-gate). Directionally both gates neutralise toward the sky's own colour, which is what A1/A4 were built for; exclude `g_bldSkyGate > 0` frames in a follow-up only if the user wants the overcast grade warmer.

### 16.3 Receipts to expect (next launch)

```
[SkyCheck] tcSky=(90,145,246) exp=0.185 op=2 tint=(1.000,0.965,0.877) srgb=(...) post=(...) delta=<lower than before> hue=1 model=1 tintGate=1
[PostFX] DrawHeightFog: density=… maxFog=0.94 dist=… fogFracFar=0.940 … skyCap=0.40 elevFade=0.15..0.45
```
All pre-existing fields keep their values/order; only the sanctioned appends (`tintGate=`, `elevFade=`) are new. Night frames: same lines with `tintGate=0` and byte-identical pre-existing values; `[Overcast] A4 …` byte-identical in every frame (Fix B runs after it).

### 16.4 Validation (this round)

| Check | Command | Result |
|---|---|---|
| Shaders (incl. edited `HeightFog.hlsl`) | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** — `PASS: HeightFog.hlsl` |
| Syntax, `postfx_atmos.cpp` | `cl /Zs …` (`%TEMP%\opencode\zs_skyfixes.bat`) | **ATMOS_EXIT=0** (warnings: pre-existing `C4005`; `C4805` at `:1153` = untouched `DrawGodRays` blend guard, present at HEAD:745) |
| Syntax, `postfx_colourfilter_modern.cpp` | same bat | **MODERN_EXIT=0** (only pre-existing `C4005`) |
| Night anchor / A4 / exposure contract | code diff scoping (edits at atmos `:336-360,:424-430,:717-734`; modern `:538-571,:1746-1751`) | untouched ✓ |
| Build / deploy / game / runtime receipts | — | SKIPPED by brief (no build/taskkill); `resources/cso/HeightFog.cso` refreshes on the next normal build |

**Fix type: sky fixes A+B | Duration: ~50 min | Files: src/render/postfx_atmos.cpp (fade bounds :336-360, receipt :424-430, c2 upload :717-734), shaders/ps/HeightFog.hlsl (guard :127-136, sky-family fade :217-227), src/render/postfx_colourfilter_modern.cpp (tint gate :538-571, [SkyCheck] tintGate :1746-1751), docs/reports/aces20-official-alignment.md §16**
