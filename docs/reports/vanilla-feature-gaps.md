# Vanilla feature-gap survey — GTA SA features we dropped / stubbed / broke / never hooked

Date: 2026-12-31 · Lane: vanilla-feature gap survey (read-only; this file is the only write) ·
Project: `C:\Dev\shaisse_hub\skygfx_plus`

User intent (@276@, broader sweep): find **every restorable vanilla feature** — things the
original GTA SA does that our remaster removed, stubbed, broke, or never hooked. (Smog is
explicitly **another lane** — `smog-restore.md`, skipped here; **STATUS: fixed by `smog-restore.md`**, code complete.)

## 0. Method & sources

| Source | Role |
|---|---|
| `E:\dev(dave)\releases\GTASource\gtasa_src-main` | **primary vanilla code tree** (pre-release dev source: `ScreenFX.cpp`/`Main.cpp`/`Camera.cpp`/`lights.c`/`PointLights.cpp`/`GtaPlugins.cpp`/`pipes/*`/`modelinfo/*`). Partial: `CRenderer`/`CShadows`/`CWeather` bodies are *called* here, not defined. |
| `E:\dev(dave)\releases\GTASource\UndefinifiedGrove-pc_1.00` | **scripts + data only** (`main/**/*.sc`, `data/timecyc.dat`, `data/water.dat`, `data/gridref.dat`) — no engine code (same finding as `smog-restore.md` §1.1). Contributes script/data citations only. |
| `E:\dev(dave)\releases\GTASource\gta-reversed-master` | shipped-exe corroboration (addresses/`RH_ScopedInstall` lines) where the dev tree lacks the definition — same practice as `baseline-parity-postfx.md`. |
| Ours | `src/` (281 files), `docs/reports/spec-match-audit.md` (§1 matrix — **extended, not duplicated**), `baseline-parity-postfx.md` (postfx parity table — postfx rows below are **pointers** to it), `source-coverage-map.md`, `receipt-catalog.md`, `hook-inventory.md`, `ini_map.md`. |

Status legend: **PRESENT-AND-ENHANCED** (vanilla feature kept + improved) ·
**PRESENT-UNTOUCHED** (vanilla runs in the exe, we never hooked it) ·
**PRESENT-BUT-STUBBED** (we expose it but the implementation is a no-op/scaffold) ·
**DROPPED** (vanilla had it; at our default state we don't) · **REPLACED** (vanilla dropped,
we ship a substitute) · **BROKEN** (receipt evidence it fails live) · **IN-FLIGHT** (a running/
completed lane already owns it — do not re-lane).

**Answer first:** the remaster keeps far more vanilla behavior than it breaks — most of the
postfx chain, visions, heat haze, rain, wet roads, coronas, radar, LOD/multi-pass are intact
or enhanced. The real gaps cluster in **four** places: (1) defaults that silently turn vanilla
features **off** (sun glare on the default preset; PS2 vision variants on mission night/
infrared vision); (2) our own new geometry paths that vanilla fog/lightning never reaches
(distance fog — **already fixed by the distance-fog lane**; lightning flash — unverified);
(3) the **shadow Map mode stub**; (4) two live **BROKEN** systems with receipts (blood
decals; grading exposure — grading already has unbuilt fixes). ~10 never-hooked vanilla
features need only a **visual regression verify**, not code.

---

## 1. Priority table

Priority: **P0** = broken/missing at defaults with user-visible impact · **P1** = restorable
with small effort riding systems that just landed (fog/atmos, lights pin, eye-adapt, menu
rows) · **P2** = real but bounded · **P3** = verify/no-op. Effort S ≤ small diff or verify ·
M · L.

