# Water white-foam/crest blending + 12:33 bug-out overlap

Scope: `shaders/ps/Water_Parallax.hlsl` (+ this report). `waterPipe.cpp`,
`water_upload.cpp`, `water_profile.cpp`, `water_resources.cpp` inspected, **no
change needed** (every knob already exists and the water pipe never touches
device viewport/RT state — see §2). No INI writes, no postfx edits.

---

## 1. The "weird white shit" (07:19 dawn beach, @433@)

### Root cause — three stacked additive-white terms, none of them blended

| # | Term | Where | Why it read as hard white paint |
|---|------|-------|--------------------------------|
| 1 | **Shore foam band** | added raw in `WaterHighlights` `Water_Parallax.hlsl:661-670` (`+ float3(0.85,0.9,0.95) * foam`), composited additively then `saturate()`ed at `:378-384` (`WaterSplitOpaque`) / `:1825` (main_v) | foam + caustics + spec + sss stack past 1.0 on a mid-bright dawn frame → `saturate` clips the band core to a **flat 1.0 white plate with hard edges** |
| 2 | **No breakup on flat water** | old `WaterFoamWave` (now `:735-746`): noise breakup was `lerp(1.0, 0.6+0.8*nz, slopeT)` — gated by wave slope | INI `waterWaveHeight = 0` (`skygfx.ini:286`) → VS emits flat `(0,0,1)` → `slopeT = 0` → lerp returned **exactly 1.0** → the shore band was a solid, smooth, texture-less white strip |
| 3 | **Caustic "lace"** | old `WaterCaustics` (now `:857-877`): `saturate(5.65*n.x - 4.66); c*=c` | near-binary threshold (fires at `n.x > 0.824`, ramp width 0.177) turned the ridged `.g` web into **hard-edged white lace**; term gated only by shallow band `saturate(1 - thickness/20)` (c3.w = 20, `water_upload.cpp:631`) × dayF × causticsScale 1.0 (`water_upload.cpp:746-748`) → up to ~0.9 additive warm white at dawn |

**Why 07:19 specifically:** `WaterFoamGate` (`:294-297`) lerps 0.40→1.0 with
the day factor — at dawn it is ~0.8–0.9 (foam wide open), the caustics day
gate is open, and ACES keeps the water body at mid brightness (identity at
mid), so the additive highlights have headroom to clip. At night the same
gate (0.40) keeps every term below the clip line — that is why 23-05 night
water looks right and dawn does not.

**Numeric trace (style V, tier 3, current INI):** profile V
`foamGain 0.65 / foamThresh 0.45 / foamDepthScale 100`
(`water_profile.cpp` `WATER_PROFILE_CHECK(2,…)`), band window peak ≈ 0.50
(`WaterFoamBand` `:1227-1235`, inner rise opened by `waterFoamSoftness=0.46`),
shore body `B.foam = 1.45`, dawn gate ≈ 0.85 → **foam ≈ 0.40** × foam colour
0.9 = **+0.36 white**, plus **caustics ≈ 0.9** × 0.97 = **+0.87 white lace** →
both stack over a ~0.5 body → saturate → white paint.

### Fix (all in `shaders/ps/Water_Parallax.hlsl`)

1. **Soft response curve `WaterFoamSoft` (`:1194-1204`)**, wired into the
   shared `WaterFoamModulate` (`:1209-1215`) so **all four entries**
   (main_xbox/iv/v/gta5) get it through `WaterShoreFoam`:
   identity below 0.30, then a knee rolling to an **asymptote of 0.55**
   (`min(x,0.30) + 0.25*(1 - exp2(-3.0*knee))`). A full-strength day band
   can no longer push the composite over 1.0 → no clip plateau; the band
   keeps its internal contrast and blends into the water colour.
