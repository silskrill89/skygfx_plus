# Spec-match audit + integration fixes (lane: specification-match audit → prioritized integration-bug fixes)

Date: 2026-12-31. Read-only inputs: deployed ASI `E:\games\gtasa_skygfx_plus\skygfx.asi`
(2,830,848 B, mtime 2026-12-28 02:17:40 UTC), live log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
(3.69 MB, session 2026-12-31 18:45:22 pid 16344, ends in an external `[HANG]` inside
`BulletWorks.asi`), repo tree, `docs/reports/*`, `docs/INDEX.md`, `docs/MASTER-TODO.md`,
`docs/ini_map.md`, `src/` source. No INI / `E:\games` writes, no build, no taskkill.
Code edits: 2 files (below). `cl /Zs` exit 0 on the edited TU.

---

## 0. Answer first

| Question | Answer |
|---|---|
| How much of the spec is **in the deployed ASI**? | **~78 %** of the LA-1992 remaster feature surface is coded and in the Dec-28 02:17 build; **~13 %** is coded + `cl /Zs`-validated but **unbuilt** (7 src files + 1 shader header edited 2026-12-31); **~6 %** is broken in the deployed build with the fix already in the unbuilt batch; **~3 %** is missing/stubbed (GTA5 mode stub, `modeManager` stub, shadow "Map" mode, inert knobs). |
| Worst live defects in the deployed build today | (1) **Exposure pinned at the 0.150 floor** — `[EyeAdapt] ease exp=0.150 tgt=0.150` + `[Tonemap] VAL exp=0.150` on every sample of the 18:45 run (root: `kGtaTunedBaseExposure 0.30`, fixed to `0.52` in source); (2) **cabin near-black** — 64× `[VehBlack] … base=0.000`; (3) **blood decals near-black** — `[DecalState]` stage-0 shapes still `4/4` (103) and `3/3` (65); (4) **camera-turn brightness jump** — `[PipeLights] col0` has no `pin=` field in this build (pin unbuilt). |
| What did this lane fix? | `src/core/weather_dir.cpp` — the frame-start `pDirect` writer now writes **the same canonical value the new gameplay pin enforces** (0.5 × Dir column when `Lights_DirPinMode()==2`), closing the last two-state hole of `light-fmult-pin.md` §6 (the two lanes' changes each passed alone but disagreed together). Plus a stale contract comment in `src/skygfx.h`. |
| Biggest *structural* gap found | **38 `Config` fields (of 340) have zero consumer outside `main_config.cpp`/menu** — 36 of them are exposed as settings-menu controls (`effectsEnable`/`fireFx*`/`smokeFx*`/`emberFx*`, `shadowFilterQuality`/`shadowBlendMode`/`shadowDecalPass`/`shadowStatic`, `sss*`, `hair*`, `skinSpecular*`, `vegetation*`, `waterReflectionFarClip`, `iv*`). Users toggle them and nothing happens → UI overstates spec match. |

---

## 1. Coverage matrix (feature → status → evidence)

Status legend: **SHIPPED** = in the deployed 2,830,848 B ASI (mtime 2026-12-28 02:17) ·
**UNBUILT** = validated in source (`cl /Zs` exit 0 / shader `--check-shaders` 113/0) but the
file's mtime is after 2026-12-28 02:17 (`find src shaders -newermt "2026-12-28 02:18"` =
exactly `main_lights.cpp`, `menu_settings.cpp`, `pipeline_lights.cpp`,
`postfx_colourfilter_modern.cpp`, `vehiclePipe.cpp`, `vehicle_glass.cpp`,
`shaders/include/Tonemap.hlsli`) · **BROKEN** = live log proves it wrong in the deployed build ·
**MISSING** = no code / stub only · **EXTERNAL** = depends on game/INI/other ASI, not code.

### 1.1 Pipelines & rendering

