# vignette-darkening — vignette-shaped darkening (inscribed clean circle) + darkening/vignette junk cleanup

Date: 2027-01-01 · lane: design+implementation (game RUNNING · no build · no taskkill · no E:\games writes)
User directive @593@+@594@: *"the darkening should have vignette applied to it by default so that
middle of the screens is completely clean and a circle can touch from bottom top of screen defining
it and then gradient falloff for the rest of the darkening should be there"* + *"that should be the
feeding algorithm for the vignette we got and should clean up the whole thing properly"*
User confirmation @602@: *"the shelter trigger thing we fixed all the darkening so the center always
remains and the edges get the effect so it simulates how eyes focus and that way we can neater tie up
lot of code that was junk before"*.

**Spec as implemented**
1. Our darkening is delivered **through a vignette mask, ON by default** (existing knob, default
   non-zero).
2. **The middle of the screen is never darkened** — mask is exactly 0 inside the clean circle.
3. The clean zone is the **inscribed circle**: centre = screen centre, **radius = 0.5 × screen
   HEIGHT in pixel space** (diameter = screen height) → it touches the top and bottom edges at their
   midpoints. Aspect-corrected, so it is a **true circle**, not a UV ellipse.
4. Outside it: **gradient falloff to the corners** (quintic smootherstep, no hard edge).
5. This mask is **the feeding algorithm for the existing vignette** ("the vignette we got" = the IV
   grade vignette, §1.1): its knobs now drive the shared mask and its own radial formula is
   neutralised on every frame the tonemap pass draws.
6. **Cleanup**: the dead darkening junk (shelter probe / dwell+ease / dark-zone latch / slew /
   eye-adapt ease) and the two duplicate vignette formulas are **deleted**; ONE documented owner
   (shaders/include/VignetteCommon.hlsli + one C++ reader `VignetteShapedStrength`).

Files touched (all inside the lane write scope):
- `shaders/include/VignetteCommon.hlsli` (**new** — the single vignette owner)
- `shaders/include/Tonemap.hlsli` (includes it + the shared stage `Tonemap_VignetteDarkening`)
- `shaders/ps/TonemapPass.hlsl`, `shaders/ps/TonemapLUT.hlsl` (c4 contract + stage call)
- `src/render/postfx_colourfilter_modern.cpp` (c4 upload, [Vignette] receipt, dead darkening code removed)
- `src/render/postfx_ivgrade_draw.cpp` (`VignetteShapedStrength`, bytecode-vignette neutralisation, receipt, docs)
- `src/core/menu_settings.cpp` (vignette row texts only)
- `shaders/ps/ColorFilter_CrossMix.hlsl`, `shaders/ps/GTA_SA_ModernColor.hlsl` (dead duplicate vignette math removed)
- no `src/skygfx.h` / `src/core/main_config.cpp` change → **no new Config field, no new INI key**

Validation: `cl /Zs` EXIT=0 for `postfx_colourfilter_modern.cpp`, `postfx_ivgrade_draw.cpp`,
`menu_settings.cpp` (only the pre-existing `_CRT_SECURE_NO_WARNINGS` C4005 note);
`python tools/fast_build.py --check-shaders` → **113 passed, 0 failed**.

---

## 1. Where the vignette / darkening lived (before this lane)

