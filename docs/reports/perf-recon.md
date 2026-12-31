# Perf recon — current preset → 120 fps (read-only)

**Scope:** `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (session 2026-12-27 23:55:17 → 2026-12-28 00:01:07, clean `[PROBE] TERM code=0`), `E:\games\gtasa_skygfx_plus\skygfx.ini`, working-tree source. **No source/shader/INI edits, no build, no process touched.** The only file written is this report.

**Runtime:** deployed `skygfx.asi` mtime **2026-12-27 04:58** (2,805,760 B) — contains the full Dec-26/27 perf wave-1 + wave-2 set (env cadence, quarter-depth batch, sampler caches, radiosity ping-pong, SMAA/UFB, state-sync slimming, shader early-outs, reset latch, fps-stall fix). **DXVK v3.0.2** active (`gta_sa_d3d9.log`, mtime 23:55), Vulkan D3D9 translation, 1920×1080 fullscreen, GTX 1070. `profilerEnable=0` → **0 `PERF [` lines in the log** (no per-pass ms available); `diagLevel=1`; `postfxDumpDebug=0`.

**Log provenance:** the analysed session log was rotated at 00:26:54 (game relaunched) and is archived as **`E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-28_002654.log`** (2,623,614 B) — all numbers below come from that archive. A **new session has been running since 00:26:54** (live `skygfx_dbg.log`); it was not analysed and no process was touched.

**Third-party mods in the process:** `Renewed120.asi` is installed and active (`Renewed120.log`: `VSync: off`, **`logic/render split active: LogicHz=30`**, interpolation hooks, per-frame car shadow/camera patches) — it is the AV-storm stall source identified in `perf-fps-stall-fix.md`; **0 `[VEH]`/AV lines this session**, so it did not stall this run, but its 30 Hz logic/render split is an external frame-pacing variable to hold constant across A/B runs. CLEO is present too (`cleo.log`).

---

## 0. Verdict (TL;DR)

1. **Baseline: 27.2 fps average, 21.0 fps median** over 9155 frames / 336.9 s. 76 % of the sampled 1-second windows are below 30 fps (10–20 fps = 44 % of windows). Target is 8.33 ms/frame — the run is at **~37 ms median, ~48 ms in the open world**.
2. **The cost splits into two measured terms:**
   - **Fixed floor ≈ 9–10 ms/frame** — the interior/light phase of the *same session with the identical PostFX chain on* (RadOut/SSAO/SMAA receipts present) runs **median 106.7 fps (9.4 ms)**. So PostFX + a trivial scene ≈ 9–10 ms. That alone is above the 120 fps budget.
   - **World/scene delta ≈ +37 ms** — going exterior drops to **median 20.6 fps (48 ms)** with PostFX unchanged. This is the dominant term and it is **unmeasured** (profiler off).
3. **No render stalls — the long gaps are pauses (verified):** 33 log gaps ≥0.5 s; of those, only 4 are ≥1.5 s (1.6 / 6.8 / 4.3 / **13.6 s**) and all four are **pause/menu**, not hitches — each is bracketed by a `[SMAA] SKIP: paused/menu (cutscene=0)` receipt (5 in the session: 23:56:50, 23:57:29, 23:57:45, 23:58:54, 00:01:05) with the game clock nearly frozen across the 13.6 s one (21:45:22 → 21:46:00) and `MemPress`/`SysDump` (periodic ~1.5–3 s) silent with it. **Excluding those 4 intervals the baseline is unchanged: mean 29.4, median 21.0, p10 16.0, p90 53.4, min 3.9, max 118.5 fps.** `0 [VEH]`/AV lines, 0 minidump markers → the `Renewed120.asi` AV-storm stall class from `perf-fps-stall-fix.md` did not fire. Heavy-phase frame times are otherwise *uniform* (1 s windows 15.9–38 fps, no sawtooth) → sustained cost, not periodic stalls.
4. **Everything in `perf-120fps-plan.md` Phase 1 is already shipped and verified in this log** (§3 "already done"). Remaining levers are new: radiosity *fill* (work buffer is still 2048²), PostFX pass fusion, env cadence vs low fps, scene-side GPU cost that nobody has measured yet.
5. **Honest arithmetic for 120 fps:** you need *both* PostFX ≈ 9 ms → ≤4 ms *and* scene ≈ 37 ms → ≤4 ms. No single toggle gets there. Order: **(a)** one 60 s profiler/A-B run to split scene CPU vs GPU, **(b)** the config wins in §4 (~2–4 ms, minutes, no rebuild), **(c)** the code items in §5.
6. **Caveat:** the plan notes a **100 Hz display**; DXVK reports `1920x1080@0`. Even at 8.33 ms you will not *see* 120 without a 120 Hz mode + vsync off. Verify before acceptance.

---

## 1. Measured FPS baseline

Source: `[PostFX-REPORT] frame=` deltas (1 Hz receipts, 308 of them), consecutive-window method.

| Window | n | mean | median | p10 | p90 | min | max |
|---|---:|---:|---:|---:|---:|---:|---:|
| Whole session (336.9 s, 9155 frames) | 307 | 29.1 | **21.0** | 15.9 | 53.4 | 0.6 | 118.5 |
| Interior/light phase 23:55:31–49 (`area=3 int=1`, then 1 s exterior) | 20 | 97.1 | **106.7** | — | — | 0.6 | 118.5 |
| Open-world phase 23:55:53 → end (`area=0 int=0`) | 283 | 23.9 | **20.6** | 15.9 | 38.1 | 1.3 | 67.8 |

Distribution of 1 s windows (fps → count): `0–10: 5`, `10–20: 134`, `20–30: 98`, `30–40: 24`, `40–50: 12`, `50–60: 10`, `60–80: 4`, `80–90: 4`, `90–100: 2`, `100–110: 10`, `110+: 4`.

Key read-outs:

- **Pause-excluded baseline** (dt ≤1.5 s intervals only, n=303): mean **29.4**, median **21.0**, p10 16.0, p90 53.4, min **3.9**, max 118.5 fps — identical to the raw numbers, so pauses do not skew the ranking.
- **The PostFX chain runs in both phases** — `[RadOut] path=PS … rpass=4 iter=4 work=2048x2048` fires at 23:55:27/37/47 (inside the 100 fps phase), `DrawSSAO_Overhaul completed`, `SMAA-DIAG Pass0..3`, `Bloom enable`, `MBOut`, `UpdateFrontBuffer` all present in both windows. ⇒ **100 fps × the full chain ⇒ floor ≈ 10 ms.**
- **Env/world side switches on only outdoors:** window A (1012 frames) has **0** `[EnvCube]`, `[NeoRender]`, `[FlushDraw]`, `[SpriteQuad]`, `[FpCollect]` lines; window B (168 frames) has all of them.
- **`[Env2D]` final receipt:** `captures=2089 skips=7058` of 9147 cadence decisions = **22.8 % of all frames ran a second world render**; excluding the stationary interior start (31/2093 = 1.5 %) the exterior phase is **2058/7054 = 29.2 % of frames**.
- **Light-constant uploads are per-atomic, not cached:** `[PipeLights] n=` counts *real* light colour+direction uploads per 1 s window (`pipeline_lights.cpp:12-19,210`). Observed range **5,918 → 70,364 per second** = **≈160 → 2,700 light uploads per frame** (n=70364 at ~26 fps). Each is a separate `RwD3D9SetPixelShaderConstant`/`SetVertexShaderConstant` call (`pipeline_lights.cpp:110-116`), and the building PBR path adds **12 zero-fill VS constant sets per atomic on top** (`buildingPipe.cpp:4107-4112`) plus an uncached PS c2 eye (`:4094`). Source: `buildingPipe.cpp:4101-4135`.
- **`[StateBlock]` cache is ~8 % effective:** one receipt shows `hit=18187 miss=208461 skip=16927` per 2 s window (92 % miss) — the 64-entry direct-mapped 11-state key (`pipeline_state.cpp:258-300`) almost never matches, so it saves little and every call still pays the key/hash. Not an *added* cost, but a failed optimisation hiding the real one (the state writes themselves).
- **Cloud/sprite volume is much higher than the earlier plan assumed:** `[SpriteQuad] tag=flush70CF20 count=108968 … flushes=536` (00:00:51) up to `count=312767 … flushes=1239` (23:57:26) per 5 s receipt window ⇒ **≈1,300–6,000 cloud quads/frame and 6–18 sprite flush brackets/frame**, `maxWin=cloud`, maxSize up to **2081 px** (single quads covering most of the screen), corona pass ~15k quads/5 s.
- **Log volume:** 45 lines/s, 7.5 KB/s steady (`[LogVol]`), top producers `ShadowState` 170 KB/669 L, `CMP2-POST` 113 KB/173 L, `CMP2` 112 KB/173 L, **`VehSun` 102 KB/1276 L**, `SysDump` 93 KB, `PostFX-REPORT` 84 KB. Heavy-window rate ≈ 126 lines/s. Logging is *not* the bottleneck but `VehSun` is now the #1 producer (see §5.7).
- **Front buffer:** `pRasFB=2048x2048`, `camRas=1920x1080` → every padded-FB pass is 2.02× a 1080p pass. Current UFB traffic is **`7 copies, 5 coalesced` per 10 s ≈ 0.7 copies/s** (was 8/frame before the wave) — the UFB fix works, do not re-propose it.

---

## 2. Config inventory (`skygfx.ini`, effective)

### Pipeline / pipes
| Key | Value | State |
|---|---|---|
| `pipeline` / `buildingPipe` / `vehiclePipe` | PBR / PBR / Modern | maxed PBR path |
| `colorFilter` / `colorFilterEnable` | Modern / 1 | **ON** (PBR forces Modern) |
| `qualityPreset` | 3 = **ULTRA** | seeds defaults; explicit INI keys win |
| `ui_preset` | "V" | UI skin only (not a graphics preset) |
| `legacyFaithful` / `legacyCompat` | 0 / 0 | must stay untouched |
| `dualPass{,Building,Vehicle,Ped,Grass,Default}` | **1 ×6** | **ON** — alpha+zwrite meshes drawn **twice** (`main_scene.cpp:92-135`) |
| `forwardPlusEnable` / `fallback` | 1 / 1 | **ON** (cluster lights, 7 collected this run) |
| `stochasticTexturing` / `detailMaps(1.15)` / `textureDetile(0.65)` / `normalMapEnable` | 1/1/1/1 | **ON** — per-pixel taps in PBR PS |
| `treeWind` / `treeFx` / `ededWindEnable` | 1 / 0 / 0 | wind ON |

### PostFX (all self-gating, all ON unless noted)
| Feature | Key(s) | State |
|---|---|---|
| Radiosity (shader) | `doRadiosity=1 radiosityEnable=1 radiosity=Shader radiosityRenderPasses=4 radiosityFilterPasses=2 radiosityAO=1 radiosityIntensity=35` | **ON, 4 iters @2048²** |
| SSAO | `ssaoEnable=1 ssaoSampleCount=16 ssaoKernelSize=16 ssaoBlurPasses=2 ssaoTemporalEnable=0 ssaoRadius=1.463 ssaoPower=3.302` | **ON** (quarter-res, temporal off ⇒ early-out active) |
| SMAA | `smaaEnable=1` (preset from ULTRA default, `searchSteps=16`) | **ON** — 4 full-res passes + scene/history copies |
| Velocity / depth history | `velocityBufferEnable=1` | **ON** — full-res pass + `CopyDepthToPrev` + `CopyNormalToPrev` (`postfx_colourfilter_switch.cpp:132,156,162`) |
| Bloom | `bloomEnable=1 bloomQuality=2 bloomIntensity=0.12 bloomThreshold=1.8` | **ON** (mips=4) |
| God rays | `godRaysEnable=1 godRaysNumSamples=20` | **ON** (20 taps when sun on screen) |
| Motion blur | `motionBlurEnable=1 motionBlurStrength=0.0015` | **ON but sub-pixel-skipped** (shipped) |
| IV grade | `ivGradeEnable=1 ivGradeMask=122` | **ON** |
| Grain / CA | `grainEnable=1 grainIntensity=0.008` / `caIntensity=0.01` | **ON** (2 full-res passes) |
| Height fog | `heightFogEnable=1` | **ON** |
| SSS blur / DOF / sun shafts / FXAA / edgeSmooth / pipeChain / normalBuf | `sssEnable=0 dofEnable=0 sunShaftsEnable=0 fxaaEnable=0 edgeSmooth=0 pipeChainEnable=0 normalBufferEnable=0` | **OFF** (free) |
| Sun shadow composite | `sunShadowEnable=0` | **OFF** (free) |
| Depth prepass | `depthPrepassEnable=0` **but** `QuarterDepth_ConfigOn = depthPrepassEnable ‖ ssaoEnable ‖ smaaEnable ‖ velocityBufferEnable` | **RUNNING** (all three consumers ON) — `depthPrepass.cpp:462-467` |
| 2D sphere env | `envMapSize=512 envMapFarClipMult=2.0` | **ON**, 10 Hz wall-clock gate + stationary reuse → **29 % of exterior frames** |
| Env cube | `envMapSize=512`, 1 face/120 ms | ON (133 receipts/session, 2 s throttled) |
| Frontbuffer | `pRasFB 2048²` | 0.7 copies/s (post-wave) |

### World / shadows / water
| Feature | Key(s) | State |
|---|---|---|
| Shadows | `shadowMode=2 (Contract)`, `shadowFilterQuality=2`, `stencilShadows=1`, `shadowStatic=-1`, `shadowDecalPass=1`, `shadowPed=1`, `shadowVehicle=1`, `shadowContractEnable=0` (explicit `shadowMode` wins) | **ON**, Contract state machinery active (`[LegacySync]`, `[CMP2]` receipts) |
| Water | `waterQuality=3 waterCaustics=1 waterParallaxEnable=1 waterSss=1 waterVolume=1 waterStyle=V waterReflectionStrength=1` | **ON, Ultra** |
| Vehicle reflections | `reflectionMode=Full` (vehicle env profile only — `vehicle_env.cpp:896-957`, *not* an extra scene render) | ON |
| Weather in run | `wx=2/2` rain, game clock 19:51→20:13 (dusk/night) | rain + wet surfaces |
| Effects (particles) | `effectsEnable=0 emberFx=0 fireFx=0 smokeFx=0 gpuParticlesEnable=0 neoWaterDrops=0` | **OFF** (free) |
| Diagnostics | `diagLevel=1`, `profilerEnable=0`, `profilerGpuTimers=0`, `postfxDumpDebug=0`, `debugOverlay=0` | receipts throttled to 10 s; **profiler OFF** |

---

## 3. Bottleneck ranking (evidence-backed)

### Already shipped — do NOT re-propose (verified in this log)

| Plan item | Status proof in current run |
|---|---|
| #1 2D env wall-clock cadence + stationary reuse (`envmap.cpp:140,861,1484`) | `Env2D captures/skips` counters present; no per-frame `[NeoRender]` flood |
| Env luma / SkyRT / WhiteFrame / WfStage readbacks debug-gated | **`WfStage` 1 line, `WhiteFrame` 0 lines** in 16k lines (was 3 full-res readbacks / 30 frames) |
| #2 quarter-depth batched per atomic + config decoupled from `heightFog` | `[DepthBatch] bld atomic prepass: meshes=8 drawn=8 (batched)`; `buildingPipe.cpp:4324-4350` one bracket |
| #3/#8 building + vehicle per-mesh sampler caches & diag gates | `[StateBlock]` cache live; `bldDiagHotCached()` gates receipts at `diagLevel=1` |
| #4 radiosity RT ping-pong (8 blits + 8 camera swaps removed) | **`[RadComp] composite fails=0 iters=4`**, no `RadiosityFlush` code left |
| #5 SMAA pause gate + history-copy-only-when-temporal + slimmer state guard | `postfx_smaa_pass.cpp:299-308`, `:881-906`, `Pass3 skipped: paused/menu` |
| #6 UFB reduction (CA+Grain fuse, IVGrade no private copy, no trailing UFBs) | **`7 copies, 5 coalesced` per 10 s** (was 8/frame) |
| #7 sprite capture/replay slimmed to s0+s1 | `spriteflush_state.cpp:245,673` |
| #9/#11 readback gating + reset latch | no Reset storm, clean TERM, 0 `[RESET]` churn |
| #10 shader early-outs (edge smooth, SSAO temporal-off) | `SSAO_Temporal.hlsl` early-out active (`ssaoTemporalEnable=0`) |
| Motion-blur sub-pixel skip | `MBOut drew=0` receipts |

### Ranked remaining bottlenecks

| # | Bottleneck | Evidence | Est. cost | Notes |
|---:|---|---|---|---|
| **1** | **World/scene rendering (geometry + pixel + overdraw)** — the delta between the two phases | interior median **106.7 fps** vs open-world **20.6 fps** with the *same* PostFX on (§1) | **~37 ms** | Split CPU vs GPU **unknown** (profiler off). Sub-drivers below (#1a–#1e). This is where 120 fps is won or lost. |
| **1a** | **PBR building/vehicle pixel cost × overdraw** — stochastic + detail + detile + normal + IBL + cloud-shadow + height-fog + forward+ cluster loop, ×dual-pass | `stochasticTexturing=1 detailMaps=1 textureDetile=1 normalMapEnable=1 forwardPlusEnable=1` all ON; rain/dusk scene; uniform (non-spiky) frame times ⇒ GPU fill-shaped | likely the largest single slice of #1 | No GPU timer exists to confirm — **first job of the fix lane** |
| **1b** | **Quarter-depth prepass re-draws every eligible mesh** (now batched per atomic, but still a second full geometry submission + 15-state bracket) | `depthPrepass.cpp:501,755`; `buildingPipe.cpp:4324-4350`; `vehiclePipe.cpp:2394,2909`; `[DepthBatch]` receipts | 2–6 ms (heavy) | consumers `ssao/smaa/velocity` all ON, so it cannot be skipped by config without losing AO/AA/velocity |
| **1c** | **Dual-pass doubles every alpha+zwrite mesh** (foliage/trees/fences/signs) | `main_scene.cpp:92-135` (`dual && hasAlpha && zwrite` → two `D3D9Render` + 4 `Get` + 6 `Set` per mesh); call sites `buildingPipe.cpp:2448,2828,5026`, `vehiclePipe.cpp:1069…4684`, `main_grass.cpp`, `main_ped.cpp` | unmeasured (likely 1–4 ms geometry+fill in vegetation-heavy views) | **No counter exists** — add one receipt before/after |
| **1d** | **Sprite/cloud overdraw + flush brackets** | `[SpriteQuad] count=108968…312767 / flushes=536…1239` per 5 s receipt window ⇒ **≈1,300–6,000 cloud quads/frame + 6–18 flush brackets/frame**; `maxWin=cloud`, maxSize up to 2081 px (near-full-screen quads, additive); corona pass ~15k quads/5 s | 1.5–4 ms (fill + brackets) | capture/replay already slimmed to s0/s1; remaining cost is quad fill + 6–18 brackets |
| **1e** | **Per-mesh/per-atomic shader-constant upload storm** — the largest *measured* CPU item | `[PipeLights] n=5918→70364 per 1 s` = **≈160→2,700 light uploads/frame**, each a driver `Set*ShaderConstant` (`pipeline_lights.cpp:110-116,210`); building PBR adds **14 VS constant sets per atomic** (`buildingPipe.cpp:4101-4113`: 2 light + 12 identical zero-fills) + uncached PS c2 (`:4094`); PS light block cached *only* when `NumExtraDirLightsInWorld==0` (`:4120-4135`); `[StateBlock]` hit rate **8 %** (`hit=18187 miss=208461 skip=16927`); `[TACvehSum] draws≈3000/frame`, `[BldDedup] bind_skips≈2700 + const_skips≈6700/frame` | **1–4 ms** (DXVK amplifies every `Set*Constant`) | wave-2 cached *material* blocks (`[PBRConst] blocks_reused` 99 %) but the **light block is deliberately uncached per atomic** — that is the remaining gap |
| **2** | **Fixed PostFX floor ≈ 9–10 ms** (measured by the interior phase) — must reach ≤4 ms for 120 | §1 interior 97–107 fps with full chain | **9–10 ms** | broken down in #2a–#2f |
| **2a** | **Radiosity: 8 blurs @2048² + 4 composites = ~20 full-screen-equivalents** (≈ half the whole chain) | `postfx_radiosity.cpp:74-93` work buffer = **front-buffer size 2048×2048 (2.02× 1080p)**; `:264 iterations = renderPasses = 4`; `:380` loop; `[RadOut] work=2048x2048 fb=2048x2048 fpass=2 rpass=4 iter=4` | **2.5–4.5 ms** | ping-pong already removed the blits/camera swaps; the **fill** is untouched |
| **2b** | **SMAA: 4 full-res passes + 2 full-res copies** | `postfx_smaa_pass.cpp:435-867` (Pass0 `:494`, Pass1 `:545` `searchSteps=16`, Pass2 `:626`, Pass3 `:845`), copies `:307-340,867-906`; `postfx_finaleffects.cpp:65` | 1.5–3 ms | pause gate + history-copy gate shipped; *quality* untouched |
| **2c** | **SSAO: 1 quarter AO + ≤2 quarter blurs + upsample + white-clear + full-res multiply composite** | `postfx_ssao_overhaul.cpp:277,393,484,491,560-598` | 1–2 ms | temporal off ⇒ shader early-out already active |
| **2d** | **Full-res history copies: `CopyDepthToPrev` + `CopyNormalToPrev` every frame** | `postfx_colourfilter_switch.cpp:156,162`; gates `postfx_temporal.cpp:266,275,511` (both consumers live because SSAO is on) | 0.5–1.5 ms (2 × 1080p copies + RT switches) | R32F/RGBA copies at full res |
| **2e** | **Bloom (mips=4) + Modern filter (tint+tonemap) + CA + grain + IVGrade + height fog + god rays (20 taps)** — ~10 more full-res/half-res passes | `postfx_colourfilter_switch.cpp:351,394,401,503,510,530,547,554`; `postfx_fx_post.cpp:71-174`; `postfx_atmos.cpp:467-769` | 2–4 ms combined | several can be fused (#5.4, #5.5) |
| **2f** | **Velocity buffer full-res every frame** | `postfx_colourfilter_switch.cpp:132` → `postfx_temporal.cpp` `DrawVelocityBuffer` (created `1920x1080`) | 0.5–1 ms | feeds SMAA temporal + motion blur (motion blur itself skips) |
| **3** | **2D sphere env = a second world render on ~29 % of exterior frames** | `[Env2D] captures=2089 skips=7058` (§1); span does `ConstructRenderList` + `RenderReflectionScene` + `RenderRoadsAndBuildings` + fading entities (`envmap.cpp:510,566,585,753`); gate `ENVMAP_UPDATE_INTERVAL_MS=100` at `envmap.cpp:140,861` | amortised **1.5–4 ms** (512² fill is small; the *draw submission* is a full render list) | **Cadence bug at low fps:** a 10 Hz wall-clock gate = every **2nd–3rd frame** at 20 fps; the skip rate only stays low while the camera is still |
| **4** | **Contract-shadow state machinery** (`shadowMode=2`) — `[LegacySync]`, `[CMP2]`/`[CMP2-POST]` (173 lines each / session), `[ShadowState]` 669 lines, `[DecalState]`, `[ZState]` | `shadowContract.cpp` reconcile/probe paths; `bld_shadow.cpp:188` | 0.3–1 ms | slimming already shipped (s0/s1, lazy L3); residual = reconcile rate ~23/s |
| **5** | **Logging/receipts** | 45 lines/s steady, **`VehSun` 1276 lines/102 KB = #1 producer**, `ShadowState`+`CMP2*` 395 KB | <0.5 ms steady (bursts only) | not a bottleneck; hygiene + forensic value (see §5.7) |
| **6** | **DXVK translation layer** | `gta_sa_d3d9.log`: DXVK v3.0.2, `d3d9.floatEmulation=Strict`, `extraFrontbuffer=True` | unknown, affects every `Get*/Set*` and RT switch | A/B candidate only (see §4.4) |

---

## 4. No-code wins (exact INI keys — user/flip-lane can do these without a rebuild)

> Keys marked **[Preset]** live in the preset table (`presets_table.cpp:27-45` — `dualPassGlobal`, `radiosity`, `doRadiosity`, `ssaoEnable`, `smaaEnable`, `ivGradeEnable`, `detailMaps`, `stochasticTexturing`, `envMapSize`, `envMapFarClipMult`, pipes, `colorFilter`, `pedShadows`, `stencilShadows`). A preset re-apply will overwrite them; change them **after** preset selection or via the menu. All other keys below are free-standing.

### 4.1 Look-safe / near-safe (do these first, expect ~1.5–3 ms)

| Key (`[SkyGfx]` unless noted) | From → To | Expected | Risk |
|---|---|---|---|
| `radiosityRenderPasses` | **4 → 2** | **1.2–2.2 ms** (halves ~10 of ~20 full-screen equivalents) | small reduction in glow spread; A/B exterior glow; fallback 4→3 |
| `godRaysNumSamples` | **20 → 12** | 0–0.4 ms (sun-on-screen frames only) | slightly softer/shorter rays |
| `bloomQuality` | **2 → 1** | 0.1–0.3 ms (mips 4→3) | subtle halo radius |
| `ssaoBlurPasses` | **2 → 1** | 0.2–0.4 ms | marginally grainier AO |
| `ssaoSampleCount` (+`ssaoKernelSize`) | **16 → 8** | 0.3–0.6 ms | slightly noisier AO (`ssaoPower` can compensate) |
| `shadowFilterQuality` **[Shadows]** | **2 → 1** | 0.2–0.5 ms | softer shadow edges |
| `envMapSize` **[Preset]** | **512 → 256** | 0.2–0.4 ms + smaller cube/env fill | slightly blurrier vehicle/glass reflections |

### 4.2 Feature-cost toggles (measurable, but visible — do NOT bundle with 4.1)

| Key | Change | Expected | Risk |
|---|---|---|---|
| `dualPassBuilding/Vehicle/Ped/Grass` (or `dualPassGlobal`) | 1 → 0 | 1–4 ms in vegetation-heavy views (removes a whole geometry pass + 6 state ops/mesh) | foliage/fence alpha becomes PC-cutout instead of PS2 two-layer — **visible on tree edges**; A/B a tree line |
| `waterQuality` | 3 → 2 | 0.5–2 ms in water/rain scenes | water detail/foam |
| `textureDetile` | 1 → 0 | 0.2–0.5 ms ground-heavy | tiling breakup returns on ground |
| `stochasticTexturing` **[Preset]** | 1 → 0 | 0.3–1 ms (PBR PS tap reduction) | texture shimmer on oblique surfaces |
| `detailMaps` **[Preset]** | 1 → 0 | 0.3–0.8 ms | loses close-up ground/wall detail |
| `motionBlurEnable` | 1 → 0 | ~0 (already sub-pixel-skipped) | none today; keep for when speed rises |
| `caIntensity` / `grainEnable` | 0.01 → 0 / 1 → 0 | 0.3–0.6 ms (2 full-res passes + their UFBs) | loss of subtle CA/grain only |

### 4.3 Diagnostics (no look impact)
| Key | Change | Effect |
|---|---|---|
| `profilerEnable` / `profilerGpuTimers` | 0 → **1** for one 60 s A/B run, then back to 0 | turns every `est.` in §3 into measured `PERF [` ms (CPU always; GPU queries may be rejected by DXVK — check the log) |
| `diagLevel` | 1 → 2 for perf runs | 10 s → silent DiagThrottle; trims `[ShadowState]`/`[CMP2]`/`[SysDump]` volume. **Keep `diagLevel=1` for normal play** (receipt contracts) |

### 4.4 Environment A/B (not INI)
- Run once **without DXVK** (native `d3d9.dll`) on the same 60 s route, and once with `dxvk.conf` tweaks — DXVK's `Get*/Set*` translation is a suspected multiplier for §1e. Record `[PostFX-REPORT]` deltas either way. *(Experiment, not a recommendation — the project currently ships with DXVK.)*
- Confirm display refresh/vsync: 120 fps needs a **120 Hz+ mode**; the plan notes a 100 Hz panel.

---

## 5. Code optimization proposals (for the follow-up fix lane)

Ordered by expected value ÷ risk. `est.` = code-derived, unmeasured until §6.1 runs.

| # | Target | Evidence (file:line) | Proposal | Expected | Risk / look | Files |
|---:|---|---|---|---|---|---|
| **5.1** | **Measure first (blocking)** | 0 `PERF [` lines; `profilerEnable=0` (`diagnostics.cpp:606-622`) | One 60 s instrumented run: `profilerEnable=1` (+`profilerGpuTimers=1`) on the interior *and* the open-world route; report `PERF [SSAO/SMAA/Bloom/IVGrade/GodRays/HeightFog/Velocity/CopyDepth/Radiosity]` ms + add a `PERF_SCOPE("Env2D")` around the env capture span (`envmap.cpp:753` region) and a `PERF_SCOPE("Scene")` counter. Also add two cheap per-frame counters emitted on the existing 1 Hz `[PostFX-REPORT]`: `envCaptures`, `dualPassDraws`, `prepassBrackets`, `spriteQuads`. | Converts every `est.` here into ms; **decides whether #1 is GPU fill or CPU submission** | none (telemetry) | `src/render/envmap.cpp`, `src/core/diagnostics.cpp` (or wherever `PERF_SCOPE` lives), `postfx.cpp` report |
| **5.1a** | **Cache the per-atomic light constant block (biggest measured CPU win)** | `buildingPipe.cpp:4101-4113` — `pipeUploadLightColorForce` + `pipeUploadLightDirectionForce` + **12 identical zero-fill `RwD3D9SetVertexShaderConstant`** run **per atomic** with no cache (comment at `:4097-4099`: the vehicle cb writes local-space directions into the same VS regs, so a naive cache goes stale); PS c2 eye uncached (`:4094`); PS light block cached only when `NumExtraDirLightsInWorld==0` (`:4120-4135`). Receipt proof: `[PipeLights] n=5918→70364/s ≈160–2,700 light uploads/frame`, `pipeline_lights.cpp:12-19,210` | Add a **frame-scoped VS light cache keyed on "vehicle/neo pass ran since last upload"** (a dirty flag set by the vehicle/neo cb when it writes c5-c18, cleared at frame boundary): upload the 2 light constants + 12 zeros **once per frame** (or once per atomic *family* transition) instead of per atomic; likewise hoist PS c2 eye into the existing `bldConstReuse` family. Keep the Force semantics and the `legacyFaithful` skip (`:4100`). | **1–3 ms** (removes ~14 of ~15 constant sets × ~675–1,350 atomics/frame ≈ 9–19k driver calls/frame; atomic count derived from `n ÷ 2–4 light uploads/atomic`) | moderate — stale-light regression class (the exact bug the comment warns about); validate `[PipeLights] n` drops ≥90 % with `dir0/col0` unchanged, building/vehicle night lighting, cutscene pin | `src/render/buildingPipe.cpp` **(defer — owned by running lane)**, `src/render/pipeline_lights.cpp` (cache helper), possibly `vehiclePipe.cpp` (dirty-flag writer) |
| **5.2** | **Radiosity fill: work buffer at camera resolution** | `postfx_radiosity.cpp:74-93` creates work rasters at **front-buffer 2048×2048**; `:380-433` runs 2 blurs/iter; `[RadOut] work=2048x2048` | Create the two work rasters at **camera raster size (1920×1080)** and remap the composite UVs to the content region (they already sample a sub-rect of the front buffer). 8 blurs drop from 4.19 MP → 2.07 MP. | **0.8–1.8 ms** (≈8 of ~20 equivalents removed); compounding with §4.1 `rpass=2` → radiosity ≈ 5 equivalents | moderate: UV/texel-centre alignment, device-reset ownership (`postfx.cpp:218-219` already releases both), cutscene gate `:117` must stay | `src/render/postfx_radiosity.cpp` (+ `postfx.cpp` reset list if size semantics change) |
| **5.3** | **Env cadence that does not scale *up* as fps falls** | `envmap.cpp:140` `ENVMAP_UPDATE_INTERVAL_MS=100`; `:861` wall-clock gate; measured **29.2 % of exterior frames** capture (§1) | Hybrid gate: **wall-clock 100 ms AND at most 1 capture per N frames** (N≈6), i.e. take the *slower* of the two; keep stationary reuse + force-render on teleport/reset/pipe change. Optionally render the span at `envMapSize` only (already 512²) but **reuse the previous frame's render list** when the camera moved <0.25 m (already) *or* when the last capture was <300 ms ago during motion. | amortised **1–3 ms** (cuts captures from ~6/s to ~3/s in the heavy phase) | low–moderate: reflections update at ≥100 ms but ≤6-frame cadence; validate glass/vehicle reflections on fast camera motion, day/night, cutscene pin | `src/render/envmap.cpp` |
| **5.4** | **SSAO: fuse white-clear + upsample + multiply into one pass; drop the redundant clear** | `postfx_ssao_overhaul.cpp:484` (upsample to output), `:491` (white clear), `:560-598` (separate full-res multiply composite), plus `:277` AO + `:393` blur loop | Composite the AO *into* the scene during the upsample draw (multiply blend, fail-open white) so the output raster + separate full-res multiply disappear; keep the fail-open semantics (`aoOk`, near-black skip `:598`) | **0.5–1 ms** (removes 1–2 full-res passes + 1 RT switch) | moderate — this file is **owned by a running lane** (see §6.2); SSAO visual parity + intro-flash fix (`g_ssaoOutputFrameValid`) must be preserved | `src/render/postfx_ssao_overhaul.cpp` **(defer)** |
| **5.5** | **Fuse CA + Grain + IVGrade reads** (residual) and drop one UFB | `postfx_colourfilter_switch.cpp:394,401,503,510,530`; `postfx_fx_post.cpp:179-251` | One combined lens shader (CA distortion + grain hash) = 1 pass instead of 2, and have IVGrade sample the same synced FB window without the extra `UFB_MarkCameraDirty` round-trip | **0.3–0.7 ms** | low–moderate (feedback/stale-FB bugs are the classic failure; keep the `UpdateFrontBuffer` receipt green ≤4 copies/window) | `src/render/postfx_fx_post.cpp`, `postfx_colourfilter_switch.cpp`, `postfx_ivgrade_draw.cpp` |
| **5.6** | **Full-res history copies → quarter/half res where consumers allow** | `postfx_temporal.cpp:266,275,511` (`CopyDepthToPrev`/`CopyNormalToPrev`, both consumers live), `postfx_colourfilter_switch.cpp:156,162` | Keep `CopyDepth` full-res only if velocity reconstruction needs it (it does at full res); move the **normal history** to the SSAO quarter grid (SSAO is the only consumer, `SSAOHistoryHasConsumer`) and skip `CopyNormal` entirely on frames where SSAO ran from the current frame | **0.3–0.8 ms** | moderate — SSAO temporal is *off* today, so the normal history may be deletable outright: verify `SSAO_Temporal.hlsl` s6 usage with `ssaoTemporalEnable=0` first (likely **free win: skip `CopyNormalToPrev` when `ssaoTemporalEnable==0`**) | `src/render/postfx_temporal.cpp`, `postfx_ssao_overhaul.cpp` **(partly deferred)** |
| **5.7** | **`[VehSun]` per-change dbglog → throttled** | `vehicle_specular.cpp:250` — change-gated but values oscillate (`flag`/`used`/`col` flip per draw): **1276 lines / 102 KB, #1 log producer**, 885 lines in a 10 s heavy window (5.3/frame) | Wrap with `dbglog_throttle("vehsun")` (global 2 s) or gate on `bldDiagHot`-style `diagLevel<=0`; keep the first-N-per-session emission so the intro-flash contract still has evidence | <0.5 ms + removes 102 KB of write-through I/O | none (receipt is diagnostic; preserve first-N) | `src/render/vehicle_specular.cpp` |
| **5.8** | **Per-mesh dedupe/classification check volume** | `[BldDedup] const_skips≈6700/frame`, `[TACvehSum] draws≈3000/frame`, `[VehPerf] tex skips≈630/frame` (§3 #1e) | (a) Return from the TAC classify cache *before* any `strstri`/`GetLevelDesc` work (verdict keyed on texture pointer + material alpha); (b) hoist the `bldDedup` const-block memcmp to once per atomic when the material+light fingerprint is unchanged; (c) optionally widen `StateBlock` 64→256 entries — note its 8 % hit rate means it currently *saves* little, but widening must not add key cost | **0.5–1.5 ms** (DXVK `Get*/Set*` amplification) | moderate — sampler/state correctness is the block-grid regression class; keep invalidation hooks (`bldInvalidateTextures`) intact | `src/render/bld_material.cpp`, `buildingPipe.cpp` **(defer — owned)**, `vehiclePipe.cpp`, `pipeline_state.cpp` |
| **5.9** | **Quarter-depth prepass: skip what the consumers cannot see** | `depthPrepass.cpp:501,755`; `buildingPipe.cpp:4324-4350`; consumers = SSAO/SMAA/velocity | (a) Cull prepass draws whose screen-space AABB is <2 px (receipt-gated); (b) skip meshes already proven occluded by an earlier bracket in the same frame (conservative: only fully-inside-frustum, z>near); (c) run the prepass at **half** of quarter (240×135) behind a `ssaoDepthScale` key — SSAO is quarter-res anyway, SMAA only needs silhouettes | **1–3 ms** (removes vertex submission + bracket on small/occluded meshes) | moderate — SSAO edge quality + SMAA temporal silhouettes; validate interior/exterior/cutscene | `src/render/depthPrepass.cpp`, `buildingPipe.cpp` **(defer — owned)**, `vehiclePipe.cpp` |
| **5.10** | **Dual-pass cost visibility + optional per-type gate** | `main_scene.cpp:92-135`; INI `dualPass*=1` | Add a `[DualPass] draws=… skipped=…` receipt (throttled) so the cost is measurable; expose a *quality* variant that runs leg-2 only when the texture actually has sub-threshold alpha (per-`TexInfo` probe cached per texture) instead of unconditionally | unmeasured → likely **1–3 ms** in foliage; receipt first | low for the receipt; moderate for the conditional leg-2 (alpha look) | `src/core/main_scene.cpp`, `render/bld_variants.cpp` |
| **5.11** | **Cloud/sprite overdraw** | `[SpriteQuad] count=108968…312767 / flushes=536…1239` per 5 s ⇒ **≈1,300–6,000 quads/frame, 6–18 flush brackets/frame**, maxSize up to 2081 px (near-full-screen additive quads), `maxWin=cloud` | Skip cloud layer-3 (farthest) quads when their alpha contribution is <1 % (premultiplied accumulation budget), or render clouds at half res into a layer composited once; also batch the 6–18 flush brackets per window instead of per batch | **1–4 ms** in overcast/rain scenes | moderate (cloud look at horizon) | `src/core/main_scene.cpp` (`CClouds__Render_hygiene`), `spriteFlushShield.cpp` |
| **5.12** | **PBR pixel-shader cost** (only after 5.1 says GPU-bound) | `stochasticTexturing/detailMaps/textureDetile/forwardPlus` all ON; `shaders/buildingPipePS.hlsl`, `VehiclePBR_Modern.hlsl:main_building`, `Detile.hlsli` (already early-outs at strength 0) | Add a `qualityPreset`-aware tier inside `main_building`: stochastic sampling only for surfaces with detected tiling (or only beyond N metres), detail-map tap skipped when `detailMapIntensity` effect is below threshold, forward+ cluster loop bounded by `clusterParams.w==0` early-out | potentially **several ms** if GPU-bound | high look risk — must be gated so `qualityPreset=3/ULTRA` pixel-identical by default, opt-in via a new key | `shaders/buildingPipePS.hlsl`, `shaders/ps/VehiclePBR_Modern.hlsl`, `shaders/include/*.hlsl` — **shader rebuild required** |

**Not proposed (already done or proven irrelevant):** UFB copy reduction, env luma/white-frame readbacks, radiosity blits/camera swaps, SMAA pause/history gates, motion-blur sub-pixel skip, reset churn latch, VEH/AV stall handling, per-mesh sampler `Get*` caching (wave-2), sprite s0/s1 capture slimming, `Detile` early-out, SSAO temporal early-out, edge-smooth early-out.

---

## 6. Sequencing plan (write-conflict aware)

### 6.1 Prerequisite (1 run, ~5 min)
1. Flip `profilerEnable=1` (+`profilerGpuTimers=1`) → 60 s interior + 60 s open-world route → revert to 0. Parse `PERF [` lines and the new counters (5.1). **This decides whether §5.2/5.4/5.6 (GPU fill) or §5.8/5.9/5.10 (CPU) goes first.**
2. Optional parallel: §4.1 config-only A/B (one key at a time, 60 s each, same route) — gives measured ms per toggle without any rebuild.

### 6.2 Lane ownership right now (from mtimes 12-28 00:01–00:02)
| Owner (running lane) | Files |
|---|---|
| TreeAlpha lane | `shaders/ps/TreeAlpha.hlsl` |
| Building lane | `src/render/buildingPipe.cpp` |
| SSAO lane | `src/render/postfx_ssao_overhaul.cpp`, `shaders/ps/SSAO_Temporal.hlsl` (+ `SSAO*.hlsl/hlsli`) |
| *(earlier, 23:34–44 — assume settled)* | `vehiclePipe.cpp`, `vehicle_glass.cpp`, `VehiclePBR_Modern.hlsl`, `Glass_Vehicle.hlsl`, `coronaShield.cpp` |

### 6.3 Order of work after those land
| Wave | Items | Files | Depends on |
|---|---|---|---|
| **W0 (now, no conflicts)** | 5.1 measurement + §4 config A/B | INI only + `envmap.cpp`/`diagnostics.cpp` counters | none |
| **W1 (after SSAO lane lands)** | 5.4 SSAO pass fusion, 5.6 `CopyNormal` skip | `postfx_ssao_overhaul.cpp`, `postfx_temporal.cpp` | W0 numbers |
| **W2 (after building lane lands — highest measured CPU win)** | **5.1a per-atomic light-constant cache**, 5.2 radiosity camera-res work buffer, 5.5 lens fusion, 5.7 `VehSun` throttle | `buildingPipe.cpp`, `pipeline_lights.cpp`, `postfx_radiosity.cpp`, `postfx_fx_post.cpp`, `postfx_colourfilter_switch.cpp`, `vehicle_specular.cpp` | W0 numbers (confirm `[PipeLights] n` share first) |
| **W3 (after building lane lands)** | 5.9 prepass culling/scale, 5.8 dedupe/StateBlock caches | `depthPrepass.cpp`, `buildingPipe.cpp`, `bld_material.cpp`, `vehiclePipe.cpp`, `pipeline_state.cpp` | W1 (depth consumers) |
| **W4** | 5.3 env cadence hybrid, 5.10 dual-pass receipt, 5.11 cloud budget | `envmap.cpp`, `main_scene.cpp` | W0 numbers |
| **W5 (only if GPU-bound)** | 5.12 PBR shader tier | `shaders/**` → `python tools/fast_build.py --shaders` then full build | W0 verdict |

**Build rule:** no build while any lane is mid-edit; shader changes need `--shaders` first. All proposals preserve: **night look** (validate night exterior + interior + rain), **cutscene pin**, **`legacyFaithful=0` path untouched**, and **existing receipt contracts** (first-N/throttled emission kept).

**Validation for every wave:** 60 s A/B vs this baseline via `[PostFX-REPORT]` deltas (target: weighted fps, P50 frame ms, 10–20/20–30 bins), acceptance = **P50 ≤ 8.33 ms on the open-world route**, plus visual parity at day/night/rain/cutscene/interior and no receipt regression (`RadOut`, `SMAA-DIAG`, `UpdateFrontBuffer ≤4 copies/window`, `Env2D` captures/skips, `[LogVol]` ≤50 L/s).

---

*Baseline recorded: 27.2 fps avg / 21.0 median (pause-excluded mean 29.4, median 21.0, p10 16.0) / interior 106.7 / open world 20.6, session 2026-12-27 23:55:17 → 00:01:07 archived as `skygfx_dbg_2026-12-28_002654.log`, ASI 2026-12-27 04:58, DXVK 3.0.2, GTX 1070 @1920×1080, Renewed120.asi active (VSync off, LogicHz=30). Source log rotated at 00:26:54 by a new (unanalysed) session.*

Fix type: perf recon 120fps | Duration: ~30m | Files: docs/reports/perf-recon.md