| Feature | Status | Evidence |
|---|---|---|
| PBR building pipeline (`buildingPipe=BUILDING_PBR`) | SHIPPED | `docs/reports/fixB-yellow-dayclip.md` (12-27, in build); `buildingPipe.cpp` mtime 12-28 01:37 |
| PBR vehicle pipeline (Modern/PBR, clearcoat/env) | SHIPPED | `docs/reports/fixA-vehicle-pipeline.md` (veh_shaders.cpp 12-27 21:58, vehicle_glass.cpp 12-27 pre-cabin edit) |
| PS2 / Xbox / GTAIV / Mobile pipelines | SHIPPED | `main_config.cpp:1265-1275` pipeline map; 5 presets in `menu_core` |
| GTA5 pipeline (`gta5Mode`) | MISSING (stub) | `src/render/gta5_mode.cpp:2` "STUB implementation"; `gta5_mode.h:6` |
| Reflections on all vehicles (paint-as-glass veto, `model=0` fix) | SHIPPED | fixA §1/§3 (`vehNameIsPaintTexture`, `vehModelIndexFromEntity`) |
| Yellow foliage/day-clip (headroom blend + all-mesh day cap) | SHIPPED | fixB §2 (`buildingPBRVS.hlsl` 12-27 21:38, `buildingPipe.cpp` 12-28 01:37) |
| `pipe=sphere` `[BldBlack] vsLum` receipt mirrors the day cap | MISSING (diagnostic) | fixB §5.1: `bld_receipts.cpp:1261` uses raw `surfaceProps.ambient`; needs `BldReceiptArgs` field → `buildingPipe.cpp` (owned) |
| Lights uniform — rear-lens side from geometry, cone f clamp | SHIPPED | `lights-uniformity.md` §4 (vehicle_glass 12-27, coronaShield 12-27 23:44) |
| Vehicle cabin darkness (cabin predicate, 3 consumers) | **UNBUILT** | `vehicle-cabin-dark.md` §3; `vehicle_glass.cpp` 12-31 09:17, `vehiclePipe.cpp` 12-31 09:18; live log still `[VehBlack] base=0.000` ×64, `[VehGlass2] glass=1 … opacity=0.13/0.19` |
| Night glass brightness (cabin/texture alpha policy) | UNBUILT | same as above (the `vehNameIsCabin` route + `blendOn=0` + tint arm) |
| Shadows — Off/Legacy/Contract | SHIPPED | `shadowMode` consumers present; `shadowContract.cpp` mtime 12-26 23:20 |
| Shadows — "Map" mode (`shadowMode=3`) | MISSING | `src/render/shadows.cpp:209,240,295,479` `TODO(hook) M3/M5` |
| `shadowFilterQuality` / `shadowBlendMode` / `shadowDecalPass` / `shadowStatic` | MISSING (inert knobs) | parsed+saved+menu rows, **0 consumers** (see §3.2) |
| `[Effects]` stack (`effectsEnable`, `fireFx*`, `smokeFx*`, `emberFx*`) | MISSING (inert knobs) | 0 consumers; `particles_gpu.h:15,155` BACKPORT-TODO |
| SSS / hair / skin enhancement keys | MISSING (inert knobs) | 0 consumers (`sssIntensity`, `hairSSSStrength`, `skinSpecularPower`, `vegetationSSSStrength`) |
| World asset packs (MCLA W01–W13) / Race R01–R28 | SHIPPED | `docs/MASTER-TODO.md` folds; `race_*.cpp` wired |

### 1.2 Grading / tonemap / exposure

