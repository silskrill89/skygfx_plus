# Intro Lights Analysis — newest batch (2026-12-20 19:24–19:27)

Lane: **LIGHTS** (sprites, coronas, vehicle lights, street lamps, sun flare, lens artifacts, fixture black rects, glow blowouts).
Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, the newest contiguous `gta_sa_*` batch,
**33 captures, 19:24:27 → 19:27:28** (build stamp in HUD: `B 12-20 19:21`). Every file in the batch was opened
and inspected; nothing below is inferred from a file name. FPS in the HUD is quoted where it is unusually low.

Severity: 1 = cosmetic, 5 = light/scene unreadable.

## Per-screenshot

| File | Time (HUD) | Light type | Symptom | Sev | Suspect code path |
|---|---|---|---|---|---|
| gta_sa_HYtWk3wZ2m.png | 19:24:27 | vehicle (cruiser) | Lightbar and headlights dead dark; the whole cruiser is a tiled texture mess against a black wedge. No light sprite anywhere. 48 FPS | 3 | vehicle sprite branch `src/render/vehiclePipe.cpp:2875-2913`; lens classification `src/extras/veh_shaders.cpp:319-372` |
| gta_sa_Gwqch56BPl.png | 19:24:29 | vehicle (van tail, cruiser) | One red dot at the black van's rear with **no halo**; cruiser lightbar/headlights show nothing. 120 FPS | 2 | `src/render/vehiclePipe.cpp:2875-2913`; `src/extras/veh_shaders.cpp:344-351` |
| gta_sa_Z0bBO6IVaA.png | 19:24:34 | vehicle | Same red dot, no halo; no lightbar glow. 136 FPS | 2 | same as above |
| gta_sa_DSMC8ScNW3.png | 19:24:35 | none | Airport interior, daylight through the windows; no light feature on screen | — | — |
| gta_sa_KrbJVcdIFG.png | 19:24:36 | vehicle (headlamp lens) | Weapon-view over the hood: headlamps are dark ovals, no sprite, no pool. 136 FPS | 1 | `src/render/vehiclePipe.cpp:2875-2913` |
| gta_sa_KtlpPmkCd3.png | 19:24:41 | none | Top-down of CJ and an orange car; no light feature | — | — |
| gta_sa_FEKNTWIIDG.png | 19:24:44 | vehicle (headlight) | Headlight throws a **warm yellow-green glow patch on the hood** but no headlamp sprite and no cone. 166 FPS | 2 | `src/render/vehiclePipe.cpp:2875-2913`; `src/extras/veh_shaders.cpp:348-351` |
| gta_sa_dt8kLCTZi7.png | 19:24:46 | vehicle (headlight) | Same blown yellow-green hood patch, fully saturated, hard edge. 102 FPS | 2 | same as above |
| gta_sa_6p7uQLXiE2.png | 19:24:53 | none | Face close-up; no light feature | — | — |
| gta_sa_7Y8h0v3CSz.png | 19:24:55 | none | Cuffing scene; no light feature | — | — |
| gta_sa_9FPu8hsauJ.png | 19:25:17 | unknown point | A **purple-white glow blob on the officer's shoulder** with no visible source (badge/lightbar reflection?); horizon sun glow is warm and soft | 2 | `src/core/main.cpp:1568-1588` (point-light colour wrapper) |
| gta_sa_yrU0bwutGE.png | 19:25:26 | vehicle (lightbar) + sun | Cruiser lightbar dark/unlit; only the warm horizon sun glow reads. 108 FPS | 2 | `src/render/vehiclePipe.cpp:2875-2913` |
| gta_sa_44kJZx4a69.png | 19:25:29 | vehicle (lightbar) | Cruiser lightbar dark; officers standing inside it. 124 FPS | 2 | same as above |
| gta_sa_B1RWFm8dIR.png | 19:25:48 | street lamp, traffic light | Lamp glow is a soft halo **centred on the pole with no lamp head visible**; red traffic-light dot has no glow; taillights are 1-px red specks; street and buildings pure black. 44 FPS | 4 | ambient clamp `src/render/pipelinecommon.cpp:84-131`; point-light wrapper `src/core/main.cpp:1568-1588`; `src/render/coronaShield.cpp:405-422` |
| gta_sa_jv71nty87b.png | 19:25:52 | street lamp, vehicle | Lamp head visible with warm halo, but the tan car's headlights are **flat white rectangles** with no glow and almost no pool; traffic-light housing unlit. 64 FPS | 3 | `src/render/vehiclePipe.cpp:2875-2913`; `src/core/main.cpp:1568-1588` |
| gta_sa_zYUWfgpIXr.png | 19:25:55 | traffic light | Frame is black except one green glow blob and two faint specks. 34 FPS | 5 | `src/render/pipelinecommon.cpp:84-131` |
| gta_sa_mCrYQfjH1E.png | 19:25:57 | street lamp, traffic light | Lamp post in foreground with **no glow at all**; a green traffic-light glow floats in black at right; car unlit. 34 FPS | 4 | `src/render/pipelinecommon.cpp:84-131`; `src/render/coronaShield.cpp:405-422` |
| gta_sa_urgshCWK76.png | 19:26:02 | street lamp | White lamp head with **zero glow**; a detached warm glow blob sits on the wall left of it; big black wedges + haze veil right. 34 FPS | 3 | `src/render/coronaShield.cpp:405-422`; `src/core/main.cpp:1568-1588` |
| gta_sa_BJI7cNgNy1.png | 19:26:05 | lamp glow / corona | **Glow blowout**: a screen-sized yellow blob mid-frame with no fixture, while the right-hand lamp has its own small halo; oncoming headlights are two weak white dots; milky haze over the right half. 52 FPS | 3 | `src/core/main.cpp:1568-1588` (unclamped `mult*color+16` → RwUInt8 wrap); `src/render/coronaShield.cpp:405-422` |
| gta_sa_xOOFQYe56r.png | 19:26:08 | lamp cones | Row of soft brown **downward cones** from the top edge; red dot; two faint headlight dots; road black. 38 FPS | 3 | `src/render/coronaShield.cpp:405-422` (CPointLights cone batch), `:540-551` (forced blend pair) |
| gta_sa_ZcRJDZYu44.png | 19:26:19 | traffic light | Black frame with a tiny green dot, a red "don't walk" hand and a car hood corner; no glow on the car. 33 FPS | 5 | `src/render/pipelinecommon.cpp:84-131` |
| gta_sa_5TwDYTpc2j.png | 19:26:22 | lamp glow / window lights | **Billboard-sized soft brown glow ellipse in the sky**; windows are blocky squares; red traffic light has a proper small glow; red hand icon. 40 FPS | 3 | `src/core/main.cpp:1568-1588`; `src/render/coronaShield.cpp:405-422` |
| gta_sa_0ID0I4ITfl.png | 19:26:24 | lamp cones, traffic lights | Red dot TL and green traffic light TR with plausible halos, but the lamp row is a set of **brown pyramid cones** and several **oversized ellipse blobs** float in the sky; windows blocky. 46 FPS | 2 | `src/render/coronaShield.cpp:405-422`, `:540-551`; `src/core/main.cpp:1568-1588` |
| gta_sa_YpLpGmfsQ0.png | 19:26:28 | vehicle headlight | Bright correct **pool on the road in front of the car** but the headlamp fixtures themselves show no sprite; buildings black. 44 FPS | 3 | `src/render/vehiclePipe.cpp:2875-2913`; ambient `src/render/pipelinecommon.cpp:84-131` |
| gta_sa_OnR6R3j3dI.png | 19:26:31 | traffic light, lamp glow | Almost fully black: green traffic light glow + brown ellipse blobs + a road sliver. 35 FPS | 5 | `src/render/pipelinecommon.cpp:84-131` |
| gta_sa_41UxR6bPwn.png | 19:26:34 | traffic light, lamp glow | Red traffic-light dot with small halo (plausible), brown ellipse blobs, lamp-cone row, **huge soft glow top-right**, buildings black. 45 FPS | 3 | `src/core/main.cpp:1568-1588` |
| gta_sa_5GcgiqryX4.png | 19:26:45 | street lamp, vehicle headlights, traffic lights | Lamp **head is dark** (glow appears behind it); green traffic lights glow; oncoming headlights are two crisp white dots **with a proper ground pool** | 2 | `src/render/coronaShield.cpp:405-422`; `src/render/vehiclePipe.cpp:2875-2913` |
| gta_sa_7JlJLKHThS.png | 19:26:49 | street lamps | Best-lit frame of the batch: two lamps with warm halos, lit walls and pools on the ground; the car's rear shows a **white/blue strip instead of red taillight glow**. 30 FPS | 2 | lens classification `src/extras/veh_shaders.cpp:344-351` |
| gta_sa_UeEAjaV1bg.png | 19:26:53 | street lamp | Lamp post with **no glow**; black wedge; walls lit. 52 FPS | 2 | `src/render/coronaShield.cpp:405-422` |
| gta_sa_P1wIrtWbxS.png | 19:26:59 | street lamp | White lamp head with **no glow**; black wedge; scattered texture dots. 56 FPS | 2 | same as above |
| gta_sa_d9pJB7ltsX.png | 19:27:08 | lamp cone | A **hard-edged white triangular fan** on the wall with no fixture or falloff; black silhouette figure. 54 FPS | 3 | `src/render/coronaShield.cpp:405-422` (cone quad), `:540-551` |
| gta_sa_qvtvBS82Vz.png | 19:27:14 | lamp cone | A **blue/purple opaque cone** floating in the dark doorway area; texture dots scattered around. 54 FPS | 3 | `src/core/main.cpp:1568-1588` colour; `src/render/coronaShield.cpp:405-422` |
| gta_sa_5PWzZT1cfo.png | 19:27:28 | traffic lights | Red and green dots floating on a black wall with **no glow and no fixture**; wall pure black. 56 FPS | 4 | `src/render/pipelinecommon.cpp:84-131`; `src/core/main.cpp:1568-1588` |