| # | Pr | Feature | Vanilla source (file:line — dev tree · UG tree / shipped addr) | Our status + evidence | Effort | Recommended lane/action |
|---|---|---|---|---|---|---|
| 1 | P0 | **Distance fog / aerial haze reaching PBR geometry** | per-frame RW fog `Main.cpp:1920-1922,2935-2940` (dev) · UG `data/timecyc.dat` fogStart/farClip | **DROPPED→IN-FLIGHT**: `grep -rn oFog shaders/` = 0 hits — game fog never reaches PBR VS/PS; our `DrawHeightFog` was capped at 15 % (root cause in `distance-fog.md`). **STATUS: fixed by `fog-vanilla-match.md`** (hybrid vanilla-linear/Koschmieder curve, code complete; runtime capture pending; builds on `distance-fog.md`) | S (verify) | **distance-fog lane (code complete)** — runtime capture only; no new lane |
| 2 | P0 | **Vehicle sun glare `CVehicle::DoSunGlare`** | call in `CVehicle::Render` exe 0x6ABCFD · gta-reversed `Vehicle.cpp:4056` (install `:191`); dev tree `Automobile.cpp:7682` call commented pre-release | **DROPPED-by-default**: default preset "Maximum (Default)" ships `doglare=0` (`presets_table.cpp:98+`); explicit `sunGlare=0` installs the skip (`main_config.cpp:1789-1793`, hook `main_hooks.cpp:592`, naked asm `main_lights.cpp:79`). Root cause open: `black-mass-light-projection.md` P10 (pink/yellow blob = additive glare sprite) | S after P10, else M | close **black-mass P10**, then flip preset/default; `cutsceneGlareFix` already default 1 (`main_config.cpp:2750`) |
| 3 | P0 | **Lightning flash white-ambient on PBR buildings** | `lights.c:95-103` — `SetLightsWithTimeOfDayColour` forces ambient 1.0 on `CWeather::LightningFlash`; sky flash `Main.cpp:2942-2946,4235-4240` (dev) · UG storm weathers via `data/timecyc.dat` | **PARTIAL DROPPED (unverified)**: vanilla flash path runs in the exe (our `SetLightsWithTimeOfDayColour` wrapper is **not wired**, `main_lights.cpp:12-20`), but our building pipe only force-whitens under `lightningIlluminatesWorld` **default 0** (`buildingPipe.cpp:599`, `main_config.cpp:1874`). Whether the vanilla white ambient survives our ambient clamp chain on PBR is unmeasured | S | atmos/lighting **verify capture** during a storm on `pipeline=PBR`; if suppressed → flip gate default or pass-through |
| 4 | P0 | **Blood decals (stage-0 texture state)** | vanilla decal draw path (game exe; receipts in `spec-match-audit.md` §1.4) | **BROKEN**: live `[DecalState] s0cop=4 ×103 / s0cop=3 ×65` (healthy 2/3); re-pin held back pending post-bind probe; top suspect external `BulletWorks.asi` | M | **asi-interaction lane P1-3** (probe → re-pin); already spec-match-audit I7 |
| 5 | P1 | **Shadow "Map" mode (directional shadow-map scaffold)** | `CShadows::RenderStaticShadows`/`RenderStoredShadows` `Main.cpp:1950-1951,3344-3350` (dev) · gta-reversed `Shadows.cpp:557,757` @ 0x708300/0x70A960 | **PRESENT-BUT-STUBBED (historical). STATUS: fixed by `shadow-system-mcla-rage.md`** — Map mode implemented (single-cascade R32F+D24S8 sun map, 4-tap Poisson PCF, building+vehicle casters, `shadowStyle` resolver, `SHADOW_MAP_IMPLEMENTED=1`); `shadows.cpp` no longer clamps mode 3 to Contract. Menu/runtime verify still recommended. | L (M5) / S (label) | either land the M5 scaffold (`sunShadow.cpp` already has single-cascade PCF) or **label/hide the row** (menu lane) |
| 6 | P1 | **Mission night / infrared vision** | `ScreenFX.cpp:3293` NightVision, `:3673` InfraredVision, strengths `:141-147,169-175` (PC 48/64) · UG `main/story_missions/Desert/desert8.sc:1019` (`WEAPONTYPE_INFRARED`), `LA2/finaleB.sc:525`, `Vegas/heist9.sc:477` (`WEAPONTYPE_NIGHTVISION`) | **PRESENT-AND-ENHANCED** at fresh-INI defaults (hooks `main.cpp:732-736` → `postfx_colourfilter.cpp:319-322,357-360` dispatch **vanilla** when `nightVision/infraredVision != 0`; strengths parity `main_config.cpp:140-144` = 48/64 PC, 16/24 PS2). **But** default preset row14 sets `infraredVision=nightVision=0` (**PS2 port**) and `presets_vanilla.cpp:61-64` sets `grainFilter=grainEnable=infraredVision=nightVision=0` while its own header claims "the value the stock game uses" (stock PC = 1) | S | preset-lane **decision**: flip to PC(1) for stock parity, or relabel rows "PS2 (port)" — do not leave the contradiction |
| 7 | P1 | **Heat haze / CCTV / underwater ripple / radial fog / seam remover / photo mode** | `ScreenFX.cpp:3953` HeatHazeFX, `:3025` CCTV, `:7408` UnderWaterRipple, `:5461` Fog, `:106,2138,2210` SeamRemover (default ON), photo block `:3046-3123` (`TriggerCameraFlash :3119`) (dev) | **PRESENT-UNTOUCHED** — never hooked; `baseline-parity-postfx.md` §1 marks them EXACT (vanilla runs). Photo mode + camera flash have **zero** references in `src/` | 0 | **regression guard**: any postfx overhaul must keep these rows EXACT (cite parity doc) |
| 8 | P1 | **Camera motion blur `CMBlur` (sniper zoom / underwater / cutscene)** | `Camera.cpp:16006` `RenderMotionBlur`, `:16014` `CMBlur::MotionBlurRender`, `:16283` `SetMotionBlur`; call `Main.cpp:3012` (dev) | **PRESENT-UNTOUCHED** (0 hits for `CMBlur`/`RenderMotionBlur` in `src/`). Our `DrawMotionBlur` already reconciles vanilla **SpeedFX** (`postfx_temporal.cpp:1046-1057`) but has no CMBlur-active check | S | verify sniper/underwater blur still visible **after** our postfx chain; optional reconcile receipt like the SpeedFX one |
| 9 | P1 | **Searchlights (heli + script)** | `Main.cpp:1969-1970,3648-3649` — `CHeli::RenderAllHeliSearchLights` + `CTheScripts::RenderAllSearchLights` (dev) | **PRESENT-UNTOUCHED** — 0 hits in `src/`; exposed to our render-state shields with no receipt | S | one **visual verify** capture (night, heli/searchlight mission) |
| 10 | P2 | **Vanilla water surface identity (2-layer textures, 3-wave sum, 0.577 colour path)** | `CWaterLevel::RenderWater` calls `Main.cpp:1928,3305` (dev) · full detail in `baseline-parity-postfx.md` rows 72-75 (`WaterLevel.cpp` refs) | **REPLACED** — default `waterParallaxEnable=1` runs our shader; vanilla layer textures/waves not sampled (parity DIFFERS ×4) | M-L (optional) | decision owed: parity restore vs replacement (parity doc §2 risk 2); water art lanes (`water-walkthrough-blocky`, `tiling-breakup-pier`) already partial — **do not re-lane**, fold into water owner |
| 11 | P2 | **Colour filter / radiosity / grain / SpeedFX / darkness filter / night-IR grain strengths** | — | **see `baseline-parity-postfx.md` §1** (EXACT 10 / EQUIVALENT 4 / DIFFERS 9) and `spec-match-audit.md` §1.3 | — | pointer only — matrix extended there, not here |
| 12 | P2 | **Eye-adapt precursor (`SCREEN_EXTRA_MULT` player-light brightness)** | `ScreenFX.cpp:301-303` caps/rate + `Render()` extraMultiplier block (dev) | **PRESENT-AND-ENHANCED** → our `LuminanceAdapt` (`postfx.cpp:1258-1408`) | — | **aces20 eye-adapt lane** (bounds/peak-hold unbuilt) — no duplication |
| 13 | P2 | **Wet roads (visual)** | `CWeather::WetRoads` + `ATOMIC_WET_ROAD_REFLECTION` `modelinfo/AtomicModelInfo.h:80-81` (dev) · physics consumers `Automobile.cpp:6510,11482-11544` | **PRESENT-AND-ENHANCED**: `buildingPipe.cpp:830` (c20.z wet), `vehiclePipe.cpp:4250-4258` (wetEnv clamp), `envmap.cpp:377,525` | 0 | none |
| 14 | P2 | **Multi-pass vehicle LOD + LOD/fade distances** | `GtaPlugins.cpp:94` `RenderVehicleCB_ControlRenderMultiPassLOD`, `:127-136` LOD dists (dev) | **PRESENT-AND-ENHANCED**: multipass distance ×1000 (`main.cpp:797-798`), visibility dot-product cull nops (`main.cpp:801-805`) | 0 | none (documented SkyGFX QoL) |
| 15 | P2 | **Corona reflections / sun reflection / point-light fog beams** | `Main.cpp:1913,3266,3394` (`CCoronas::RenderReflections/RenderSunReflection`) · gta-reversed `Coronas.cpp:363,455` @ 0x6FB630/0x6FBAA0 · `PointLights.cpp:353,775` `RenderFogEffect` gated by `CWeather::Foggyness` `:790` (dev) | **PRESENT-AND-ENHANCED**: shields `main.cpp:705-707`, `corona_window/coronaShield`, `coronaZtest` QoL (`main_config.cpp:2021`), `pointLightSpriteFix` `main.cpp:747-750` (0x700B6B); live `[CoronaBlend] 162/162` | 0 | none |
| 16 | P2 | **Rain streaks + rain-on-lens grain + plant wind** | `Main.cpp:3393` `CWeather::RenderRainStreaks` (dev) · gta-reversed `Weather.cpp:113` @ 0x72AF70 · rain grain `ScreenFX.cpp:1296-1298,2889-2907` · wind `pipes/PC_PlantsMgr.cpp:344-365`, `PC_GrassRenderer.cpp:383-384` (dev) | **PRESENT-UNTOUCHED**: rain grain call site hooked (`main.cpp:738`, `0x705078` → `Grain_PS2`, default dispatches vanilla); wind consumed by our grass/motion_fx | 0 | none (note: `motion_fx.cpp` documents a **dropped** noise-band lean — see §2) |
| 17 | P2 | **Radar / HUD / markers** | `CRadar::DrawRadarMask` 0x585700 / `DrawRadarMap` 0x586880 (exe) · UG `data/gridref.dat` | **PRESENT-AND-ENHANCED** (square radar + interior-map hooks, `radar_hooks.cpp:3-16,528`); **HUD PRESENT-UNTOUCHED**; race HUD additive (`race_hud.cpp`). No hud/widescreen config surface exists (`presets_vanilla.cpp:16-18`) | S optional | document only; HUD untouched by design |
| 18 | P2 | **Vehicle/ped env maps + specular maps** | `pipes/PC/CustomCarEnvMapPipeline.cpp:1240-1327` (materialSpecular/specPower), `:1983-2055` (`SetFxSpec*`), `GtaPlugins.cpp` vehicle CBs (dev) | **PRESENT-AND-ENHANCED**: `vehicle_env/vehicle_specular/envmap.cpp`, pipe hooks `vehiclePipe.cpp:5315-5386` | 0 | none |
| 19 | P3 | **Underwater boat-cam blur / cutscene blur modes** | `Camera.cpp:6030-6033,6385,12896` `SetMotionBlur` (dev) | **PRESENT-UNTOUCHED** (same CMBlur family as #8) | S | fold into #8 verify |
| 20 | P3 | **Grain strengths parity (night/IR)** | `ScreenFX.cpp:141-147,169-175` (PC 48/64, PS2 16/24) | **PRESENT-AND-ENHANCED**: `main_config.cpp:140-144` writes exactly those per `grainFilter` (PC=0x30/0x40, PS2=0x10/0x18) | 0 | none |

---

## 2. Stub inventory (no-op / scaffold code, file:line)

Vanilla-relevant first, internal backports second. (The 38 inert `Config` fields with menu
rows are enumerated in `spec-match-audit.md` §3.2 I6 — not repeated here.)

| Stub | file:line | What stands in for |
|---|---|---|
| **Shadow Map mode (M5)** | `src/render/shadows.cpp:62,105,218,240,263,278,295,296,308,309,479,506,838`; `shadows.h:219` | `shadowMode=3` directional shadow map — resolves to Contract at runtime |
| **GTA5 pipeline mode** | `src/render/gta5_mode.cpp:2`, `gta5_mode.h:6` | `PIPELINE_GTA5` — owns only the flag (not a vanilla SA feature; RAGE lanes) |
| **modeManager facade** | `src/core/modeManager.h:3-6` (no-op bodies in `debugmenu_ui.cpp:2127+`) | graphics mode profiles — inert |
| **GPU particles (W7-6)** | `src/render/particles_gpu.h:15,155`, `particles_gpu.cpp:13` | wake-particle GPU path — PHASE 1, no shader, no hook; `[Effects]` knobs inert (spec-match-audit I6) |
| **`SetLightsWithTimeOfDayColour` wrapper** | `src/core/main_lights.cpp:12-52` | declared, **never wired** (F5 ambient reset + mobile ×1.5 dead code; orig runs in exe) |
| **`motion_fx` noise-band lean** | `src/render/motion_fx.cpp` backport note (`BACKPORT DROPS`) | child lean applied at amp 1.0 — material-variation band dropped, documented |
| **`CarPipe::MakeQuadTexCoords(false)`** | `src/render/neo_env.cpp:25` `assert(0 && "not implemented")` | screen-quad coords path — unreachable today |
| **Debug infra backports** | `src/core/debugmenu_ui.cpp:12,14,33,2125,2195` | `debug_handl`/profiler/log helpers — internal, not vanilla features |
| Dead weight (pointers) | `dead-shader-resources.md` (4 dead `IDR_*`, 13 unembedded `.cso`, commented `IDR_SKINPBR` loader); `src/rw/defaultFuncs.cpp` (emptied) | cleanup already inventoried — do not re-audit |

---

## 3. Quick wins (≤5 — restore real behavior with small diffs)

1. **Lightning flash on PBR** — one storm capture on `pipeline=PBR` decides it; if the
   vanilla white ambient (`lights.c:95-103`) is clamped away by our ambient chain, either
   pass `CWeather__LightningFlash` through `pipeline_ambient` or flip
   `lightningIlluminatesWorld` default (`main_config.cpp:1874`, gate `buildingPipe.cpp:599`).
   One gate + one default. **Effort S.**
2. **Preset vision/grain stock-parity fix** — `presets_vanilla.cpp:61-64` and default row14
   (`presets_table.cpp:98+`, `infraredVision/nightVision=0`) select **PS2** variants while
   claiming stock values (stock PC = 1, cf. `main_config.cpp:1164` `grainFilter = 1 // PC`,
   `:3958-3960`). Flip to 1 **or** relabel the rows "PS2 (port)" — removes a shipped
   contradiction affecting mission night/IR vision. **Effort S** (preset/menu lane).
3. **Label the shadow "Map" row** — menu currently offers a mode that logs
   `resolved=2` (`shadows.cpp:218`). Append "(unimplemented → Contract)" to
   `s_shadowMode[3]` (`menu_settings.cpp:42`) until M5 lands. **Effort S** (menu lane).
4. **Never-hooked vanilla verify capture** — one session covering heli/script searchlights
   (`Main.cpp:1969-1970`), camera photo flash (`ScreenFX.cpp:3119`), and sniper/underwater
   `CMBlur` (`Camera.cpp:16006`) after our postfx chain: these three vanilla features have
   **zero** receipts and sit directly in our state-shield blast radius. **Effort S** (verify).
5. **Sun-glare default restore** — after black-mass P10 confirms the blob fix, flip
   `doglare` on row14 / fresh default (`presets_table.cpp` Maximum row; hook chain
   `main_hooks.cpp:592` → `main_lights.cpp:79` already correct). **Effort S** (config line)
   contingent on P10.

---

## 4. Already in flight — do not re-lane

| Lane | Report | State |
|---|---|---|
| Smog restore | `smog-restore.md` | **STATUS: fixed by `smog-restore.md`** — code complete, capture pending (**out of this lane by charter**) |
| Atmosphere unification (alt-timecyc removal, `Atmos_Resolve`) | `atmosphere-unification.md` | code complete |
| Distance fog | `distance-fog.md` / `fog-vanilla-match.md` | **STATUS: fixed by `fog-vanilla-match.md`** (hybrid curve; builds on `distance-fog.md`) — code complete |
| Cloud system unification (`cloudsEnable` master, style switch) | `cloud-system.md` | implemented |
| SSAO integration (lighting-aware AO) | `ssao-integration.md` | implemented |
| Eye-adapt bounds / exposure baseline | `aces20-official-alignment.md` §12-13 | in unbuilt batch |
| Lights pin (`pDirect` gameplay pin + frame-start writer) | `light-fmult-pin.md`, `spec-match-audit.md` I1/I5 | unbuilt batch |
| Lights uniformity (lens/cone/corona) | `lights-uniformity.md` | shipped |
| Vehicle sun glare root cause | `black-mass-light-projection.md` P10 | open — gates quick win #5 |
| Vehicle cabin darkness / night glass | `vehicle-cabin-dark.md` | unbuilt batch |
| Blood decals probe | `spec-match-audit.md` I7 / `asi-interaction-audit.md` §4.2 | open (P1) |
| Water art passes | `water-walkthrough-blocky.md`, `tiling-breakup-pier.md` | partial — owns table row #10 |
| Yellow / drab foliage (PostGrade per-channel crush) | `yellow-foliage-drab.md` | **STATUS: fixed by `yellow-foliage-drab.md`** (hue-preserving luma PostGrade; companion `saturation-parity.md`) — code landed |

---

## 5. Explicitly out of scope

- **Smog** — other lane (`smog-restore.md`), by charter.
- **GTA5 pipeline / modeManager / RAGE backports** — not vanilla GTA SA features.
- **Race R01–R28 / world W01–W13 / MCLA** — our additions, nothing vanilla to restore.
- **Non-rendering vanilla systems** (audio, ped AI/animation, physics, frontend menus,
  saves, SCM script behavior) — game exe owns them untouched; not surveyed.
- **Vanilla-shipped-dormant effects**: `RainDropFilter` (call commented out even in the dev
  source, `ScreenFX.cpp:2904`), `WaveFilter` (`m_bWaveFilter=false :159`, no UG script
  callers found), `SmokeyFilter` (`:269` default false, console-only), `HighlightGlow`
  (`:124` default false), `RenderTwister` (commented out pre-release `Main.cpp:3291`) —
  vanilla itself ships these off/dead; restoring them would not match the shipped game.
- **PS2/Xbox-only `CPostEffects` machinery** (`InitDMAPkt`, `SetScreenOffset`, DMA packets)
  — console-only paths, not in the PC exe.
- **Postfx parity rows** already owned by `baseline-parity-postfx.md` (colour filter,
  radiosity, grain, SpeedFX, darkness filter, water shading) — referenced, not re-derived.

---

Footer: `Fix type: analysis (vanilla feature-gap survey) | Duration: ≈55 min | Files: n/a (read-only)`