| Feature | Status | Evidence |
|---|---|---|
| ACES tonemap chain (operators 0–5, TonemapLUT) | SHIPPED | `[Tonemap] VAL exp=… ct=1.11 curve=0.37` live; `TonemapLUT.hlsl` 12-27 22:38 |
| ACES 2.0 official preset alignment (`ACES20_OFFICIAL_SDR`) | SHIPPED (ships OFF) | aces20 §2.2 |
| ACEScc operator 6 + loader clamp 0..6 | SHIPPED | `main_config.cpp:2752` `clampInt(…, 0, 6)`; menu `s_tonemapOps[6]="ACEScc"` |
| Menu note text for ACEScc ("reverts after restart until clamp widened") | BROKEN (stale note) | `menu_settings.cpp:779-780` still claims the 0..5 clamp (owned file → proposal P2) |
| Exposure baseline (`kGtaTunedBaseExposure 0.30 → 0.52`) | **UNBUILT** (fixes a BROKEN live state) | aces20 §12.2 #1 `postfx_colourfilter_modern.cpp:193`; live `[EyeAdapt] exp=0.150 tgt=0.150 sm=0.150` + `[Tonemap] VAL … exp=0.150` |
| Eye-adapt bounds (dt cap 0.10 s, 0.60–1.60× band, [0.15, 8.0]) | UNBUILT | aces20 §12.2 #2 (`:1081-1147`) |
| Peak-hold + asymmetric sceneLuma slew (camera-turn) | UNBUILT | aces20 §13.2 (`:578-613`, `:1091-1205`) |
| Gameplay `pDirect` colour pin (`glpGameplayPin`, `[DirPin]`) | UNBUILT | `light-fmult-pin.md` §3 (`main_lights.cpp:1023-1054`); live log `[PipeLights] … anyNaN=0 anyZero=0` with **no `pin=` field** |
| Frame-start `pDirect` write consistent with the pin | **FIXED HERE** (in the same unbuilt batch) | `src/core/weather_dir.cpp:61-75` (this lane) |
| Night look (accepted-night baseline, blackLift 0.015) | EXTERNAL (INI) | `grading-tonemap-finish.md` §1 (INI not edited) |
| `tonemapOperator` comment contract in `skygfx.h` | **FIXED HERE** | `src/skygfx.h:936` (was `… 5=GT7`) |

### 1.3 PostFX / features

| Feature | Status | Evidence |
|---|---|---|
| Colour filter `COLORFILTER_MODERN(8)` | SHIPPED | `postfx_colourfilter_modern.cpp` (pre-12-31 edits) |
| Radiosity: composite repair shipped, live OK | SHIPPED | live log: 0× `composite RT bind failed` (compare `grading-tonemap-finish.md` §1 P0); `[RadOut] path=PS int=35 lim=143 fpass=2 rpass=4 iter=4` |
| Radiosity 4→2 render passes | EXTERNAL (INI `radiosityRenderPasses`) | live `rpass=4`; `main_config.cpp:1954` default 1; INI writes forbidden here |
| SSAO / SMAA / bloom / grain / CA / god rays / height fog | SHIPPED | live `[PostFX]`, `[SMAA]`, `[EyeAdapt]` receipts |
| Dead embedded shaders (4 `IDR_*`, borderline `IDR_SKINPBR`) | SHIPPED (dead weight) | `dead-shader-resources.md` §A — re-verified today: 0 `src/` refs each |
| 13 unembedded `.cso` | SHIPPED (wasted build) | `dead-shader-resources.md` §B |
| `IDR_GRASSPS` / `IDR_NEOVEHICLEONEVS` raw `FindResource` | SHIPPED | `dead-shader-resources.md` §D |

### 1.4 Lighting / decals / misc

| Feature | Status | Evidence |
|---|---|---|
| Cutscene light pin (`CutsceneLight_Enforce`) | SHIPPED | `main_lights.cpp`; live `[CutsceneLight*]` receipts in earlier logs |
| `legacyFaithful` master switch | SHIPPED | `main_config.cpp:1131 applyLegacyFaithfulOverrides` |
| Lights uniformity sweep (corona/glow/cone/lens) | SHIPPED (lens side from geometry + cone f clamp) | `lights-uniformity.md` §4; live `[CoronaBlend]` 162/162 `src=2 dst=2`, `[CoronaDepthExit]` all OK |
| Decal stage-0 state at `decal_static`/`decal_stored` | **BROKEN** (open) | live log: `[DecalState] … s0cop=4 s0aop=4 ca=2\|0 aa=2\|0 tf=0xFFFFFFFF … (pre-fix inherited)` ×103 and `s0cop=3 s0aop=3` ×65; healthy baseline is `2/3` (`asi-interaction-audit.md` §4.2) |
| Decal stage-0 re-pin (vanilla) | MISSING (held-back lever) | `asi-interaction-audit.md` §4.2.3 — needs a post-bind probe first |
| Credits-text finding | EXTERNAL (no capture) | `asi-interaction-audit.md` §4.3: zero `credits`+decal references in docs; needs a fresh capture |
| Cutscene-dark evidence channel | MISSING (no capture/receipt) | no cutscene session in today's log (`[SysDump] cutscene=0`); needs a captured cutscene run |
| ImGui Save / INI reload | SHIPPED | `imgui-save-button.md`; save↔load key sets equal (audit §3.1) |
| `modeManager.h` | MISSING (inert stub) | `src/core/modeManager.h:3` BACKPORT-TODO |
| Third-party ASIs (BulletWorks, Renewed120, HeatDistortion …) | EXTERNAL | `asi-interaction-audit.md` §1–§4; today's log ends in a `[HANG]` whose top frames are `BulletWorks.asi+0x12083/0x1338B` |
| DoD capture set (visual verification) | EXTERNAL | needs a session after the next build |

