# Distance fog — vanilla match + hybrid curve (linear near / Koschmieder far)

Date: 2027-01-01 (UTC) · Lane: distance fog (vanilla match + scope extension) · Status: code complete, `cl /Zs` + `--check-shaders` green, runtime capture pending

User request (@270@): our distance fog is "slightly missing compared to vanilla but very close" — extract vanilla's real fog curve, quantify the gap, tune to match. Scope extension (@271@): "do the ramp to do math with the original one so that it does first half up to point like vanilla and rest accurate" → **hybrid curve**: vanilla-linear first half, original Koschmieder beyond, joined smoothly (C0/C1), multipliers once, 94 % ceiling.

## 1. Vanilla's actual distance-fog curve (file:line + values)

**Law.** RenderWare runs `rwFOGTYPELINEAR` fog between the camera fog distance and the far clip, so opacity ramps **linearly 0 → 1 from `FogSt` to `FarClp`**:

```
opacity(d) = clamp((d − FogSt) / (FarClp − FogSt), 0, 1)     colour = skyBot (pure)
```

| fact | source |
|---|---|
| timecyc parse: `fFarClip, fFogStart` = columns 28/29 | `gtasa_src-main/Init_overlay.cpp:3351` (sscanf), stored `:3386-3387` (`m_fFarClip[i][W]`, `m_fFogStart[i][W]`) |
| camera set every frame: `RwCameraSetFarClipPlane(GetFarClip())`, `RwCameraSetFogDistance(GetFogStart())` | `gtasa_src-main/Main.cpp:1897-1898` (also `:1917-1918`, `:2936-2937`, `:4259-4260`) |
| fog enabled linear + colour for geometry pass | `gtasa_src-main/Main.cpp:1920-1922` (`FOGENABLE TRUE`, `FOGTYPELINEAR`, `FOGCOLOR = GetFogRed/Green/Blue`); `handy.cpp:128-131` (`DefinedState`) |
| **fog colour = timecycle skyBot exactly** (no skyTop mix, no desat, no darken) | `gta-reversed/source/game_sa/TimeCycle.h:165-167` — `GetFogRed() { return GetSkyBottomRed(); }` |
| current values come from the interpolated colour set (box lerp, altitude cap, fog reduction) | `gta-reversed/TimeCycle.cpp:164-165` (store), `:411-417` (box lerp), `:439-442` (box farClip min), `:494-499` (farClip → ≤1000 above 500 m altitude), `:367` (`m_FogReduction` raises farClip) |
| RW math: `fogData.start = cam->fogPlane` (FogSt), `fogData.end = cam->farPlane` (FarClp), `range = 1/(start−end)`; VS `factor = clamp((w − fogEnd)*fogRange)`; PS `color = lerp(fogColor, color, factor)` → linear ramp | re3 vendor librw `src/d3d/d3ddevice.cpp:1287-1289`, `shaders/default_VS.hlsl:48`, `shaders/default_PS.hlsl:17` (RW API mirror; `GTA SA RE/RenderWare/RwCamera and RpWorld.md:30` — "fogPlane: Fog start distance") |
| sky/clouds are drawn outside the fog-enabled window (clouds force `FOGENABLE=0`) | `distance-fog.md` §2 inventory; vanilla sky gradient uses fog colour as its horizon band (`Main.cpp:1811-1878`) |

