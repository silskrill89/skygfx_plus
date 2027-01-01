# Time-of-Day Evidence Map (screenshot cross-reference)

> Purpose: every screenshot the user has supplied is annotated with its in-game clock,
> observed defects, owning lane/report, and the formula that should eliminate it.
> Cross-reference against `tod-parity-map.md` §1 (hour×effect table) and the DoD capture list.
> Status codes: `FIXED-UNBUILT` (fix in tree, awaiting build), `LANE` (lane running),
> `QUEUED` (evidence accepted, not yet dispatched), `CLOSED` (verified fixed), `3RD-PARTY` (not skygfx).

| # | Clock | Shot | Defects observed | Class | Owning lane / report | Elimination formula / receipt | Status |
|---|-------|------|------------------|-------|----------------------|-------------------------------|--------|
| 1 | 04:13 | Night street, taxis/lamps/traffic light | Some lights normal, some broken (tail lights, lamp coronas inconsistent) | Lights uniformity | vehicle lane → `vehicle-reflection-sync.md` (broken-light guard `tint*=0.18, lightBoost<=0.25`) + lens follow-up `Glass_Vehicle.hlsl` | All light draws textured-or-guarded; no flat-white blobs; `[VehMissingTex]` quiet | FIXED-UNBUILT (guard) / FIXED-UNBUILT (lens 2027-01-01) — night-glass add cap `Glass_Vehicle.hlsl:275-277` (0.12 night / 0.36 dusk / 1.05 day), TOD lens boost `vehicle_glass.cpp` (`vehLightNightK`, tail ×1.35 / head ×1.25 at night, day byte-identical), uniform tail tint `veh_shaders.cpp` (g=0.16 b=0.10 all eras), `[VehLightTod] side= head= tail= nightK=` receipt. All in tree, **one build needed** (deployed ASI predates it) |
| 2 | 05:48 | Dawn street, yellow-flashing buildings, purple blob, white band | Over-darkening; eye-adaptation destroys contrast/saturation/white peaks; yellow flash; purple blob on truck; white band | Exposure + channel-loss + seam | exposure lane `exposure-timecycle-align.md` + damaged-yellow `damaged-vehicle-yellow.md` + seam `screen-seam-line.md` | `[EyeAdapt]` tgt≈applied, contrast amt & sat NOT dropping during adapt; `[VehMissingTex]` for blob; full-viewport fog (no band) | LANE (5am follow-up) / FIXED-UNBUILT (seam) |
| 3 | 05:52 | Same street, 4 min later | Same set — proves adaptation DRIFT over minutes (peak-hold capture), not a static grade | Exposure drift | exposure lane (root cause: interior-exit spike → peak-hold) | exp settles to tgt within 2-3 s; band bypassed outside raw band | LANE (5am follow-up) |
| 4 | 07:19 | Dawn beach, ocean | Weird WHITE foam/crest in water — needs blending or way down | Water foam | water lane `water-foam-blend.md` | Foam = soft-falloff subtle layer; night water 23-05 byte-stable | LANE |
| 5 | 12:33 | Noon-ish beach, band across water+sand | Water "bugs out" — hard horizontal pale band (mid-screen, fog-coloured, cuts beach+water) | Seam/viewport leak | seam lane `screen-seam-line.md` (root cause: `DrawHeightFog` missing viewport, half-res leak y≈540) — overlap confirmed with water lane | Full-viewport fog: band gone at any clock; `postfx_atmos.cpp` + `postfx_fx_passes.cpp` | FIXED-UNBUILT |
| 6 | 12:33 | Distance trees (earlier shot) | Distance trees turquoise/blue vs correct near-green | LOD colour path | QUEUED (tree/LOD lane not yet dispatched) | Far tree colour == near tree colour; fog/atmos tint preserves hue | QUEUED |
| 7 | 12:50 | Noon beach, CJ on sand | NOT "mad bright" at mid-day; SKY GREY/DEAD (no blue); neon-yellow palms visible; band visible | Noon brightness + sky desaturation + yellow + seam | tonemap-verification lane `aces20-official-alignment.md` (`[SkyCheck]`), yellow = fix B, seam = fix above | `[SkyCheck]` tcSky blue survives chain at noon; peak brightness at 12-13h @ mid-slider; palms green (headroom blend) | LANE / FIXED-UNBUILT |
| 8 | 13:17 | (earlier) washed-out day | Washed-out mid-day look | Exposure/grade | folded into exposure + ACES lanes | Identity-at-mid + contrast amt stable | LANE |
| 9 | 14:58 / 15:03 | Maroon sedan sun rays / three-car street | Angle-dependent: spec OK some angles, ENV reflections missing; other shots spec missing | Vehicle reflection sync | `vehicle-reflection-sync.md` (per-frame sphere + cube 1-face/frame, specEnvScale hoist) | `[VehRefl] envWeight=1.00` ALL #emap, angle-robust | FIXED-UNBUILT — build-closure row (deployed ASI predates the fix); same build also lands rows 1/10 (`final-fixes-approval.md` §3a) |
| 10 | 22:12 (real-clock night) | Night session shots | Night glass reflection overpowers interior texture; rear lights buggy | Glass/night | vehicle lane (glass route) + queued night attenuation | No night glass blowout; interior visible through glass | FIXED-UNBUILT (2027-01-01) — night-glass additive cap + TOD tail/head boost + uniform tail tint + `[VehLightTod]` receipt in tree (§3a); 22-05 held by nightDim, dusk/dawn/blow-out windows capped; needs ONE build |
| 11 | — | Wire wheels close-up | Wheel holes pitch black, spec drawn over holes | Wheel alpha clip | `fixA-vehicle-pipeline.md` (`clip(diff.a*255-96.5)` on wheel draws) | Holes show scene; no black fill | FIXED-UNBUILT |
| 12 | — | Chrome close-up | Chrome = wet plastic | Chrome | `vehicle-reflection-sync.md` (F0 floor 0.45, reflTint 0.30, coverage 0.60, gloss 0.78) | Chrome reads metal | FIXED-UNBUILT |
| 13 | — | Damaged cars | Yellow blob on hit; flashing yellow; purple/pink blobs | Missing raster → white×carcols; G-channel loss | `damaged-vehicle-yellow.md` (`[VehMissingTex]` receipt) | hasRaster 0/1 flip proof; no yellow/purple on damage | LANE (receipt pending repro) |
| 14 | 13:21 | Aerial beach, water lace pattern | Water white lacey foam pattern too strong/wrong + band across sky/water | Water foam + seam | `water-foam-blend.md` + `screen-seam-line.md` | Foam subtle soft-falloff; band gone (full-viewport fog) | LANE / FIXED-UNBUILT |
| 15 | 13:48 / 13:50 | Helicopter over water | Sky WRONG (dark/desaturated noon); BLUE BAND moving across sky, "getting in the way" | Sky grade + moving band | sky = tonemap lane `[SkyCheck]`; band = `screen-seam-line.md` (viewport leak moves with half-res region) | Sky blue per timecycle; band never visible | LANE / FIXED-UNBUILT |
| 16 | 14:17 | Aerial rural | Distance fog NOT deploying at draw-distance edge (needs perfectly thick fog there); NATURAL in-game clouds missing — only smooth clouds render, clear WHITE cloud outlines gone | Distance fog + cloud blend | QUEUED (atmos/cloud lane not yet dispatched) | Thick fog at far edge; native white-outlined clouds blended with smooth ones | QUEUED |
| 17 | 12:50 + 14:17 | Yellow palms/trees in both | Neon-yellow foliage (day-clip) | Yellow | `fixB-yellow-dayclip.md` headroom blend | Green foliage, vsLum <1.0 | FIXED-UNBUILT |