---

## 2. % match per subsystem (weighted by user-facing spec clause)

| Subsystem | Match | Basis |
|---|---:|---|
| Pipelines (PBR/PS2/Xbox/GTAIV) | **95 %** | 4/4 shipped; GTA5 mode stub only (out of the LA-1992 spec) |
| Vehicle rendering (reflections, lenses, cabin) | **80 %** | reflections all-vehicle + lights uniformity shipped; cabin/night-glass fix unbuilt |
| Building / foliage (no yellow, headroom) | **90 %** | fixB shipped; `pipe=sphere` receipt mismatch and 1 dead knob (`bldSplatTerrainOnly` INI) remain |
| Grading / tonemap / exposure | **70 %** | ACES chain shipped; baseline 0.52 + eye-adapt bounds + peak-hold + pDirect pin all **unbuilt** → live build still floor-pinned |
| Lighting consistency (world/peds/vehicles) | **75 %** | cutscene pin shipped; gameplay pin unbuilt; world frame-start writer fixed here |
| PostFX/effects surface | **65 %** | SSAO/SMAA/bloom/etc. shipped; `[Effects]`/SSS/hair/skin/shadow-quality knobs inert |
| Decals | **45 %** | DecalFix blend/z shipped; stage-0 polluted (4/4 · 3/3), re-pin missing, credits-text unknown |
| Menu / persistence | **85 %** | Save/Reload shipped, save↔load complete; 36 menu controls over inert fields; 4 user-facing levers have no row (`grassInstancing`, `legacyFaithful`, `reflectionMode`, `tagsBuildingPipe`) |
| Race / World (R01–R28, W01–W13) | **80 %** | wired per MASTER-TODO; R27 blockers external |
| **Overall (deployed build)** | **~78 %** | next build (7 src + 1 header) lifts grading to ~90 % and vehicles to ~90 % → **~86 %** |

---

## 3. Integration view — where systems disagree

### 3.1 Cross-system wiring defects (found by this audit)