2. **Always-on noise breakup in `WaterFoamWave` (`:735-746`)**:
   `lerp(0.55 + 0.90*nz, 0.70 + 0.90*nz, slopeT)` — range 0.55..1.45,
   **mean 1.0**. Foam now has lacy texture and soft, noise-dithered edges
   instead of a solid strip; mean level is preserved (night average
   unchanged). The slope *boost* `(1 + 0.8*slopeT)` stays exactly 1.0 on
   flat water, so `WaterWaveSlope`'s documented flat-plane semantics hold.
   Zero extra cost: the same `NoiseValueNoise` call already existed.
3. **Caustics softened + trimmed in `WaterCaustics` (`:857-877`)**:
   sharpen `5.65/-4.66` → `2.5/-1.5` (threshold 0.824 → 0.60, ramp ~2.3×
   gentler) and overall `× 0.5`. Same lace structure, but ridges fade in
   gradually and the peak additive is halved → subtle subsurface shimmer,
   not white paint. Footprint `aliasFade` (anti-speckle) untouched.

**After (dawn):** foam peak ≈ 0.40 → knee ≈ 0.31 → ×0.9 colour ≈ **+0.28**
(−22 %) with ±45 % texture; caustics peak ≈ 0.9 → **0.45** (−50 %) with soft
edges. Neither alone nor stacked (their noise fields are decorrelated) reaches
the saturate plateau on a mid-bright body.

### Night / golden-reference impact (23-05)

- Night foam peak = 0.50×0.65×1.45×0.40 ≈ **0.19 < 0.30 → the knee is a
  bit-identity there**; only the noise texture is added, and its mean is 1.0
  so the average level is unchanged. Caustics at night are day-gated (≈0).
- No tonemap/ACES/postfx/exposure code touched → ACES identity at mid
  brightness preserved. Fresnel split, reflection, body colour, SSS, pierce,
  spec all untouched.

### INI recommendations (REPORT-ONLY — INI NOT edited)

Current values (`E:\games\gtasa_skygfx_plus\skygfx.ini`):