## Which lights look CORRECT (reference-quality)

- **gta_sa_5GcgiqryX4** — oncoming car headlights: small crisp white sprite pair + a warm pool on the road. This is the
  only vehicle-light instance in the batch that reads correctly end-to-end.
- **gta_sa_YpLpGmfsQ0** — the headlight ground pool itself is correct in shape and falloff; only the source sprite is missing.
- **gta_sa_7JlJLKHThS** — street-lamp halos with matching lit walls and ground pools; the closest to vanilla night lighting.
- **gta_sa_0ID0I4ITfl / 41UxR6bPwn** — traffic-light dots (red/green) have a small, plausible halo.
- **gta_sa_B1RWFm8dIR** (lamp halo only) and **gta_sa_jv71nty87b** (lamp head + halo) — the lamp glow itself is fine;
  everything around it is unlit.

Everything else either has no light feature on screen or is in the defect classes below.

## Grouped by class

| Class | Files | Sev |
|---|---|---|
| Night geometry near-black while sprites still draw | B1RWFm8dIR, jv71nty87b, zYUWfgpIXr, mCrYQfjH1E, urgshCWK76, xOOFQYe56r, ZcRJDZYu44, YpLpGmfsQ0, OnR6R3j3dI, 41UxR6bPwn, 5TwDYTpc2j, 0ID0I4ITfl, 5GcgiqryX4, 5PWzZT1cfo (14) | 3-5 |
| Oversized / undefined glow blob, no fixture, no falloff | B1RWFm8dIR, BJI7cNgNy1, 5TwDYTpc2j, 0ID0I4ITfl, 41UxR6bPwn, OnR6R3j3dI (6) | 2-3 |
| Lamp head dark / glow detached from the fixture | mCrYQfjH1E, urgshCWK76, 5GcgiqryX4, UeEAjaV1bg, P1wIrtWbxS, B1RWFm8dIR (6) | 2-4 |
| Vehicle light sprite missing or flat (head/tail/lightbar) | HYtWk3wZ2m, Gwqch56BPl, Z0bBO6IVaA, KrbJVcdIFG, FEKNTWIIDG, dt8kLCTZi7, yrU0bwutGE, 44kJZx4a69, jv71nty87b, YpLpGmfsQ0, 7JlJLKHThS (11) | 1-3 |
| Light cone hard-edged / opaque / wrong colour | xOOFQYe56r, 0ID0I4ITfl, 41UxR6bPwn, d9pJB7ltsX, qvtvBS82Vz (5) | 2-3 |