| # | Defect | Systems that conflict | Status |
|---|---|---|---|
| I1 | **Frame-start `pDirect` write vs gameplay pin.** `light-fmult-pin` (`main_lights.cpp:1023-1054`) pins `pDirect->color := 0.5 × DirectionalLightColourForFrame` at the two per-entity choke points, but `Weather_SyncDirectionalLight` (`weather_dir.cpp:52-57`) still wrote the **full 1.0×** Dir column every frame in gameplay. Draws between `Weather_Update` and the first render pass (`app_game.cpp:142-143` clouds/moving things) sample the 1.0× state → the frame-start half of the two-state jump survives the pin. | light-fmult-pin (unbuilt) × weather_dir (shipped) | **FIXED** `weather_dir.cpp:61-75`: when `Lights_DirPinMode()==2`, write `0.5 × DirectionalLightColourForFrame` (same compare-before-write path); cutscene gate and `legacyFaithful` keep the byte-identical old value. `SetLightsWithTimeOfDayColour` wrapper in `main_lights.cpp:21-52` is **not wired** (comment `:12-20`), so this was the last second writer. |
| I2 | **`tonemapOperator`/ACEScc persistence claim vs loader.** aces20 §3.3/§10 said operator 6 reverts after restart until the loader clamp is widened; the clamp was already widened (`main_config.cpp:2752` 0..6) but the settings note row still tells the user it reverts, and `skygfx.h:936` still documents `0..5`. | aces20 × main_config × menu_settings | contract comment **FIXED** (`skygfx.h:936`); stale note row is in owned `menu_settings.cpp:779-780` → backlog P2. |
| I3 | **`bldLegacyReceipt` (`pipe=sphere`) still mirrors the raw material ambient** while the PBR path mirrors the day-capped `bldEffAmb` (fixB §2.3). The sphere receipt therefore keeps printing `vsLum … 1.0000` for `lamppost`/`trafficlight_64`, i.e. the log says the yellow bug is alive when it is not. | fixB (buildingPipe.cpp, shipped) × bld_receipts.cpp (shipped) | backlog P2 — needs a field on `BldReceiptArgs` (header `bld_receipts.h`) filled in owned `buildingPipe.cpp:4941+` |
| I4 | **Glass predicate source-of-truth split.** `VehShaders_IsGlassTexture()` (`veh_shaders.cpp:565-593`, allowed file) still answers **true** for cabin textures at `matA 32/48` (alpha fallback); the cabin veto was added only in the consumer `vehClassifyMesh` (`vehicle_glass.cpp:723-742`, unbuilt). Today both paths end in the same classification site (grep: `VehShaders_IsGlassTexture` has exactly one caller) so behaviour is right — but the next consumer of the predicate (texdb, lens, a future pipe) would re-admit cabins. | fixA (one-predicate rule) × vehicle-cabin-dark (consumer-side veto) | backlog P1 — move `vehNameIsCabin` veto into `VehShaders_IsGlassTexture` **and** keep the classifier's pre-ghost-guard arm (else `alpha 0/16` cabins re-enter the demoted-FADED blend arm). Not done here: touching the predicate without re-running the cabin receipts risks re-opening the 23:12 capture. |
| I5 | **Pin mode is stamped lazily.** `s_glpMode` becomes `2` only inside `glpGameplayPin` (first choke point). For one frame after a cutscene (`s_glpMode==1`) the weather_dir write stays at 1.0× until the first gameplay entity draw. Self-correcting, one frame, bounded. | main_lights × weather_dir | documented; owner `main_lights.cpp` (not edited) |
| I6 | **Dead knob surface** — 38 `Config` fields parsed + saved (+ 36 with a UI row) and **zero consumers** outside `main_config.cpp`/menu: `effectsEnable, emberFxEnable, fireFxEnable, fireFxHalfRes, fireFxMaxPuffs, fireFxTier, smokeFxEnable, shadowFilterQuality, shadowBlendMode, shadowDecalPass, shadowStatic, sssIntensity, sssVegIntensity, sssSkinIntensity, sssClothIntensity, sssPostProcessThreshold, skinWrapFactor, skinSpecularPower, skinSpecularStrength, hairAnisotropicPower, hairAnisotropicStrength, hairSSSStrength, vegetationAmbientBoost, vegetationSSSStrength, waterReflectionFarClip, raceProgress, ivBuilding, ivVehicle, ivColorFilter, ivWater, ivTone, ivShadows, ivPeds, ivWeather, ivSaturation, ivCurves, normalBufferOffset, normalBufferScale` (the last two + `sssPostProcessThreshold` are documented retired; `ivSaturation`/`ivCurves` are already labelled `[dead]` in the menu; `iv*` are legacy `[GTAIV]` keys per `skygfx.h:999`). | menu/settings × every render TU | backlog P1 (decision: hide, or label `[inert]` like `[dead]`, or wire the ones with real render paths) |
| I7 | **Decal `[DecalState]` only samples stage-0 at pass entry**, before the pass binds `bloodpool_64`; whether RW re-derives stage-0 on the texture bind is unmeasured, so the re-pin cannot be decided from receipts. | shadowContract × RW texture-set worker × BulletWorks | backlog P1 (needs post-bind probe; see P1-3) |
| I8 | **External ASI `BulletWorks.asi`** is the only third-party ASI drawing world decals during gameplay with its own blend/stage-0 handling and is the top polluter suspect for I7 (asi-interaction-audit §4.3). Today's live log ends with a `[HANG] … top=BulletWorks.asi+0x12083,BulletWorks.asi+0x1338B,earshot_reminid.asi+…` (health 15 266 ms, no heartbeat). | external | EXTERNAL — A/B with BulletWorks disabled is the deciding experiment (no `E:\games` writes in this lane) |

