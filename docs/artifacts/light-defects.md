# Light Defects — San Andreas captures, 2026-12

Lane: **LIGHTS**. Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12` (ShareX hashes; only `gta_sa_*` captures).
Every row below was opened and inspected — nothing is inferred from a file name.

Coverage: the folder holds **767** `gta_sa_*` captures. **33** were opened for this lane (newest first, plus every
recent night/dusk/interior shot and the older night batch). The remaining captures are dominated by daytime
black-wedge geometry already catalogued in `screenshot-catalog-2026-12.md`; a light-specific defect in an unread
file is still possible.

Severity: 1 = cosmetic, 5 = scene unreadable.

## Per-screenshot lighting defects

| File | mtime | What is visible | Sev | Suspect code path |
|---|---|---|---|---|
| gta_sa_3F0Z8dFFfo.png | 2026-12-20 19:20 | Night driveway: ground slab lit, everything else pure black; a single faint red glow dot in the sky; tiny red/green specks mid-frame | 4 | Night ambient clamp `src/render/pipelinecommon.cpp:84-131`; lamp/corona glow `src/render/coronaShield.cpp:405-422` |
| gta_sa_JL72AXFW4T.png | 2026-12-20 19:20 | Whole frame black except HUD and a sliver of pavement; a faint bank of street lamps is barely a smudge | 5 | `src/render/pipelinecommon.cpp:84-131` (ambient clamp), `:167-169` (ambient floor) |
| gta_sa_npyTfpC8il.png | 2026-12-20 01:19 | Night street ~100 % black; ONE street lamp with a small warm halo, distant building windows as tiny warm dots, red taillight dots | 5 | `src/render/pipelinecommon.cpp:84-131`; `src/core/main.cpp:1568-1581` (point-light colour) |
| gta_sa_bZIFnGw7fH.png | 2026-12-20 01:19 | Dusk/night street: street lamp and a row of warm window/glow dots render, but buildings and the whole block are pitch black; no light pool on the road | 4 | `src/render/pipelinecommon.cpp:84-131`; building ambient `src/render/buildingPipe.cpp:269` |
| gta_sa_u9XI1XHHCJ.png | 2026-12-19 23:24 | Night tutorial: scene almost black; distant lights are bare red/green dots with no glow; a soft headlight pool lights the character | 4 | `src/render/coronaShield.cpp:405-422`; `src/core/main.cpp:1568-1581` |
| gta_sa_IVyRw5pAyx.png | 2026-12-19 23:23 | Night alley: side walls lit, back wall pure black, two faint warm smudges near the top centre where a lamp should be | 3 | `src/render/pipelinecommon.cpp:84-131`; `src/render/coronaShield.cpp:405-422` |
| gta_sa_j3cMUEVyVI.png | 2026-12-20 19:17 | Interior: ceiling lamp glow is a hard-edged **opaque yellow cone/triangle** floating over CJ's head (no falloff, no texture) | 3 | `src/core/main.cpp:1568-1581` (point-light colour wrapper, f forced 0xFF), `src/render/coronaShield.cpp:405-422` |
| gta_sa_VZ2gWGYTtF.jpg | 2026-12-20 06:33 | Same interior yellow cone over the doorway, fully saturated yellow, sharp edges | 3 | same as above |
| gta_sa_2Fms5lbeJG.png | 2026-12-20 06:33 | Same yellow cone over the doorway in the CJ-house interior | 3 | same as above |
| gta_sa_Voi7807u8G.jpg | 2026-12-20 19:18 | Yellow cone again, this time large and completely opaque (covers the doorway) | 3 | same as above |
| gta_sa_NHVpg97x26.png | 2026-12-18 00:15 | Dark interior, yellow cone at the doorway; room itself very dark | 4 | same as above + `src/render/pipelinecommon.cpp:84-131` |
| gta_sa_zJ634uJb3C.jpg | 2026-12-20 01:17 | Airport ceiling light: a **black rotated rectangle** with a soft glow blob inside it, offset from the white fixture | 3 | Black-quad root cause documented `src/core/main.cpp:2021-2074`; `src/render/coronaShield.cpp:424-430`; blend leak `src/render/postfx.cpp:4042-4049` |
| gta_sa_SGO64ERZjY.png | 2026-12-20 01:17 | Same black rectangle + glow over a ceiling fixture, clearly larger than the fixture | 3 | same as above |
| gta_sa_4P19UGBF5c.png | 2026-12-20 01:17 | Ceiling fixtures have grey/black smudges, one fixture half black | 2 | same as above |
| gta_sa_qPjWMyuvol.png | 2026-12-20 04:00 | Daytime: huge patchy black shadow field on the ground around the car, hard blobby edges | 4 | SSAO / shadow accumulation (postfx SSAO path, `config->ssaoEnable`); see `docs/artifacts/screenshot-catalog-2026-12.md` for 4 more |
| gta_sa_KppIDe4M9a.png | 2026-12-17 20:47 | Night: oncoming car headlights cast two ground pools and the traffic light glows green, but the near car's red taillights are dark maroon with no glow/corona; a stray white streak right of the car | 2 | Light-sprite branch `src/render/vehiclePipe.cpp:2875-2913`; lens tint `src/extras/veh_shaders.cpp:193-207` |
| gta_sa_V9jRqVfwDE.jpg | 2026-12-18 17:55 | Night truck: white front lights and red rear lights are flat colour dots with no glow halo and no light on the ground; 35 FPS, build B 12-18 05:02 | 2 | `src/render/vehiclePipe.cpp:2981-3008` (additive block), `src/extras/veh_shaders.cpp:193-207` |
| gta_sa_ZPBen6RlEh.png | 2026-12-20 01:17 | Dusk police stop: car paint washed pale, only one small red dot (brake light) glows; the cruiser's lightbar/headlights show no glow | 3 | `src/render/vehiclePipe.cpp:2875-2913`; paint path (cross-lane) |
| gta_sa_hqJQHXcUG2.png | 2026-12-17 20:47 | Night street: lamps render as very large soft orange blobs with no fixture and no defined pool; buildings lit warm | 2 | `src/core/main.cpp:1568-1581`; `src/render/coronaShield.cpp:405-422` |

Not lighting defects (read, but recorded elsewhere): `ogB3hAu6TJ`, `1V2Mg1CSa3`, `fQQ7FTBcON`, `tt92f8LRbr`,
`wpryxwsoKi`, `oIBIWTk2fn`, `fz3dldtizl`, `MXpgRpFMLy`, `Ov49KyWvZM`, `GubzWJ7Big`, `lSYOMBkxnq`,
`8LvCbVhT1y`, `4O3juLSmlI` — black-wedge / missing-texture / yellow-vegetation frames with no light feature on
screen. (`qOxXNQeIk2` belongs to the shadow-blotch class, from the catalog.)

## Grouped by class

| Class | Count (this sample) | Files | Typical sev |
|---|---|---|---|
| Night scene near-black (lamps glow, everything else unlit) | 6 | 3F0Z8dFFfo, JL72AXFW4T, npyTfpC8il, bZIFnGw7fH, u9XI1XHHCJ, IVyRw5pAyx | 4-5 |
| Opaque yellow light cone (interior ceiling lamp) | 5 | j3cMUEVyVI, VZ2gWGYTtF, 2Fms5lbeJG, Voi7807u8G, NHVpg97x26 | 3-4 |
| Black rectangle + glow (light fixture / corona) | 3 | zJ634uJb3C, SGO64ERZjY, 4P19UGBF5c (minor) | 2-3 |
| Ground shadow blotches / patchy black shadow fields | 2 (+5 in catalog) | qPjWMyuvol, qOxXNQeIk2 (catalog) | 4 |
| Missing glow / no light pool on vehicle lights | 3 | KppIDe4M9a, V9jRqVfwDE, ZPBen6RlEh | 2-3 |
| Oversized lamp glow blob (no fixture, no pool) | 1 | hqJQHXcUG2 | 2 |
| Flicker | 0 observed | — | — |

## Ranking (frequency × severity)

1. **Night scene near-black** — 6 × 4.5 = **27**
2. **Opaque yellow light cone** — 5 × 3 = **15**
3. **Ground shadow blotches** — 2 × 4 = **8** (12 if the catalog's 5 are counted)
4. **Black rect + glow** — 3 × 2.7 = **8**
5. **Missing vehicle light glow** — 3 × 2.3 = **7**
6. **Oversized lamp blob** — 1 × 2 = **2**

## Top 3 and the minimal fix

### 1. Night scene near-black
The ambient is forced under the sky luminance at night, so geometry gets no ambient while lamp/corona sprites
still draw.
- `src/render/pipelinecommon.cpp:84-131` `ClampAmbientToSky` — `k = skyL / ambL` with no lower bound; at night
  `skyL` is tiny, so `k` ~ 0.
- `src/render/pipelinecommon.cpp:133-166` `GetTimecycleAmbient` is the single choke point for buildings, vehicles,
  peds and neoCarpipe.
- Minimal fix: floor the clamp factor (e.g. `if(k < 0.35f) k = 0.35f;`) or skip the clamp while the game's night
  lights are active (`LightsOn`), instead of relying on the absolute ambient floor at
  `src/render/pipelinecommon.cpp:167-169`.

### 2. Opaque yellow light cone
`CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect` rewrites the point-light sprite colour from
`pointLights[currentLight].color * mult + add` with `add = 16` and `f = 0xFF`, and the float result is truncated
into `RwUInt8` with no clamp (wraps past 255).
- `src/core/main.cpp:1568-1581` — the wrapper (installed at `src/core/main.cpp:5560`, `0x700B6B`).
- `src/render/coronaShield.cpp:405-422` keeps the CPointLights fog-cone batch inside the forced-additive window
  (`coronaShield.cpp:540-551` forces the blend pair), so a saturated colour plus high vertex alpha becomes an
  opaque cone instead of haze.
- Minimal fix: clamp in the wrapper before the call, e.g.
  `r = min(255.0f, mult*pointLights[currentLight].color[0]+add);` (same for g/b), and keep the cone's vertex
  alpha (`alpha`) from the source instead of letting the shield's ALWAYS alpha test pass everything.

### 3. Ground shadow blotches
Large patchy black blobs on the ground in daylight, clustered in the 03:59-04:00 captures.
- SSAO path (`config->ssaoEnable`, `src/entities/chars.cpp:502` consumes `g_ssaoDepthTex`) or the shadow-map
  accumulation feeding it.
- Minimal fix location: the SSAO/shadow pass output in `src/render/postfx.cpp` (SSAO composite before the colour
  filter); clamp the AO term to a floor (e.g. `ao = max(ao, 0.35)`) and reject samples whose depth delta exceeds
  the radius, which removes the blobby fields without touching lighting.

## Cross-lane notes
- Vehicle bodies rendering solid black (`ogB3hAu6TJ`, `1V2Mg1CSa3`, `tt92f8LRbr`, `fQQ7FTBcON`) are recorded by the
  geometry/texture lane; from the light side they are consistent with zero ambient + no direct light reaching the
  car shader, i.e. the same root as class 1.