## Ranking (frequency × severity)

1. **Night geometry near-black** — 14 files × ~4 = **56**. Lowest-FPS frames (33-38) are the worst.
2. **Vehicle light sprite missing/flat** — 11 × 2 = **22**.
3. **Oversized glow blob** — 6 × 2.5 = **15**.
4. **Cone artifact** — 5 × 2.6 = **13**.
5. **Detached / dark lamp head** — 6 × 2.5 = **15** (ties 3).

## Suspects, in one line each

- `src/render/pipelinecommon.cpp:84-131` `ClampAmbientToSky` has no lower bound, so at night geometry goes to zero
  while sprite/corona batches still draw. This single path explains class 1 across all 14 files.
- `src/core/main.cpp:1568-1588` rewrites point-light sprite colour as `mult*color+16` with `f = 0xFF` and no clamp
  before the `RwUInt8` truncation (wrap past 255) — the blowouts (BJI7cNgNy1, 5TwDYTpc2j, 0ID0I4ITfl) and the
  blue cone (qvtvBS82Vz) are consistent with this.
- `src/render/coronaShield.cpp:405-422` keeps the CPointLights batch (cones + glow dots) inside the shield window,
  and `:540-551` forces the additive blend pair over it, so cone quads with saturated colour and high vertex alpha
  become opaque shapes (d9pJB7ltsX, xOOFQYe56r).
- `src/extras/veh_shaders.cpp:319-372` classifies lenses by texture-name substring; `vehiclelights128` is one
  texture for front and rear (`:340-351`), so rear lenses can be routed to the headlight path and lose their red
  glow (7JlJLKHThS rear strip, Gwqch56BPl/Z0bBO6IVaA dot without halo).
- God rays (`src/render/postfx.cpp:9262-9332`, `godRaysEnable`) were **not** the cause of anything in this batch:
  every capture is at night/dusk with the sun off-screen except the intro's horizon glow, which reads soft and correct.

## Cross-lane notes

- Black wedges (jv71nty87b, urgshCWK76, HYtWk3wZ2m, P1wIrtWbxS, ...) are geometry/texture-lane findings; from the
  light side they are consistent with zero ambient from the same class-1 root.
- The blocky window squares in 5TwDYTpc2j / 0ID0I4ITfl / 41UxR6bPwn are the far-LOD emissive texture, not a sprite defect.