| Key | Line | Value | Assessment / recommendation |
|---|---|---|---|
| `waterShoreFoam` | 276 | `1` | keep. `0` = foam off (also widens shore-coverage range to 1e6 m — kills the shore fade too, `water_upload.cpp:609-625`) |
| `waterFoamThreshold` | 261 | `0.44` | **inert for style V**: band edge = `max(profile 0.45, INI 0.44)` (`Water_Parallax.hlsl:1230`) → profile wins. Keep, or raise **above 0.45** only to widen the band |
| `waterFoamSoftness` | 260 | `0.46` (default 0.2) | keep — already gives the soft inner rise; lowering it would harden the band edge |
| `waterCaustics` | 256 | `1` | keep with the new −50 % trim. `0` is the sledgehammer (also skips the s4 bake, `water_resources.cpp:453`) |
| `waterStyle` | 280 | `V` | keep (this report's numbers are the V profile) |
| `waterWaveHeight` | 286 | `0` | keep — breakup is no longer slope-gated, flat water gets texture too |
| `waterOverrides` | 265 | `0x0` | if finer tuning is wanted after the visual check: `WATER_FIELD_FOAM_GAIN` (`main_config.cpp:2574`) can drop profile `foamGain` 0.65 → 0.50 without a rebuild |

### Validation

- `python tools/fast_build.py --check-shaders` → **113 passed, 0 failed**
  (all four water entries `main_xbox/main_iv/main_v/main_gta5` PASS).
- `cl /Zs` — **n/a**: no `.cpp` file edited (grep-verified; water pipe has no
  viewport/RT writes, see §2).

### Receipts to expect (next run)

No new log lines (shader-only). Visual checklist: 07:19 dawn beach — shore
band textured and clearly below white, lace pattern subtle and soft-edged;
noon — same; 23:05 night — shore foam level matches the golden reference
(same mean, now textured); `grep "\[WaterProfile\] mode="` → `mode=2` (V).

---

## 2. Follow-up: 12:33 noon hard pale band across water AND beach (@436@)

### Verdict: matches the HeightFog viewport-clip seam → **already root-caused + fixed UNBUILT — NOT a water defect.** Not duplicated here.

Signature comparison vs `docs/reports/screen-seam-line.md`:

| Evidence | screen-seam-line.md | This screenshot | Match |
|---|---|---|---|
| Geometry | full-width horizontal line, **~mid-height y≈500-540/1080** (`:4`, `:38`) | hard horizontal pale band, y≈460-500 (mid-frame; capture scaling / leaked-rect size shifts exact rows) | **yes** (same class) |
| Crosses everything | screen-space postfx pass over sky/buildings/road (`:5`) | cuts **water AND beach** | **yes — decisive**: the water shader only writes water quads in the world pass; foam/caustics physically cannot paint sand |
| Colour | timecycle fog colour, varies per time-of-day (`:9-13`, `:39`) | flat pale grey-white = 12:33 noon fog | **yes** |
| Behaviour | intermittent, stateful viewport leak (`:31-32`) | "sometimes … bugs out" | **yes** |
| Cause | missing viewport set in `DrawHeightFog` (`:15-26`) | — | — |

Fix **already in the tree, unbuilt** (running ASI is old):
- `src/render/postfx_atmos.cpp:779-785` — forced full viewport before the
  HeightFog quad (verified present).
- `src/render/postfx_fx_passes.cpp:356-362` — `FxFramePass` forced full
  viewport (verified present).

Honest discrepancies: exact band y (460-500 vs the report's 540/1080) and
"below looks hazy/washed" (a top-half leak predicts fog *above* the boundary)
could not be checked against the image itself. **Decisive test:** build the
tree; if the band disappears → confirmed seam lane. If it persists on a build
containing `postfx_atmos.cpp:779-785`, re-open with a fresh capture (record
screen resolution + check for a matching vertical boundary at x=960).

### What remains water-side — checked, nothing to fix

1. **Water never sets or leaks a viewport.** Only a read: `GetViewport` at
   `waterPipe.cpp:507` (feeds c5 screen constants, `water_upload.cpp:638-641`).
   Grep of `src/render/water*` shows no `SetViewport`/`SetRenderTarget` — water
   cannot create a screen-wide band and cannot cement the leak chain.
2. **No half-res water RT.** Water copies scene/depth *from* the camera
   (`g_sceneTexture`, quarter-res prepass depth alias) but renders *into* the
   camera raster during the world pass, before the postfx chain. RW/D3D9
   `SetRenderTarget` resets the viewport to full RT size at frame start, so a
   leak from the previous frame's postfx cannot clip water draws. (The
   depth-alias artifacts — speckle/wedge — were fixed in
   `water-art-director-pass.md` and look nothing like a straight full-width
   band.)
3. **Foam × fog interaction after the viewport fix is correct.** `HeightFog`
   blends `lerp(scene, fogColor, totalFog)` over the whole frame
   (`postfx_atmos.cpp:778-790`); foam/caustics are pre-fog scene colour
   inside water geometry, so a full-viewport fog scales them uniformly like
   every other surface. No z-order fight (fog is a postfx quad, water is
   world geometry). The "pale washed region below the line" is the
   fogged/unfogged step of the seam itself — **not foam at wrong strength**;
   foam cannot appear over the beach at any strength.

### Receipts to expect (next run)

```
grep -E "\[Water\] depthValid|\[WaterDraw\]|\[WaterProfile\]|\[FX\] Bloom enable" E:\games\gtasa_skygfx_plus\skygfx_dbg.log
```
- Band gone after build → seam lane confirmed; water receipts unchanged
  (`[Water] depthValid=1 src=prepass clipZ=2 reflMix=0.34`,
  `[WaterProfile] mode=2`).
- Report-only bisect if the band ever returns on a fixed build:
  `waterShoreFoam=0` + `waterCaustics=0` → band unchanged ⇒ not water.

---

## Status

Shader fix written and validated; no `.cpp`, no INI, no postfx edits in this
lane. Deploy/build left to the orchestrator (game may be running).

Fix type: water bug-out overlap | Duration: ~45m | Files: shaders/ps/Water_Parallax.hlsl, docs/reports/water-foam-blend.md