### 1.1 The live vignette = the IV grade vignette (embedded libIV bytecode)
| What | Where (pre-edit) |
|---|---|
| Vignette stage math (**opaque ps_3_0 bytecode**, `g_ivGradePSBytes`) | `src/render/postfx_ivgrade.cpp:34` (data), created in `EnsureIVGradePS` `postfx_ivgrade_draw.cpp:167` |
| Register contract `c1 = {vignetteIntensity, vignetteRadius, vignetteContrast, bloomIntensity}` | `postfx_ivgrade_draw.cpp:367-383` |
| Stage bit `IVG_VIGNETTE = 1<<3` + per-stage gating (`ivGradeMask`) | `postfx_ivgrade_draw.cpp:61-72`, `IVGradeEffectiveMask` `:113-144` |
| Knobs `ivVignetteIntensity / ivVignetteRadius / ivVignetteContrast` | `src/skygfx.h:509-511`; parse clamp `main_config.cpp:1081-1083`; menu rows `menu_settings.cpp:980-986` (now `:981-995`) |
| Shape it used | **UV-space radial distance** `dist = length(uv-0.5)` with `radius` (0.72 live) and `contrast` (1.25 live). On a 16:9 screen a UV circle is an **ellipse in pixels**: with radius 0.72 the falloff began at `uv 0.42` = 454 px of the 540 px half-height → the top/bottom edge band was darkened and the "clean" zone was not a screen circle. |

Live INI at the time of writing (`E:\games\gtasa_skygfx_plus\skygfx.ini`): `colorFilter=Modern`,
`ivGradeEnable=1`, `ivGradeMask=122` (bit3 vignette ON, bit4 bloom ON), `ivVignetteIntensity=0.08`,
`ivVignetteRadius=0.72`, `ivVignetteContrast=1.25`, `tonemapOperator=2` (ACES 2.0 → **TonemapLUT**),
`legacyFaithful=0`.