## Cross-reference formulas (clock → expected look)

- **00:00-05:00 = golden deep-night reference** — byte-identical anchor; evening buckets ease quadratic toward it (21:00→75% of 22h, 23:00→75% of midnight, 23:30→93.75%), endpoints 05:00/19:00/20:00/22:00 exact (`postfx_colorcycle.cpp:113-129`).
- **05:00-07:00 dawn** — near-perfect when not over-darkened (user @422@): must never push darker; adaptation cannot crush contrast/sat/white peaks.
- **12:00-13:00 noon** — peak brightness @ mid-slider (256), sky = blue as cloud cover allows (user @442@).
- **23:00-05:00 night** — eye-adapt dark-latch active only in dark zones (tunnels/interiors, `interiorBlend/shelterBlend` gates), NOT open road (user @411@: `dark=0` on normal play).
- **Any clock** — no horizontal mid-screen band (full-viewport fog), no neon-yellow foliage (headroom blend <1.0), no turquoise distant trees, water foam subtle.

## 2027-01-01 14:04 build test wave (user driving, @564@/@575@)

| # | Clock | Scene | Defect | Class | Owner | Receipt | Status |
|---|---|---|---|---|---|---|---|
| W1 | 20:12 | Dusk street, lowrider | **Orange mid-screen band PERSISTS in 14:04 build** (fainter) — seam residual path | Seam/viewport leak | `screen-seam-line.md` §73 predicted residual: `ColourFilter_Modern` fullscreen draws never set viewport | Full-viewport CF+tonemap draws (`postfx_colourfilter_modern.cpp` :632/:1817) | FIXED-UNBUILT (orchestrator direct, cl /Zs 0) |
| W2 | 20:12 | Dusk street | "bit bright for that hour" — dusk exposure slightly hot | Dusk brightness | exposure contract (mid-slider baseline) + display sliders (design landed @574@) | mid 256 = identity; gamma/contrast/sat sliders let user trim per-hour | QUEUED (folds into display-sliders implementation) |
| W3 | driving Los Santos | General gameplay | **Random flicker/darkening while driving** — "whatever is darking stuff, turn it off completely and clean out that code for now cause its mega broken" (@575@, supersedes eye-adapt design @637@) | Scene-luma adaptation flap | darkening-kill lane → `darkening-disable.md` | `[DarkKill] adapt=off stretch=off`, no exposure/amt flapping in log while driving | LANE (kill + strip active code paths) |

## Lane → report index

| Report | Lane topic |
|--------|-----------|
| `exposure-timecycle-align.md` | Exposure contract, peak-hold drift, tunnels-only adapt, 5am contrast/sat invariance |
| `aces20-official-alignment.md` | ACES 2.0/ACEScc official alignment, `[SkyCheck]`, noon sky/brightness, eye-adapt design |
| `tod-parity-map.md` | Hour×effect map, evening quadratic ease, night anchor, in-game checklist |
| `vehicle-reflection-sync.md` | Reflections sync, spec washout, wheels, chrome, broken lights, lens specular |
| `fixA-vehicle-pipeline.md` | Paint-as-glass veto, model index, wheel clip |
| `fixB-yellow-dayclip.md` | Headroom blend, all-mesh day-cap |
| `screen-seam-line.md` | Height-fog viewport leak (band) |
| `damaged-vehicle-yellow.md` | Missing-raster yellow, channel-loss purple, `[VehMissingTex]` |
| `water-foam-blend.md` | Water white foam + bug-out overlap |
| `universal-specular.md` | Shared spec path, building/vehicle parity |
