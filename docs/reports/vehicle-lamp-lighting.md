# Vehicle lamp lighting — street lamps / signals / headlights not reaching vehicle paint

Lane: vehicle-lamp-lighting. Sources of truth: live log
`E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (14:09–14:16 session, 22:33 in-game clock),
user reports @580@, @584@, @587@, @575@ and the code tree.
No build, no game writes, no HLSL touched (`--check-shaders` not required).

---

## 1. Evidence

### 1.1 Live log (`skygfx_dbg.log`, 14:09–14:16)

| line | receipt | what it proves |
|---|---|---|
| 837 | `[ShadowSys] … cluster=0` | shadow cluster tier off (unrelated) |
| 9844 | `[ForwardPlus] collected 18 lights, gpu=18 rawGameCount=18` | the game's `CPointLights` list (street lamps + signals) **is** being collected and published — 18 lights reach the GPU constant block every frame |
| 9845 | `[FpCull] kept=4 culled=14` (also `kept=5 culled=6`, `kept=4 culled=6`) | only 4–5 of those lights survive the screen-tile frustum per frame (correct: the rest are off-screen) |
| 9813/10412 | `[FpUpload] n=18 maxN=20 nan=0`, `[ForwardPlus] const cache: calls=380462 uploads=471 reused=379991` | c45/c48-c111 are uploaded and then reused; the cluster block is live during vehicle draws |
| 9774–10948 | `[FpCollect] lights=16/17/14/13/12/11/10 …` | the count moves with the world streaming, i.e. these are the world lamps |
| `[PtLightBody] body entry: …`, `[PtLightWin] enter corona=1 pl=1 body=1` | the game's **additive street-lamp ground-pool sprite batch** is being drawn every frame |
| 14:13:16.520 | `[VehLightTod] … nightK=0.21 boost=1.26` | TOD night factor at 22:33 = **0.21** only (`nightK = 1 − Luma(skyTop)·1.8`, skyTop (137,110,64) → luma 0.442); lens boost is therefore essentially the daytime value |
| 5475… | `[VehBlack] … base=0.000 matCol=(0.00,0.00,0.00)` | vehicle paint base can be 0.0 at night → the only light a car can show is the VS ambient + cluster |
| 14:13:16.320 | `[SysDump] pAmb=(0.14,0.12,0.11) … floor=0.135 ambFloor=0.092` | the **VS** ambient a vehicle body is shaded with is the game ambient ≈ 0.14, not the PS ambient |
| 14:13:16.489 | `[PBR-Ambient] raw=(0.103,0.053,0.053) final=(0.824,0.753,0.694)` | the PS c24 ambient is boosted to 0.82 (used for sky hue tie + dark-paint lift, **not** for the body term) |
| 14:13:16.330 | `[PipeLights] n=75084 dir0=(-0.393,0.628,0.672) col0=(0.498,0.498,0.498) anyNaN=0 anyZero=0 pin=2` | the 7 direct lights are a single sun + 6 empty slots; no lamp is ever among them |
| — | **no `[PtLightCol]` / `[CoronaDrawPost]` lines in the tail** (grep returned 0) | the glow-dot/cone colour receipts are bounded/consumed earlier in the session, not a light source for vehicles |

### 1.2 Screenshots (user, 21:49 / 22:06 / 22:31 / 22:53)

- **21:49 Conference Center** — dark unlit cars under lit street lamps.
- **22:06** — cars barely lit; faint orange under-glow only.
- **22:31** — vehicles under lamps still dark/matte.
- **22:53 (@587@)** — *"bottom parts the lights that show are perfect, but the lights on top and side that are on the building and properly illuminating peds and scene are missing on vehicles"*.
- **@584@** — *"only white lights are showing prely"*, *"when parked the lights from cars next to it dont"*, *"some lights feel brighter than others"*, *"cars should properly receive illumination like the roads, the light from the roads should affect the highlight same way as other one does"*, *"streetlamps not hitting, front lamps not hitting"*.

### 1.3 Who is supposed to light what (chain audit)

| domain | consumer of light | source |
|---|---|---|
| road / buildings | `BuildingPBRPS.hlsl [main_building]` → `ClusterResolve2` + `ClusterDiffuse` (c45/c48-c111) **plus** the game's additive lamp ground-pool sprite (`[PtLightBody]`) **plus** the vertex prelight night bake (`buildingPipe.cpp` `bldVertexIsLampYellow`, `:729,860,875`) | cluster + sprite + bake |
| peds | **no cluster consumer at all** (grep `ForwardPlus`/`cluster` in `src/entities/chars_*.cpp` = 0 hits) → they are "lit" by the additive glow sprites drawn over them + timecycle ambient | sprite + ambient |
| vehicles | `VehiclePBR_Modern.hlsl main()` / `main_rubber()` → `ClusterResolve2` (c45/c48-c111, s5) — **the only dynamic light a car body has**; no prelight bake, no sprite pool | cluster only |

The 22:53 screenshot is explained by that table: the "lights on top and side that illuminate peds and
scene" are the **additive glow/cone sprites**, drawn *in the world* — objects behind them (walls, peds,
sidewalk) keep the additive glow, while a vehicle drawn in front of them **occludes** the sprite and
receives nothing, because (see §2) the cluster copy of the same lamp is ~1 % of what paint needs.
It is not the light that fails for vehicles — it is that the vehicle domain has no equivalent energy.

---

## 2. Root cause (upstream break)

**One break, three mechanisms, all upstream in the shared cluster-light energy model:**

### 2.1 The vessel: SA's CPointLights are sprite colours, not radiance

`src/render/fp_collect.cpp:145-170` copies the game's registry verbatim
(`intensity = cr + cg + cb`), and `src/render/fp_upload.cpp` (pre-fix `:306`) uploaded

```
colData = light.rgb * light.intensity      // rgb * (r+g+b)
```

so a light's strength was its colour **squared** by its own brightness sum — a warm lamp
(0.5,0.4,0.25, sum 1.15) ships ≈0.58/0.46/0.29 while a saturated red signal (1,0.1,0.1, sum 1.2)
ships 1.20/0.12/0.12 — a 3–10× spread for lights the game authored as "equally bright".
→ the user's *"some lights feel brighter than others"*.

### 2.2 The suppression: the shader window collapses at lamp height

`shaders/include/PBRSharedPS.hlsl:171-179` `ClusterDir()`:

```
float a = saturate(1.0 - dist / max(cpos.w, 1e-6));
atten   = Content(lightC) * a * a;          // squared window
```
`ClusterDiffuse()` (`PBRSharedPS.hlsl:326-331`): `baseColor * Burley(...) * lightC * atten * kD / π`.

A street lamp head sits 6–9 m above the road (SA lamp light radius is a sprite radius, ≈10–15 m), so
`a ≈ 0.3–0.45` → `atten ≈ 0.09–0.20`, then `/π` and `kD`:

| light | dist / radius | atten | uploaded col | diffuse on white paint |
|---|---|---|---|---|
| street lamp above a car | 7 / 12 | 0.17 | ≈0.58/0.46/0.29 | **≈0.004–0.01 linear** |
| red signal 4 m from a car | 4 / 14 | 0.51 | 1.20/0.12/0.12 | ≈0.03 (visible red tint) |

vs. the vehicle body at night: VS ambient `pAmb (0.14,0.12,0.11) × surfProps.ambient × matCol`
(`vehiclePipe.cpp:1493-1530`, `[SysDump] pAmb=(0.14,0.12,0.11)`) ≈ 0.05–0.07.
So lamp light on paint is **1 % → invisible**, and the only cluster light that survives the math is a
*saturated* one → exactly *"only red and green lights faintly, regular lights look like that"*.

`SpecSceneScale` (`SpecCommon.hlsl:138-141` = `max(ambScale, 0.15)`) was checked as a second
suppressor: at night `ambScale = 0.8` (c24 final) → 0.8, **not** the break (kept).

### 2.3 The missing source: nothing in the game lights a car from another car

- SA **never** registers vehicle headlights in `CPointLights` (the registry only ever holds world
  lamps/signals/sirens: `[FpCollect] lights=18 … veh=0` pre-fix). Vanilla's "headlight pool" is a flat
  `CShadows` decal on the ground plane — it exists on asphalt only.
- `src/render/vehiclePipe.cpp` draws the headlight lens meshes (`VehiclePBR_Modern` / `Glass_Vehicle`)
  but **never submitted a light**: grep `ForwardPlus_Submit…`/headlight light = 0 hits pre-fix.
  → *"when parked, the lights from cars next to it don't"*, *"front lamps not hitting"*.

### 2.4 Second order: the tile cap dropped lights in collect order

`src/render/fp_cull.cpp:150-170` (pre-fix) kept the **first 4** lights matching a 16×16 px tile in
collect order and dropped the rest. At night, with lamps + signals + (new) headlight emitters, a tile
that holds more than 4 lights lost whichever was collected last, not whichever was farthest:
*"some lights … don't hit at all"* / *"brighter than others"*.

### 2.5 Darkening class residual (darkening-disable.md §2.7) — same "vehicles only" symptom

Three `CCullZones::PlayerNoRain()` dampens survived the scene-side kill:

| # | site (pre-fix) | effect |
|---|---|---|
| 1 | `src/render/vehiclePipe.cpp:1428/1458-1461` | PBR vehicle ambient `× 0.55` inside NO_RAIN volumes |
| 2 | `src/render/neo_render.cpp:164-169` | CAR_NEO vehicle ambient `× 0.55` |
| 3 | `src/render/vehicle_specular.cpp:356-363/387/538-542` | `[GarageSun]` vehicle direct sun gated to **0** |

Root cause is the same class: a **spatial** cull-zone attribute evaluated at the player/camera position
(`gta-reversed CullZones.cpp:133`) that dims vehicles only, while the road, peds and buildings beside
them keep full illumination → *"cars go dark under cover while roads stay lit"*.

---

## 3. Fix

| # | file:line | change |
|---|---|---|
| A | `src/skygfx.h:1440-1448`, `src/render/forwardplus.h:20-57` | API: `VEH_CLUSTER_LAMP_GAIN 8.0f` (single owner), `ForwardPlus_SetConstantsGain(float)`, `ForwardPlus_SubmitVehicleLight(...)` |
| B | `src/render/fp_upload.cpp:278-283` | gain is part of the frame-cache key (`s_fpGainLive`, `s_fpBlockPinned`) so a vehicle/building interleave re-publishes c48-c111 instead of reusing the other path's encoding |
| C | `src/render/fp_upload.cpp:311-341` | **two encodings**: `gain == 1` (building/road) keeps the legacy `rgb*(r+g+b)` **byte-identical**; vehicle encoding is `rgb*gain` (no self-square → strength tracks the authored colour, uniform), clamped `[0, 24]`, NaN/inf sanitised as before |
| D | `src/render/fp_upload.cpp:390-456` | `ForwardPlus_SetConstantsGain(gain)`; `ForwardPlus_SetConstants()` is now a wrapper with `gain = 1.0f` (every existing caller unchanged) |
| E | `src/render/vehiclePipe.cpp:3841` (rubber) and `:4522` (opaque PBR) | vehicle paths upload the cluster block with `VEH_CLUSTER_LAMP_GAIN` → the **same lamps/signals** that light the road now light the paint **and** the specular through the same `ClusterResolve2`/`ClusterDiffuse`/`SpecLobe` path (parity law) |
| F | `src/render/vehiclePipe.cpp:41-107` (`vehSubmitHeadlightEmitter`), `:3327` (call from the light-mesh branch) | every visible headlight lens at night (`nightK ≥ 0.10`) submits **one** emitter per vehicle at the front bumper (`clump`-keyed → left/right lenses collapse to one), radius 16, warm white scaled by the same TOD law, uniform for every model |
| G | `src/render/fp_collect.cpp:42-108` (registry + `ForwardPlus_SubmitVehicleLight`), `:238-263` (append + receipt) | emitters are appended after the game's lights with `intensity = 0` → **vehicle-domain only** (the building/road upload multiplies by intensity = 0 → no road/building change); colour pre-divided by the gain so `rgb*gain` lands on the intended value |
| H | `src/render/fp_cull.cpp:155-196` | tile fill is now **nearest-4** (sphere-AABB distance ranked, replace-farthest), deterministic instead of collect-order |
| I | `src/render/vehiclePipe.cpp:1493-1532` | residual 1: `isSheltered = false`, `×0.55` block deleted, `CCullZones__PlayerNoRain()` no longer called |
| J | `src/render/neo_render.cpp:164-175` | residual 2: same neutralisation for CAR_NEO |
| K | `src/render/vehicle_specular.cpp:344-372,376-390` | residual 3: `vehGarageSunGateUpdate()` returns `1.0f` unconditionally; the dwell/ease state machine, `vehGarageVolumeRaw()` and `vehGarageDoorSunlit()` are **deleted** (no `PlayerNoRain` call left in the file); receipt gains `killed=1` |

Net effect of E + C on the §2.2 table: lamp `col = rgb × 8` = 4.0/3.2/2.0 × `atten 0.17–0.20` →
`lightC·atten ≈ 0.7–0.8` → diffuse `≈ 0.10–0.20 + ` specular glint on white paint, i.e. **+2 to +6×
the night VS body** — visible, warm and directional, and still 0 at the radius edge.
Headlights (`F`/`G`): effective colour ≈ 0.9/0.86/0.70 × TOD scale, radius 16 → a car parked within
~10 m of another car's nose gets ≈0.1–0.25 linear + a specular lobe.

---

## 4. Preserved behaviours

- **Buildings / roads**: `ForwardPlus_SetConstants()` → gain 1 → the c48-c111 encoding is
  **bit-identical** to the pre-fix build (same `rgb*(r+g+b)`, same clamp-free path, same upload order).
  Emitters carry `intensity = 0` so they contribute 0 (`Content() == 0` → `atten = 0`) to that domain.
- **HLSL untouched** → SM3.0 instruction counts, registers (c45/c48-c111/s5), `SpecCommon`/`PBRSharedPS`
  unchanged; no NaN risk introduced (all new math is CPU float with finite guards).
- **D3D9 state**: no new render/target/sampler writes beyond the pre-existing `ForwardPlus_SetConstantsGain`
  body (same c45/c48-c111 + s5 assert + `FpSaveStage5`); the emitter path touches no D3D state at all.
- **legacyFaithful**: vehicle callback head still forwards to the vanilla PC callback (V13), so none of
  this code runs; `vehGarageSunGateUpdate()` keeps returning 1.0 exactly like its legacy branch did.
- **Cutscene pin / sun pin / `[VehSun]` / `[GarageSun]` fields**: unchanged; `[GarageSun]` only gained
  `killed=1` at the end. `[VehLight]`, `[VehLightTod]`, `[VehPBRConst]` formats untouched.
- **Brightness contract**: the exposure/tonemap chain was not edited in this lane; the scene-side kill
  (`kSceneAdaptKillSwitch`) stays as it is; night floor still gated to genuine night.
- **Night look**: the gain only scales the *cluster* term for vehicles; the sun, ambient, env/IBL and
  tone curve are unchanged, and the emitter is night-gated (`nightK ≥ 0.10`), so daylight is unchanged.
- **Per-model uniformity**: no model/class test anywhere in the new code (only `clump` identity for
  dedupe and the existing `vehLightSideProbe` for front/rear).

---

## 5. Receipts to expect after the next build

| receipt | expected |
|---|---|
| `[FpCollect] lights=<n> cap=256 dup=0 raw=<n> gpu=<n> veh=<k>` | `veh=0` in daytime; `veh=1…8` at night with cars on screen — proves headlight emitters enter the cluster |
| `[FpUpload] n=<n> maxN=<n> nan=0 gain=8.0` (and `gain=1.0` lines from building/road) | both encodings publishing; `gain=8.0` proves the vehicle block is the gained one |
| `[ForwardPlus] const cache: calls=… uploads=… reused=…` | uploads rise slightly (2–4 per frame instead of 1: one per domain switch), reuse stays >99 % |
| `[VehLamp] submits=<k> gain=8.0 nightK=<0.xx> radius=16.0 col=(0.90,0.86,0.70)`-ish | emitted at night only, `submits` ≈ number of on-screen vehicles with lenses; `col` scales with `nightK` |
| `[GarageSun] vol=0 doorSun=0 gate=1.000 sun=(…) used=… killed=1` | `vol=0`/`gate=1.000`/`killed=1` on every line — the NO_RAIN gate can no longer zero the sun |
| `[FpCull] kept=<k> culled=<n>` | unchanged meaning; `kept` should include lamps + emitters |
| `[VehAmb]` / `[VehAmb2]` | unchanged (the hard floor still applies); the `×0.55` shelter dip is gone from the value |

Verification path for the user: stand at night under a street lamp next to a parked car →
`[FpCollect] … veh>0` while a neighbour's headlights are visible, and cars under the lamp must now
show a warm directional lift + a specular glint, with buildings/roads unchanged.

---

## 6. Risks / notes for the next build

1. **Gain constant is a judgement value.** 8.0 was derived from the §2.2 arithmetic (lamp 6–9 m above
   the car, radius ≈10–15). If lamps read too strong/too weak, the single knob is
   `VEH_CLUSTER_LAMP_GAIN` in `src/skygfx.h:1443` — no per-model path.
2. **Headlight "on" state is inferred from night (TOD), not read from the vehicle flags.** SA's vehicle
   flags offset was not verified in this lane (not read anywhere in the repo), so the emitter is gated
   on `vehLightNightK() ≥ 0.10` — traffic runs with lights off in daylight and on at night, so this
   matches the game. A car whose lights are switched off at night still emits. No crash surface: the
   emitter only reads the clump frame LTM (null- and length-guarded).
3. **Emitters share the 4-per-tile slots with lamps** (both domains use the same tile atlas). With many
   cars + lamps in one 16 px tile a lamp could still be evicted — mitigated by the nearest-4 rule (H),
   and emitters are `intensity = 0` for the building domain but still occupy the slot. If building
   tiles lose lamp light at night, reducing `FP_MAX_VEH_EMITTERS` (`fp_collect.cpp`, 8) is the knob.
4. **Gain switch re-publishes c48-c111** at each vehicle↔building transition per frame (≈2–4 uploads of
   64 registers per frame). Negligible vs. the per-mesh uploads already happening; the reuse counter in
   `[ForwardPlus] const cache` will show it.
5. **Rare edge (unchanged, now pinned)**: a tile-upload failure keeps the previously published block
   (`s_fpBlockPinned`) so a gain switch cannot re-publish this frame's counts against an unpaired atlas.
6. **Not verified by running** (lane constraint: no build / no game writes while the user is testing).
   Compile-verified only: `cl /Zs` exit 0 for `fp_upload.cpp`, `fp_collect.cpp`, `fp_cull.cpp`,
   `vehiclePipe.cpp`, `neo_render.cpp`, `vehicle_specular.cpp`.
7. **Darkening residuals I–K** are neutralisations, not re-tunings: if a future build wants garage
   shading back, re-introduce it on a *per-vehicle* basis (not the camera/player cull-zone), otherwise
   it will keep flipping with position.

---

Fix type: vehicle lamp lighting (dynamic lights on vehicles: cluster lamp/signal gain + headlight emitters + nearest-N tile fill + 3 NO_RAIN darkening residuals neutralised) | Duration: ~55 min (single lane session 2027-01-01) | Files: src/skygfx.h, src/render/forwardplus.h, src/render/fp_upload.cpp, src/render/fp_collect.cpp, src/render/fp_cull.cpp, src/render/vehiclePipe.cpp, src/render/neo_render.cpp, src/render/vehicle_specular.cpp, docs/reports/vehicle-lamp-lighting.md