**Per-weather midday values** — `E:\games\gtasa_skygfx_plus\data\timecyc.dat` (the file the engine loads; FarClp/FogSt identical to the retail PC 1.00 copy `UndefinifiedGrove-pc_1.00/data/timecyc.dat` where rows align — that retail copy is missing one `RAINY_COUNTRYSIDE` row (183 vs the engine's expected 184 = 23×8, `Init_overlay.cpp:3336-3341`), so a naive column diff shifts after it). Data-row line numbers:

| weather | line | FarClp | FogSt | weather | line | FarClp | FogSt |
|---|---|---|---|---|---|---|---|
| EXTRASUNNY_LA | 12 | 800 | 10 | SUNNY_VEGAS | 202 | 1000 | 10 |
| SUNNY_LA | 31 | 800 | 100 | EXTRASUNNY_VEGAS | 221 | 1000 | 10 |
| EXTRASUNNY_SMOG_LA | 50 | 800 | 10 | CLOUDY_VEGAS | 240 | 1000 | 10 |
| SUNNY_SMOG_LA | 69 | 800 | 80 | EXTRASUNNY_COUNTRYSIDE | 259 | 1500 | 65 |
| CLOUDY_LA | 88 | 700 | −22 | SUNNY_COUNTRYSIDE | 278 | 1500 | 65 |
| SUNNY_SF | 107 | 455 | 66 | CLOUDY_COUNTRYSIDE | 297 | 1150 | −22 |
| EXTRASUNNY_SF | 126 | 455 | 66 | RAINY_COUNTRYSIDE | 316 | 650 | 5 |
| CLOUDY_SF | 145 | 1150 | −22 | EXTRASUNNY_DESERT | 335 | 1500 | 111 |
| RAINY_SF | 164 | 650 | 5 | SUNNY_DESERT | 354 | 1500 | 111 |
| FOGGY_SF | 183 | 250 | −30 | SANDSTORM_DESERT | 373 | 150 | −111 |
| | | | | UNDERWATER | 392 | 300 | 5 |

Notes: `FogSt` may be **negative** (−22…−30 cloudy/foggy, −111 sandstorm) = fog already at the camera; `FarClp` floor among gameplay weathers is **150** (FOGGY/SANDSTORM). Vanilla encodes per-weather density *in these two columns* — it has no extra density multiplier.

## 2. Gap quantified (old Koschmieder build vs vanilla, ground level, 400 m / 800 m)

Old curve = distance-fog.md law (exp anchored at visDist 0.65·span, opacity 0.80, cap 0.94, distStart floor 30 + 10 % fallback, distEnd floor 400). Weather multipliers as shipped (fog ×1.75, rain ×1.18, sand ×1.22, smog ×1.26, night ×1.10). Simulated with the exact CPU+shader arithmetic (height term hd = 0.00014 /m, H = 125 m, camera 5 m):

| weather | wx | vanilla 400 | old 400 | Δ | vanilla 800 | old 800 | Δ |
|---|---|---|---|---|---|---|---|
| EXTRASUNNY_LA | 1.00 | 0.49 | 0.63 | **+0.14** | 1.00 | 0.89 | **−0.11** |
| SUNNY_LA | 1.00 | 0.43 | 0.60 | +0.17 | 1.00 | 0.88 | −0.12 |
| CLOUDY_LA | 1.00 | 0.58 | 0.69 | +0.10 | 1.00 | 0.92 | −0.08 |
| SUNNY_SF | 1.00 | 0.86 | 0.82 | −0.03 | 1.00 | 0.94 | −0.06 |
| CLOUDY_SF | 1.00 | 0.36 | 0.47 | +0.11 | 0.70 | 0.78 | +0.08 |
| RAINY_SF | 1.18 | 0.61 | 0.77 | +0.16 | 1.00 | 0.94 | −0.06 |
| FOGGY_SF | 1.75 | 1.00 | 0.82 | −0.18 | 1.00 | 0.94 | −0.06 |
| SUNNY_VEGAS | 1.00 | 0.39 | 0.53 | +0.14 | 0.80 | 0.83 | +0.03 |
| EXTRASUNNY_COUNTRYSIDE | 1.00 | 0.23 | 0.45 | **+0.21** | 0.51 | 0.73 | **+0.21** |
| EXTRASUNNY_DESERT | 1.00 | 0.21 | 0.40 | +0.19 | 0.50 | 0.70 | +0.20 |
| RAINY_COUNTRYSIDE | 1.18 | 0.61 | 0.77 | +0.16 | 1.00 | 0.94 | −0.06 |
| SANDSTORM_DESERT | 1.22 | 1.00 | 0.70 | −0.30 | 1.00 | 0.93 | −0.07 |

**Root cause — one knob, not per-weather:** the **curve law**. An exponential `1−e^(−β(t−dS))` cannot track vanilla's straight line at both 400 m and 800 m with any single β (fitting both points for clear LA forces `dS ≈ 310 m`, which zeroes the 100–300 m band vanilla hazes at 11–37 %). It overshoots the mid field by 10–21 pp and — because it never reaches 1.0 and `kFogMax = 0.94` capped it — undershot the horizon by 6–12 pp where vanilla is exactly 100 % at FarClp. Secondary remnants: `distStart` floor 30 m + 10 % fallback (clear LA onset 80 m vs vanilla 10 m), `distEnd` floor 400 m (FOGGY 250 / SANDSTORM 150 pushed to 800 m). `skyFalloff` is not implicated (level ground rays → horizon factor = 1). The extension then split the law: vanilla-linear first half (fixes the mid field, bit-faithful), original exponential second half (keeps the far field the user calls "accurate").

## 3. Constants old → new (final state after lane + extension)

| constant | before lane | lane (linear pass) | **final (hybrid)** |
|---|---|---|---|
| distance law | `tauD = β·max(t−dS,0)`, β from visDist anchor | vanilla linear everywhere | **HYBRID**: vanilla linear `t ≤ join`; original Koschmieder `t ≥ join+window`; smoothstep τ-lerp across the 12.5 %-of-span window (`postfx_atmos.cpp:565-593`, `HeightFog.hlsl:122-151`) |
| `kFogMax` | 0.94 | 0.99 | **0.94** (extension ceiling spec; vanilla = 100 %, hybrid far value 92 % stays under it) |
| `distEnd` floor | 400 m (`:518`) | 150 m | **150 m** (authored gameplay minimum = FOGGY/SANDSTORM FarClp; invalid tc → 800 fallback) |
| `distStart` | floor ≥30 m + 10 % fallback | raw FogSt ∈ [−500, 0.6·distEnd] | **same raw** (vanilla 10 clear LA; negatives −22…−200 kept) |
| `c8.y` (beta) | `−ln(1−op)/visDist·wxMult` | ramp slope `wx·densityScale/span` | **original `−ln(1−op)/visDist·wxMult`** (segment B; `op = 0.62+0.20·key/0.002`, `visFrac = 0.75−0.20·tcScale` → 0.65, `visDist = dS+visFrac·span`) |
| `c3.z` | 0 | 0 | **wxMult** (segment A τ scaling; lerp linearity ⇒ multiplier lands on the combined τ exactly once) |
| join / window | — | — | **join = midpoint of [FogSt, FarClp]**; window = 0.125·span after join; `s = smoothstep` |
| guards | — | kept | span ≥1, visDist ≥1 fallback `0.65·span`, shader `dStart ∈ [−2000, dEnd−1]`, `beta ∈ [0,0.05]`, `wx ∈ [0.1,4]`, log floors 1e-4, NaN → no fog |

Unchanged: `kFogDensityScale 0.05` (height term), `kSkyFalloff 8`, height-term mapping (`heightFogDensity/Falloff/StartHeight`, `tcScale → tcDensity`), fog colour derivation, all gates, receipts, legacyFaithful.

## 4. Hybrid curve — diagram, join, continuity proof

### 4.1 Values (EXTRASUNNY_LA midday, FogSt 10 → FarClp 800, span 790, wx = 1; distance term only — height term adds ≈ +2 pp at 400 m, +1 pp at 800 m)

| t (m) | vanilla linear | pure Koschmieder (original) | **hybrid** | hybrid + height |
|---|---|---|---|---|
| 40 | 3.8 % | 8.8 % | **3.8 %** | 4.3 % |
| 100 | 11.4 % | 24.2 % | **11.4 %** | 12.6 % |
| 200 | 24.1 % | 44.3 % | **24.1 %** | 26.0 % |
| 400 | 49.4 % | 69.8 % | **49.4 %** | 52.0 % |
| 450 (in window) | 55.7 % | 74.1 % | **64.9 %** | 66.9 % |
| 504 (window end) | 62.5 % | 78.1 % | **78.1 %** | 79.5 % |
| 600 | 74.7 % | 83.7 % | **83.7 %** | 84.9 % |
| 800 | 100 % | 91.1 % | **91.1 %** | 92.1 % (cap 0.94) |

Pure-Koschmieder β on the current range: `β = −ln(1−0.80)/523.5 = 0.003074 /m` (visDist = 10 + 0.65·790).

### 4.2 Join choice + continuity proof

**Join = midpoint** of [FogSt, FarClp] per spec: `j = (10+800)/2 = 405 m`. **Window = [405, 503.75]** (W = 0.125·790 = 98.75 m, one-sided after the join so the first half stays pure vanilla through 400 m).

The two RAW formulas disagree at the join — `fVanilla(405) = 0.500` vs `fKosch(405) = 0.703` (Δ = 0.203) — because neither was built for the other. The spec's offset/scale fix was rejected: offsetting segment B down to 0.500 caps the horizon at `0.5 + fK(800) − fK(405) = 0.708` (+height ≈ 0.74), *thinner* than the old build (0.89) — it would re-create the very gap being fixed. Instead the **one-sided smoothstep window lerps the two optical depths**, which the spec prescribes when exact slope matching of the raw formulas is impossible.

C0/C1 hold at **both window edges** (where the segments actually meet) — numeric proof (ε = 5 mm, clear LA):

| edge | quantity | segment side | hybrid side | match |
|---|---|---|---|---|
| join (t = 405) | value | fV = 0.5000 | 0.5000 (s = 0 → same formula) | **C0 Δ = 0** |
| join (t = 405) | slope | fV′ = 1/span = 0.001266 /m | 0.001266 /m (smoothstep s′ = 0) | **C1 Δ = 0** |
| window end (t = 503.75) | value | fK = 0.7808 | 0.7808 (s = 1 → τK) | **C0 Δ = 0** |
| window end (t = 503.75) | slope | fK′ = 0.000674 /m | 0.000674 /m (s′ = 0) | **C1 Δ = 0** |

Why smoothstep gives both: `s = x²(3−2x)` has `s′ = 0` at x = 0 and x = 1, so at each edge the blend contributes nothing to the derivative — value and slope fall through to the adjacent segment exactly. Inside the window the raw gap (0.203 over 98.75 m) is traversed smoothly: peak slope 0.00403 /m = **3.18× vanilla**, but C1-continuous — an acceleration of haze, never a band edge/seam line. Pure ALU (`lerp`, `saturate`, `x*x*(3−2x)`), no dynamic branch, no texture fetch → SM3.0-safe.

### 4.3 Why this fixes "slightly missing vs vanilla" while keeping accuracy

- **≤ 405 m the pass is vanilla-exact** (3.8/11.4/24.1/49.4 % = vanilla to the digit at wx = 1): the mid field — where the old build deviated by +10…21 pp and where the vanilla haze ramp the user compares against actually lives — now matches bit-for-bit, including the raw `FogSt` onset (10 m clear LA, negatives for cloudy/foggy = fog from the camera).
- **> 504 m it is the original Koschmieder curve** (the "accurate" far field from distance-fog.md): 91 % at 800 m, +height → **92 % vs the old build's 89 % and vanilla's 100 %** — strictly more far haze than the build the user judged against, closer to vanilla at the horizon, without the linear whiteout (vanilla reaches 100 % only because its far clip ends the geometry there; our 94 % ceiling keeps a sliver of scene as spec'd).
- Weather/night/altitude multipliers are applied **once** to the combined optical depth: `τ₀ = wx·lerp(τV₀, τK₀, s)` (lerp is linear) — segment A scales by `c3.z = wxMult`, segment B carries wx inside `c8.y`, never both on the same branch. Gates (underwater/tunnel/interior/cutscene/menu/postfx_lf) all run before the curve, untouched.

## 5. Receipts

* `[PostFX] DrawHeightFog: density=… H=… startH=… maxFog=… dist=....m fogFracFar=… interior=… colour=… shader=… depth=none n=../96 beta=.. vis=.. seg=405 fVan=0.500 fKosch=0.703` — legacy field order preserved, **`seg`/`fVan`/`fKosch` appended** (change-gated: join from distStart/distEnd, fVan/fKosch from β·span·wx, all already gated; 96-line cap). `seg` = join distance, `fVan`/`fKosch` = raw segment values at the join — the seam geometry the window traverses (proof §4.2).
* `fogFarcFar` mirrors segment B at `t = distEnd` (window always ends at 0.625·span < span): `τ = βK·span + hd·distEnd`, capped `kFogMax` — clear LA ≈ 0.92.
* `[Atmos] … tc=(… fogStart=.. farClip=..) …` unchanged (feeds distStart/distEnd). `[Fog] SKIP special colour state …` unchanged. `[HeightFog] depth src=none`, `SKIP interior`, `cutscene-sticky` unchanged.

## 6. Files changed (this lane)

| File | Change |
|---|---|
| `src/render/postfx_atmos.cpp` | range guards (distEnd floor 150, raw FogSt); hybrid curve block (original βK anchor restored + join/window receipt params); `kFogMax 0.94`; `c3.z = wxMult`; `fogFarcFar` back to segment-B law; receipt `seg/fVan/fKosch`; resolver header → hybrid |
| `shaders/ps/HeightFog.hlsl` | hybrid distance term (vanilla-linear τV × wx, original τK, smoothstep τ-lerp, sky fade on opacity, height term unchanged); `fbParams.z = wx` read; register/header docs; `dStart` allows negative FogSt |

## 7. Deferred snippets (not edited here)

1. **Fog colour** — vanilla is *pure skyBot* (`TimeCycle.h:165-167`); ours = skyBot +35 % skyTop, desat 25 %, ×0.85 → at clear LA midday luma 0.36 vs vanilla 0.41 (−13 %). Possibly part of the perceived gap (dimmer haze), but it is applied post-tonemap with pre-tonemap colour (`distance-fog.md` §7.2) and was separately validated 2026-12-25 — deferred until a capture can judge horizon seam vs brightness. Only adjust together with the tonemap response.
2. **Docs lane** — `distance-fog.md` §3 curve tables are now stale (hybrid supersedes), `INI Configuration.md` heightFogTimecycleScale semantics (visFrac restored as segment-B anchor only; density key now shapes segment B + height term, segment A stays vanilla-pure at wx = 1).
3. **Hazy-horizon knob (if capture wants it)** — later join raises the far value by the identity `f(dEnd) = 1 − e⁻¹·(1 − fV(j))`: midpoint → 81.6 %, 65 % → 87 %, **75 % → 90.8 %** (matches distance-fog.md's "90 % horizon"); one constant (`0.5f` in `joinT`).
4. **WfStage grade gate** (`p99>0.98 || mean>0.25`) — ceiling back to 0.94 keeps the pre-lane risk profile; knob remains `heightFogDensity`.

No forbidden file was edited: `weather.cpp`, `main_config.cpp`, `menu_*`, `presets_vanilla.cpp`, `postfx_colourfilter_*`/`Tonemap*`, `shadows.*`, `vehicle_system.*`, foliage/tree shaders — untouched by this lane (they were already dirty from other lanes; `git status` guard verified). legacyFaithful: `postfx_lf()` early return byte-identical (`postfx_atmos.cpp:411`).

## 8. Validation

| Check | Command | Result |
|---|---|---|
| Syntax, edited `.cpp` | `cl /nologo /Zs /std:c++17 … src/render/postfx_atmos.cpp` (VS2022 x86, project include set, `%TEMP%\opencode\zs_fog.bat`) | **FOG_EXIT=0** (only pre-existing `C4005` + `C4805` in DrawGodRays) |
| Shaders | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** — `All shaders valid` |

Not done (out of lane): build, deploy, taskkill, any `E:\games`/INI write. Runtime capture of the `seg/fVan/fKosch` receipt and a mid-distance seam check pending the next build session.

**Risks to watch on first capture:** (a) the 3.18×-slope transition band at 405–504 m (clear LA) — C1-continuous so it should read as smooth deepening; if it reads as a band, shrink `0.125f` (window) toward 0.10 or move the join later; (b) horizon at 92 % vs vanilla 100 % — knob `joinT` (§7.3); (c) fog colour delta (§7.1).

**Fix type:** distance fog vanilla match | **Duration:** ~45 min (vanilla lane) + ~40 min (hybrid extension) | **Files:** `src/render/postfx_atmos.cpp`, `shaders/ps/HeightFog.hlsl`, `docs/reports/fog-vanilla-match.md` | **Validated:** `cl /Zs` exit 0; `--check-shaders` 113/0