### 3.2 Audit checks that came back **clean** (no defect)

| Check | Result |
|---|---|
| Save↔load INI key coverage (`saveConfigTo` 3470-4051 vs `readIniFile` 1222-3294) | **save 353 keys, load 359** → `SAVED-NOT-READ = 0`; `READ-NOT-SAVED = 6` (`ivMode`, `normalBufferOffset`, `normalBufferScale`, `ps2grassFiles`, `stochastic`, `uiPreset`) — all documented aliases/retired/read-only. No lost user setting on Save/Reload. |
| `tonemapOperator` clamp | `main_config.cpp:2752` = `clampInt(…, 0, 6)` ✔ (aces20 §10 item 1 already closed) |
| Dead `IDR_*` still dead (4) / `IDR_SKINPBR` 1 ref | re-verified: 0 / 0 / 0 / 0 refs; `IDR_SKINPBR` 1 ref (commented loader) |
| `modeManager` | `src/core/modeManager.h:3` BACKPORT-TODO still true |
| Radiosity composite | 0 occurrences of `composite RT bind failed` in today's 3.69 MB log (the Dec-27 P0 is gone in the deployed build) |

---

## 4. Fixes landed (this lane)

| # | File:line | What | Validation |
|---|---|---|---|
| 1 | `src/core/weather_dir.cpp:61-75` | `Weather_SyncDirectionalLight`: when `!clsGate && Lights_DirPinMode()==2`, the frame-start write uses `0.5 × DirectionalLightColourForFrame` (alpha preserved from the Dir struct); compare-before-write kept; comment block documents the one-law rule. Cutscene gate / `legacyFaithful` (mode 0) → value byte-identical to before (`gameplayPin` false → `dirWrite == DirectionalLightColourForFrame`). | `cl /Zs` (VS2022 x86, project include set) → **WEATHERDIR_EXIT=0** (only pre-existing `C4005 _CRT_SECURE_NO_WARNINGS`) |
| 2 | `src/skygfx.h:936` | `tonemapOperator` contract comment: `0=filmic .. 5=GT7` → full operator list `0..6` incl. `6=ACEScc` + pointer to the loader clamp line. | same TU compile (`weather_dir.cpp` includes `skygfx.h`) → exit 0 |

Expected receipts after the next build:
- `[PipeLights] … col0=(≈0.500,0.500,0.500) anyNaN=0 anyZero=0 pin=2` — **stable** through the dusk window (the 1.000 state is gone from frame start too, not only from the choke points);
- `[DirPin] pin=1 mode=gameplay col=(…) pins=… corr=…` — `corr` still > 0 (per-entity `fMult` writes are still absorbed) and the weather_dir write no longer needs a correction on the next frame;
- `[EyeAdapt] ease … base=0.449 sExp=0.551 … exp≈0.223 tgt≈0.223 clamp=0` (aces20 §12.3) — no more `exp=0.150` floor pin.

---

## 5. Backlog (prioritized) — owner-file suggestions

### P0 — build-blocking / already-fixed-in-source (ship the batch)
1. **Build + deploy the 7-file unbuilt batch** (owner: build lane): `postfx_colourfilter_modern.cpp` (baseline 0.52 + eye-adapt bounds + peak-hold/slew), `main_lights.cpp` (gameplay pDirect pin), `pipeline_lights.cpp` (`pin=` field), `menu_settings.cpp`, `vehicle_glass.cpp` + `vehiclePipe.cpp` (cabin), `shaders/include/Tonemap.hlsli`, plus `weather_dir.cpp` + `skygfx.h` (this lane). Without it the deployed build stays at the 0.150 floor pin (live evidence above).

