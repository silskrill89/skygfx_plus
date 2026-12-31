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
| `src/core/menu_settings.cpp:751-758` | Operator tooltip += `6 = ACEScc` + restart-clamp NOTE | §3.3 |
| `src/core/menu_settings.cpp:761-770` | **NEW rN row** `aces20Tonescale` (constants, mid-slope, official switch) | §7 |
| `src/core/menu_settings.cpp:772-779` | **NEW rN row** `acesccMode` (spec anchors, slope/shoulder, persistence caveat) | §7 |
| `src/core/menu_settings.cpp:780-790` | **NEW rN row** `eyeAdaptEase` (deadband/rates/thresholds/receipts) | §8 |
| `src/render/postfx_luminance.cpp:484-491` | **NEW** `kAdaptLightBoost = 8.0`, `kAdaptLightMax = 10.0` | §8.3 |
| `src/render/postfx_luminance.cpp:526-548` | `ComputeCEAdaptSpeeds`: LIGHT rate = `min(eyeRate·8, 10)` (default **8.00/s**), DARK stays `eyeRate·0.5` (default **0.50/s**); receipt already prints both | §8.3 (auto=1 only; default path untouched) |
| `src/render/postfx_colourfilter_modern.cpp:556-592` | **NEW sceneLuma slew** (`kEyeLumaRate` 0.5/s, dt-normalized, dt≤0 snap) | §8.4 |
| `src/render/postfx_colourfilter_modern.cpp:978-1061` | **NEW asymmetric eye-adaptation ease** (deadband ±15 %, dark latch, rates 9.0/0.8, gates, throttled `[EyeAdapt] ease` receipt) | §8 |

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
| latch inputs | `interiorBlend ≥ 0.5` OR `shelterBlend ≥ 0.5` OR dark luma | reuse the existing dwell+ease zone state (`cfZoneEase`, 150 ms dwell, 3.0/s ramp) |
| `kEyeLumaRate` | **0.5 /s** | sceneLuma slew (§8.4) |
| CE auto rates (`postfx_luminance.cpp`) | LIGHT `min(eyeRate·8, 10)` = **8.00/s** at default, DARK = **0.50/s** at default | matches the 8-10 / 0.5-1.0 design bands (auto=1 only; default `tonemapAutoExposure=0` path never runs it) |

### 8.3 Behavior table

| Scenario | latch | rate | result |
|---|---|---|---|
| Normal daylight play, ±<15 % jitter | off | hold | **no movement** (stability) |
| Daylight dip > 15 % | off | 9.0/s | follows immediately, no lingering |
| Enter tunnel/interior/garage | ON (blend≥0.5 or luma<0.08) | **0.8/s** | slow fade to dark, ~2.9 s, cannot flap (hysteresis) |
| Exit dark → bright | any | **9.0/s** | instant return-to-normal (never a slow climb) |
| Night exterior (luma < 0.08) | ON | 0.8/s for dips | dark = slow, as designed |
| Cutscene | — | ease bypassed | `s_eyeExpSm` synced → pin byte-identical |
| `tonemapAutoExposure=1` | — | ease bypassed (shader EMA owns it); CE LIGHT/DARK rates fixed §8.3 | default path byte-identical |
| `legacyFaithful` | — | never reaches any edit | `postfx_lf()` returns above |

### 8.4 `[Contrast]` bucket-jump fix (directive 5)

`amt = saturate((sceneLuma − 0.28)/0.18)` (`Tonemap.hlsli:399`) is continuous, but **raw** sceneLuma could jump the whole 0.18 window in one tick (weather/interpolation jitter), snapping the bucketed receipt between 0.00 and 1.00 and visibly re-grading the frame. Fix: **slew-limit sceneLuma at its source** (`postfx_colourfilter_modern.cpp:556-592`, 0.5/s, dt-normalized) — every consumer (exposure reciprocal, toe/grade/night floor, `c5.z` → PostGrade + `[Contrast]`) now sees the smoothed signal. A real zone change (0.4 → 0) still completes in ~0.8 s (reads as a fade), a 0.05 spike moves 0.008/frame and never reaches a bucket edge. No HLSL constant or receipt format changed; contract documented at `Tonemap.hlsli:315-320`.

### 8.5 Receipts to expect (formats preserved; new line throttled 2 s)

| Receipt | Expect |
|---|---|
| `[EyeAdapt] ease exp=… tgt=… sm=… dark=0 rate=0.0/s band=+-15% luma=… int=… shl=…` | every 2 s in normal play: **rate=0.0, exp==sm** = no-swing proof |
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

**Fix type: eye-adaptation asymmetric design + noon auto-darkening fix | Duration: ~55 min | Files: src/render/postfx_colourfilter_modern.cpp (§627-657 dark latch + garage gate, §1009-1079 ease), docs/reports/aces20-official-alignment.md §11**

**Fix type: ACES2.0/ACEScc official alignment + settings exposure | Duration: ~95 min | Files: shaders/ps/TonemapLUT.hlsl, shaders/include/Tonemap.hlsli, src/core/menu_settings.cpp, src/render/postfx_luminance.cpp, src/render/postfx_colourfilter_modern.cpp, docs/reports/aces20-official-alignment.md**

**Fix type: eye-adaptation asymmetric design | Duration: ~40 min (of the above) | Files: src/render/postfx_colourfilter_modern.cpp, src/render/postfx_luminance.cpp, shaders/include/Tonemap.hlsli (contract comment), src/core/menu_settings.cpp (eyeAdaptEase note row), docs/reports/aces20-official-alignment.md §8**