### 1.2 Duplicate / dead vignette math (deleted, §3)
- `shaders/ps/ColorFilter_CrossMix.hlsl:152-191` — 40-line "BP-style gradient transplant" vignette in
  `FilterGTAIV` (UV-space radial + Burnout Paradise sharpness blend). Shader is a **dead handle**
  (`ColorFilter_CrossMix` is `ownPS`'d at `pipeline_shaders.cpp:479` and never bound).
- `shaders/ps/GTA_SA_ModernColor.hlsl:95-115` + call `:174` — `applyVignette()` (UV-space radial,
  dark-blue IV tint). **Not loaded at all** (no `IDR_` references this source in `src/`).
- The dormant Paragon/menu knob `vignetteIntensity` (`skygfx.h:560`, row `menu_settings.cpp:784`,
  "FxVignette hard-codes 0.85/0.45") — no reader in `src/`; left in place (out of scope: the row is
  not the vignette that renders), tooltip corrected to point at the live knob.

### 1.3 The "darkening layer" this now shapes
After the darkening-disable lane (`docs/reports/darkening-disable.md`) **no scene-luminance-driven
darkening runs**: `kSceneAdaptKillSwitch = true` (`postfx_luminance.cpp:58`) + `kTonemapRangeKill 1`
(`Tonemap.hlsli:352`). The deliberate, mod-owned darkening that remains is the **tonemap pass**
(`src/render/postfx_colourfilter_modern.cpp:695-1965`): exposure, Hable/TonemapLUT operator,
`PostGrade`, `FilmicGrading`, black lift, pivot curve, output dither. **This lane adds exactly one
deliberate darkening stage there — the vignette-shaped one — and it is the only shape in which we
darken.** Frames where no darkening is applied (mid-day, strength knob 0) stay bit-exact (§5).
The killed paths stay killed (§5.4). Scene/timecycle lighting is untouched.

---

## 2. The algorithm (one owner: `shaders/include/VignetteCommon.hlsli`)

```
VignetteMaskInscribed(uv, vigParams)          vigParams = c4 = {strength, invU, invV, aspect}
  n  = (uv.x*invU - 0.5, uv.y*invV - 0.5)     // 0..1 across the VISIBLE content rect
  p  = (n.x*aspect, n.y)                      // pixel-proportional space, 1.0 == screen height
  r  = length(p)                              // true screen-space radius
  rClean  = 0.5                               // = 0.5 * screen height  (inscribed circle)
  rCorner = max(length((0.5*aspect, 0.5)), rClean + 1e-4)   // = half the screen diagonal
  t  = saturate((r - rClean) / max(rCorner - rClean, 1e-7)) // guarded divide
  m  = t*t*t * (t*(6*t - 15) + 10)            // quintic smootherstep falloff
VignetteDarken(color, uv, vigParams):
  color * (1.0 - saturate(strength) * m)
```

- **Pixel-space circle** (requirement 1): radius `rClean = 0.5` in "screen-height" units = `540 px`
  at 1080p, applied after weighting x by `aspect = w/h` — `x` half-width is `0.5*aspect`, so the
  boundary is the **inscribed circle touching top and bottom**, identical in pixels in both axes.
  Verified numerically at 1920×1080 (fb 2048², `invU = 2048/1920`, `invV = 2048/1080`):

  | point | r (px from centre) | mask | darkening @ strength 0.08 |
  |---|---|---|---|
  | centre (960,540) | 0 | 0.0000 | 0.00 % |
  | top edge mid (960,0) | 540 | 0.0000 | 0.00 % |
  | bottom edge mid (960,1079.5) | 539.5 | 0.0000 | 0.00 % |
  | 540 px right of centre (1500,540) | 540 | 0.0000 | 0.00 % |
  | diagonal 700 px | 700 | 0.1439 | 1.15 % |
  | left edge mid (0,540) | 960 | 0.8944 | 7.16 % |
  | right edge mid (1919,540) | 959 | 0.8925 | 7.14 % |
  | corner (0,0) / (1919,1079) | ~1101 | 1.0000 | 8.00 % |

  (Left/right mid-edges reach ~0.89 because on 16:9 the sides lie outside the inscribed circle —
  the direct consequence of "circle touching bottom and top"; the falloff is symmetric about both
  axes.)
- **Falloff** (requirement 4): quintic smootherstep, chosen for the **eye-focus intent** — 0 at the
  circle with zero first *and* second derivative (no start line, no Mach-band contour ring), 1 at
  the corners. SM3.0: 3 mad + 2 mul, no `pow`, no branch.
- **UV domain** (gotcha handled): the tonemap quad is the game's fixed 2048² `colorfilterVerts` quad
  sampling the padded `pRasterFrontBuffer`, so `uv` spans the **padded** buffer and the visible
  screen is `uv ∈ [0, w/fbW] × [0, h/fbH]` — the same content-rect domain `DrawIVGrade`
  (`postfx_ivgrade_draw.cpp:290-306`) and the GodRays pass (`postfx_atmos.cpp:1050-1057`) remap.
  `c4.y/z` are `fbW/w` and `fbH/h`, folding that remap into the mask; `c4.w = w/h`.
- **SM3.0 safety**: no samplers/uniforms in the include (same rule as `TemporalCommon.hlsli`);
  every divide has a `1e-7` floor; the mask is `saturate()`d (finite, [0,1]); `strength` is
  `saturate()`d so `1 - strength*m` can never go negative; on the CPU every component is
  `cfFiniteOr`-sanitised before upload.
- **Feeding the existing vignette** (requirement 2): the shared mask is the single geometry; the
  existing `ivVignetteIntensity` knob is its strength, and the existing IV-grade vignette stage is
  neutralised where the tonemap pass owns the frame (§3.2). One formula, one owner, two consumers
  (mask + darkening in `VignetteDarken`).

---

## 3. Refactor / cleanup done (requirement 6 + @602@ "tie up the junk")

### 3.1 ONE owner
| Role | Owner |
|---|---|
| Vignette geometry + darkening formula | `shaders/include/VignetteCommon.hlsli` (`VignetteMaskInscribed`, `VignetteDarken`) |
| Shared tonemap stage (parity contract name, both entries) | `Tonemap.hlsli:629` `Tonemap_VignetteDarkening` (includes the owner at `:39`) |
| Which knob / gate / strength | `postfx_ivgrade_draw.cpp:105` `VignetteShapedStrength()` — **the only reader** of `ivVignetteIntensity` + the `IVG_VIGNETTE` stage bit + `ivGradeEnable` + `legacyFaithful` |
| Stage bit ↔ geometry ownership decision | `IVGradeEffectiveMask` `postfx_ivgrade_draw.cpp:173` (`mask &= ~IVG_VIGNETTE` when the tonemap pass draws) |
| Upload (`c4`) | `postfx_colourfilter_modern.cpp:1540-1594` (before the tonemap draw, both entries) |
| Register contract | `TonemapPass.hlsl:77` / `TonemapLUT.hlsl:67` `uniform float4 vignetteParams : register(c4)` (c4 was unbound for this draw; c5–c9 untouched) |

### 3.2 Bytecode vignette neutralised (no double vignette)
The embedded libIV bytecode keeps its own UV-radial formula and cannot be edited. When the tonemap
pass draws (`IVGradeTonemapOp(colorFilter) >= 0` = Modern colour filter + tonemap shader live, which
is every frame of the shipped pipeline incl. the ACES 2.0 default), `IVGradeEffectiveMask` clears
`IVG_VIGNETTE`, so `DrawIVGrade` uploads `c1.x = 0` (exact identity in the bytecode's lerp) — the
frame is vignetted **once**, by the shared mask. Filters that draw no tonemap pass
(`legacyFaithful` → `colorFilter=PC`, PS2/Xbox/VC-S ...) keep the legacy radial stage unchanged, so
those paths are byte-identical to before.

### 3.3 Junk code DELETED (dead behind `kSceneAdaptKillSwitch`, plus duplicate vignette math)
All in `src/render/postfx_colourfilter_modern.cpp` (file went 2049 → 1802 lines net of the ~60 added
vignette lines):
| Removed | Where it was | What it was |
|---|---|---|
| `CfZoneEaseState`, `s_zoneIntEase`, `s_zoneShlEase`, `kCfZoneDwellMs`, `kCfZoneEaseRate`, `cfZoneEase()` + their 20-line design comment | `:66-124` | shelter ↔ open dwell/ease ramp (the 12×/57 s shelter flapping source) |
| `CCullZones__PlayerNoRain` extern + shelter probe + `interiorBlend/shelterBlend` ease calls | `:932-947` | zone detection feeding the 0.65× dimming |
| `s_eyeDark` dark-zone latch + `garageDampen = 1 + (0.65-1)*…` (35 % exposure cut) + its doc block | `:949-981` | the direct darkening |
| `s_eyeLumaSm` asymmetric `sceneLuma` slew (8.0/s up, 0.5/s down) + doc | `:801-839` | eye-adapt luma slew |
| CPU eye-adapt ease state machine: `s_eyeExpSm`, `s_eyePeak`, `s_eyePeakMs`, `kEyeDeadband`, `kEyeBandLo/Hi`, `kEyeAbsLo/Hi`, `kEyeLightRate`, `kEyeDarkRate`, `kEyeDtMax`, `kEyePeakHoldMs`, the `[EyeAdapt] ease …` receipt (~216 lines) | `:1422-1638` | hold/ease exposure machine |
| `ColorFilter_CrossMix.hlsl` BP-style vignette block (40 lines) + `GTA_SA_ModernColor.hlsl` `applyVignette()` + call | dead/unloaded shaders | duplicate vignette formulas |

Kept on purpose (not junk, and each documented in place):
- `kSceneAdaptKillSwitch`/`kTonemapRangeKill` and the auto-exposure (`tonemapAutoExposure`) path:
  that subsystem (`postfx_luminance.cpp` `RunFrameExposure`/`HystereticAdaptSpeed`/…) is **declared
  in `postfx_internal.h` and called from `postfx.cpp`-side code outside this lane's write scope** —
  deleting it here would leave dangling declarations. It is dead (`autoExposureOn` is compile-time
  `false`) and owned by the darkening-disable lane. Flagged as follow-up.
- The live receipts `[EyeAdapt] mode=…`, `[EyeAdapt] ease`→ gone with its stage (dead already),
  `[DarkKill]` (frozen format, still emitted — now unconditional instead of inside an `if`),
  `[IVGradeMask]`, `[Contrast]`, `[Sat]`, `[Tonemap]`.

---

## 4. Defaults, rows, INI keys

- **No new Config field, no new INI key.** Strength = existing `ivVignetteIntensity`
  (default `0.15` for the PBR/ULTRA preset family = **ON by default**; 0 for the PS2/Xbox legacy
  presets = faithful). Live INI today: `0.08` → corners 8 % darker, centre untouched.
- Gate = existing `ivGradeEnable` + `ivGradeMask` bit 3 (`IVG_VIGNETTE`) — the same checkbox that
  used to switch the bytecode vignette. Identity semantics: strength 0 (or the bit clear, or IV grade
  off) = bit-exact passthrough.
- `ivVignetteIntensity` is **saturate()d to [0,1]** for the shaped mask (1.0 = corners black); the
  Row stays 0..2 as before.
- `ivVignetteRadius` / `ivVignetteContrast` are now **legacy-radial-only** (non-Modern filters);
  their menu rows say so. The clean circle is fixed at 0.5 × screen height per the directive (no
  radius knob by design).
- `menu_settings.cpp:981-995`: three `rFg` texts rewritten (knob names, labels and bounds unchanged;
  the grade-preset sync list is untouched).

---

## 5. Preservation proofs + what changes at night vs the anchor

1. **Brightness contract** (`baseExposure = kGtaTunedBaseExposure·prefs/256`, identity at mid 256,
   gamma pin `cfModernAssertGtaGamma`): untouched — no line in the exposure/product chain changed.
2. **Identity at strength 0 / inside the circle**: `VignetteDarken` = `color * (1 - 0*mask)` =
   `color * 1.0` == colour in IEEE fp. Inside the inscribed circle `t == 0` → `m == 0` **exactly**
   (saturate clamps the negative numerator) → the centre, and the whole 540-px-radius disc at 1080p,
   is bit-identical to the pre-vignette chain.
3. **Cutscene pin**: `isCutscene` forces `c4.x = 0` (`postfx_colourfilter_modern.cpp:1580-1585`) →
   cutscene frames are byte-identical to before this lane (and the bytecode vignette is also off
   there: `DrawIVGrade` returns on `PostFxCutsceneActive()`).
4. **`legacyFaithful` byte-identical**: forced `colorFilter = PC` → the Modern tonemap pass never
   draws → `VignetteShapedStrength()` returns 0 and `IVGradeTonemapOp() < 0` so the bytecode
   vignette stage is *not* cleared → legacy path is exactly as before.
5. **Kill switches stay**: `kSceneAdaptKillSwitch = true` (`postfx_luminance.cpp:58`) and
   `kTonemapRangeKill 1` (`Tonemap.hlsli:352`) unchanged; the cleanup only removed code that could
   never execute under them (defaults it now assigns are the exact values the killed switch already
   produced: `isSheltered=false`, `interiorBlend=isInterior`, `shelterBlend=0`, `garageDampen=1.0`).
   No random darkening path can run.
6. **Receipt formats frozen**: `[EyeAdapt] mode`, `[DarkKill]`, `[Tonemap]`, `[Tonemap-L1]`,
   `[Contrast]`, `[Sat]`, `[IVGrade]`, `[IVGradeMask]` fields/formats unchanged; only `[IVGradeMask]`'s
   *effective* mask loses bit 3 when the tonemap pass owns the vignette (that is the ownership proof).
   `[EyeAdapt] ease` no longer exists (its stage is deleted; it was already unreachable).
7. **Save/restore + null guards**: the new upload writes one pixel-shader constant (`c4`) inside the
   existing tonemap block (c5–c9 are written the same way, per draw); no render state, texture
   binding, viewport or RT is touched by this lane → nothing new to restore. `pRasterFrontBuffer`
   dims are read through the existing null check at the top of `ColourFilter_Modern`;
   `GetScreenSize()` failure falls back to `invU=invV=aspect=1` (finite); `config == NULL` → strength 0.
8. **Tracked pixel-space check**: `invU/invV` come from `fbW/w`, `fbH/h`; for the live 2048² padded
   buffer at 1920×1080 that is `1.0667 / 1.8963`, `aspect = 1.7778` — the same content-rect domain
   the IV grade and GodRays passes already rely on. If the FB were ever screen-sized (`fbW==w`),
   `invU == 1` and the geometry degenerates to plain `[0,1]` UV — still correct.

### 5.1 What changes at night vs the deep-night anchor (00:00–05:00)
- **Scene lighting / timecycle / atmosphere**: untouched (no edit in any timecycle, weather, ambient
  or pipe code). The anchor's colours, exposure product, night floor (clock+sky gated) and the
  killed auto-exposure stay exactly as in `docs/reports/darkening-disable.md` §2.6.
- **Frames at night**: the centre (inscribed circle, half the screen height) is **identical** to the
  anchor. Only the periphery is affected, and **differently than before**:
  - before: the IV bytecode vignette used UV-space radius 0.72 / contrast 1.25; on 16:9 its falloff
    began at 454 px from centre, so it **darkened the top/bottom edge band** (≈ 1–2 % at the top
    midpoint) and ≈ 8 % at the corners;
  - now: **0 % inside the 540-px circle** (top/bottom midpoints become clean), a 0→8 % smootherstep
    ramp outside it, 8 % at the corners (strength 0.08 live; 15 % on a fresh default INI).
  Net: night becomes **slightly brighter at the top/bottom edges and unchanged in the centre and
  corners** — the user's own directive ("middle completely clean, circle touching bottom/top"), and
  it is the only night delta this lane introduces.
- Cutscenes, interiors (same spatial mask; the mask is position-only, not luma-dependent, so there
  is no zone/luma coupling anywhere) — interiors keep the same clean circle; the shelter path is gone.

---

## 6. Receipts to expect (`skygfx_dbg.log`)

- `[Vignette] strength=0.080 shape=inscribed aspect=1.778 invU=1.0667 invV=1.8963 screen=1920x1080
  fb=2048x2048 cutscene=0 idGrade=0 legacy=0` — throttled 2 s, from the tonemap pass
  (`postfx_colourfilter_modern.cpp:1592`). `strength` = what the shader actually runs.
- `[Vignette] shape=inscribed owner=tonemap ivgrade_stage=0 strength=0.080 (legacy radial only when
  ivgrade_stage=1)` — throttled 2 s, `DrawIVGrade` (`postfx_ivgrade_draw.cpp:291`). `ivgrade_stage=0`
  is the proof the bytecode vignette is neutralised on the Modern pipeline.
- `[IVGradeMask] mask=0x7A effective=0x72 applied=1`-style line: effective loses bit 3 (0x08) while
  the tonemap pass owns the vignette.
- `[DarkKill] adapt=off stretch=off zone=off auto=off … killed=1` — unchanged format, still throttled
  2 s (now the only emitter of the darkening-disable proof besides the `[Contrast]/[Sat]` mirrors).
- `[EyeAdapt] mode=… killed=1` — still change-only (interior ↔ exterior).

---

Fix type: vignette-shaped darkening redesign (inscribed clean circle + smootherstep falloff, one shared HLSL owner, dead darkening/vignette junk deleted) | Duration: ~1 lane session | Files: shaders/include/VignetteCommon.hlsli (new), shaders/include/Tonemap.hlsli, shaders/ps/TonemapPass.hlsl, shaders/ps/TonemapLUT.hlsl, shaders/ps/ColorFilter_CrossMix.hlsl, shaders/ps/GTA_SA_ModernColor.hlsl, src/render/postfx_colourfilter_modern.cpp, src/render/postfx_ivgrade_draw.cpp, src/core/menu_settings.cpp, docs/reports/vignette-darkening.md