### P1 — integration defects
1. **Decal stage-0 re-pin** (owner: shadow-lane / `src/render/shadowContract.cpp`): add a throttled post-bind/post-draw stage-0 + `TFACTOR` probe at `0x708300` / `0x70A960` (e.g. hook the per-batch texture bind or read back at the next `RwIm3DRenderIndexedPrimitive`); then, only if draw-time state is polluted, add a `kDecalWant`-style stage-0 re-pin (`SELECTARG1`/`MODULATE` tex×diffuse for A8, stage1+ DISABLE, TFACTOR white). Evidence first: today's `4/4` (103) + `3/3` (65) confirms entry pollution but not draw-time.
2. **BulletWorks A/B** (owner: external/config): disable `BulletWorks.asi` (it also produces today's `[HANG]` top frame) and re-count `[DecalState]` shapes; if `4/4`→`2/3` the polluter is external and no skygfx re-pin is needed.
3. **Inert knob policy** (owner: menu lane + render owners): either label the 36 inert fields `[inert]` in `menu_settings.cpp` (same idiom already used for `ivSaturation`/`ivCurves` `[dead]`), or hide them, or wire the ones with a real path (`shadowFilterQuality`, `shadowBlendMode`, `shadowDecalPass`, `shadowStatic`, `waterReflectionFarClip`, `effectsEnable`). One decision per defect class, not per key.
4. **Cabin predicate source of truth** (owner: vehicle lane): fold `vehNameIsCabin` into `VehShaders_IsGlassTexture` (`src/extras/veh_shaders.cpp:565`) keeping the classifier's pre-ghost-guard arm, so the predicate and its consumer cannot drift (I4).
5. **Night-glass brightness** (owner: vehicle lane): after the cabin batch lands, re-measure `[VehBlack] base=` at night — the remaining delta is the near-black `matCol` tint (`vehiclePipe.cpp:3753-3768` `pow(color,2.2)`) which the cabin lane deliberately left as-is.

### P2 — hygiene / diagnostics
1. `bld_receipts.cpp:1261` + `bld_receipts.h` (`BldReceiptArgs` field `effAmbScale`) + `buildingPipe.cpp:4941+` fill → sphere receipt mirrors the day cap (I3).
2. `menu_settings.cpp:779-780` stale ACEScc note row (says it reverts after restart; clamp is already 0..6) + `menu_core.cpp:125` stale `grassInstancing` defaults entry (menu lane).
3. Dead resources: delete the 4 `IDR_*` RCDATA rows (`resources/resource.h`, `resources/Resource.rc`) and the 13 unembedded entries from the FXC list (`tools/fast_build.py` multi-entry/FXC list), or annotate `// DEAD:` (build lane).
4. `modeManager.h` stub + `gta5_mode.cpp` stub: either keep documented as stubs (AGENTS.md already lists `modeManager`) or delete `modeManager.h` (0 consumers).
5. 4 user-facing levers with no menu row (`grassInstancing`, `legacyFaithful`, `reflectionMode`, `tagsBuildingPipe`) — decide UI affinity or document as INI-only (menu lane; `legacyFaithful` is the master parity switch and is currently unreachable from the UI).
6. `weather_dir.cpp` pin-mode one-frame edge after cutscene (I5) — stamp `s_glpMode` at `CutsceneLight_FrameBegin` (owner `main_lights.cpp`).

---

## 6. Validation

| Check | Command | Result |
|---|---|---|
| `cl /Zs` `src/core/weather_dir.cpp` (includes `src/skygfx.h`) | `%TEMP%\opencode\zs_weather_dir.bat` (VS2022 x86, project include set, `%TEMP%\opencode\zs_dirpin.bat` derived) | **WEATHERDIR_EXIT=0** (only pre-existing `C4005`) |
| Shaders | not run — no HLSL edited | n/a |
| Build / deploy / taskkill / INI / `E:\games` writes | — | **not run** (forbidden this lane) |

Footer: `Fix type: spec-match audit + integration fixes | Duration: ~70 min | Files: docs/reports/spec-match-audit.md, src/core/weather_dir.cpp (frame-start pDirect write obeys the gameplay pin :61-75), src/skygfx.h (tonemapOperator contract comment :936)`
