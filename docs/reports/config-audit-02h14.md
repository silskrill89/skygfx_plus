# Config / INI audit — run 02:14:04–02:15:39, live INI 02:02:06

Lane: read-only config audit. Output file: this report only.
Inputs:

- Log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (6457 lines, session `2026-12-26 02:14:04 pid=10216`, ends 02:15:39)
- Rotated logs `skygfx_dbg_2026-12-26_{012006,020206,020250,021404}.log`, `skygfx_new_dbg.log`, `skygfx_CURRENT_BACKUP_dbg.log`
- Live INI `E:\games\gtasa_skygfx_plus\skygfx.ini` (8,479 B, mtime 02:02:06, 378 lines)
- Source: `src/core/main_config.cpp` (3850 lines), `src/core/presets.cpp`, `src/core/presets_table.cpp`, consumers in `src/render/`

Line numbers are from the working tree at audit time.

> **SUPERSEDED CONTRACT (verified 2026-12-26):** this audit ran under the *old* preset-ownership
> rule. Later the same day the preset-override lane (`docs/reports/preset-override-msaa-widescreen.md`)
> changed `skipPresetOwned` so an **explicit key in a modern INI now WINS** with a `[PresetOverride]`
> receipt (`[PresetOwn] … (legacy INI)` only for legacy files). Consequences for this report:
> §0 item 2 / §1.2 / §3 "vcsTrails=1 ignored → effective 0" is no longer true — the live modern
> INI's explicit `vcsTrails=1` now applies (effective 1, accepted night look; see
> `docs/reports/verify-config-coherence.md` §2); §0 item 6's "smaaEnable=0 / ivGradeEnable=0 are
> ignored under preset 14" now applies from the 2nd launch on fresh-written files; §4 fix #9 and
> the `[PresetOwn]` receipt tables describe pre-override behaviour. The live INI has also changed
> since (8,150 B @ 2026-12-26 22:36: `tonemapOperator=0`, `bloomIntensity=0.12`, `ivGradeMask=122`,
> `ivGamma=1.0` …). Findings below remain valid as dated evidence for their run window.

---

## 0. Result in one screen

1. **One unknown key, every load**: `[SkyGfx] ragdollEnable = 1` (skygfx.ini:244). No reader anywhere in `src/` or `shaders/`. Warning fires twice per run (DllMain `readIni`, then `afterStreamIni` `readInis`). Present in **all six** current logs — the only unknown-key hit.
2. **One stale preset-owned conflict**: `vcsTrails = 1` (skygfx.ini:317) is ignored; preset row 14 (`Maximum (Default)`) owns `vcsTrails = 0` (`presets_table.cpp:106`). Effective value is **0** (Shader radiosity path runs, `[RadOut] path=PS ... rpass=4`). The INI file is not corrected until the next save (save writes `c->vcsTrails` = 0).
3. **One value clamped unexpectedly at the consumer**: `tonemapMinExposure = 0.054` (skygfx.ini:302) is accepted by the loader but the render path hard-floors it to **0.15** (`postfx_colourfilter_modern.cpp:350-351`). Log proof: `[Tonemap-L1] ... auto=0 minE=0.150 maxE=0.269` (log:1244). The persisted 0.054 is inert.
4. **Duplicate alias with a different value**: `[SkyGfx] ambientMult = 0.985` (skygfx.ini:73) is dead; `[Ped] ambientMult = 1.000000` (skygfx.ini:33) wins via `iniGet2` ([Ped] first, `main_config.cpp:923-926`). Six more `[SkyGfx]` duplicates are also dead (same value as section copy).
5. **Receipt loss by hash collision**: `dbglog_first()` (`skygfx.h:144-153`) is a 64-slot hash with silent collisions; 9 startup receipts were dropped, including `[PresetOwn] radiosity/stencilShadows/dualPassGrass`, `[IniOverride] pbrIblAmbientWeight/pipeChainIntensity`, and the `[UISkin] customSkinning/ui_preset` line.
6. **Fresh-INI vs live-INI default drift** (non-legacy): fresh install gets `profilerEnable=1` (perf), `radiosityEnable=0`, `radiosityAO=0`, `radiosityRenderPasses=1`, `tonemapAutoExposure=1`, `tonemapOperator=0`, `bloomEnable=0`, `godRaysEnable=0`, `heightFogEnable=0`, `ssaoTemporalEnable=1`, `normalBufferEnable=1`, `sssEnable=1`, `pbrAmbientFloor=0.0`, `pbrIblAmbientWeight=0.5`. Fresh INI also writes `smaaEnable=0` and `ivGradeEnable=0` that are **ignored** under the default preset 14.
7. **No genuine read-but-not-saved / saved-but-not-read keys** at section level (script cross-check of `cfg.get`/`readint2`/`readfloat2`/`iniGet2` vs `cfg.set`). The only asymmetries are documented legacy fallbacks (`stochastic`, `uiPreset`, `ivMode`, `Race`/`World` `[SkyGfx]` fallbacks) and commented-out retired reads.

---

## 1. Log receipts (02:14:04–02:15:39)

### 1.1 `[Preset]`
```
23:  [Preset] applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1     (DllMain readIni)
755: [Preset] applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1     (afterStreamIni readInis)
```
`gamePreset = 14` (skygfx.ini) = `PRESET_SKYGFXPLUSULTRAMAXDELUXE`, row 14 in `presetConfigs[]` (`presets_table.cpp:98-131`). Pipes/grade consistent with INI `pipeline=PBR`.

### 1.2 `[PresetOwn]` (row 14 owns the INI values; keys ignored)
Receipted once per tag (first load only); values shown `raw=` from INI.

| key | raw | preset 14 | match? |
|---|---|---|---|
| ps2Modulate | 0 | 0 | ok |
| dualPass | 1 | 1 | ok |
| buildingPipe | PBR | PBR(3) | ok |
| vehiclePipe | Modern | Modern(10) | ok |
| detailMaps | 1 | 1 | ok |
| stochasticTexturing | 1 | 1 | ok |
| ps2ModulateBuilding | 0 | cascade 0 | ok |
| dualPassBuilding | 1 | cascade 1 | ok |
| dualPassVehicle | 1 | cascade 1 | ok |
| envMapSize | 256 | 256 | ok |
| envMapFarClipMult | 1.000000 | 1.0 | ok |
| sunGlare | 0 | 0 | ok |
| ps2ModulateGrass | 0 | cascade 0 | ok |
| dualPassDefault | 1 | cascade 1 | ok |
| dualPassPed | 1 | cascade 1 | ok |
| pedShadows | 1 | 1 | ok |
| colorFilter | Modern | Modern(8) | ok |
| infraredVision | PS2 | 0=PS2 | ok |
| nightVision | PS2 | 0=PS2 | ok |
| grainFilter | PC | 1=PC | ok |
| doRadiosity | 1 | 1 | ok |
| **vcsTrails** | **1** | **0** | **CONFLICT — effective 0** |
| neoWaterDrops | 1 | 1 | ok |
| tagsBuildingPipe | PBR | follows bp | ok |
| ssaoEnable | 1 | 1 | ok |
| smaaEnable | 1 | 1 | ok |
| ivGradeEnable | 1 | 1 | ok |
| ivMode | 0 | legacy alias, ignored | ok |

**Missing receipts (dropped by `dbglog_first` collision, see §5)** — INI carries these preset-owned keys, code calls `skipPresetOwned()` for them, but no line printed:
`radiosity` (raw Shader = preset 1, match), `stencilShadows` (raw 1 = preset 1, match), `dualPassGrass` (raw 1 = cascade 1, match).

### 1.3 `[IniOverride]` (explicit INI value != accepted by read site)
```
33: [IniOverride] key=envPower preset=128.0000 explicit=20.0000 effective=20.0000
34: [IniOverride] key=chromeF0 preset=0.0000 explicit=0.5600 effective=0.5600
57: [IniOverride] key=ivVignetteRadius preset=0.7000 explicit=0.7200 effective=0.7200
```
`preset=128` for `envPower` is the **qualityPreset=3 (ULTRA)** seed (`main_config.cpp:1435`), not row 14. `chromeF0`/`ivVignetteRadius` `preset=0` are zero-init seeds (row 14 does not touch them).
**Missing**: `pbrIblAmbientWeight` (`main_config.cpp:2176`, would print `preset=0.0000 explicit=0.3500 effective=0.3500`) — dropped by collision idx 37 with `presetown_14_dualPassBuilding`. Also `stateBaselineEnable`, `defaultCbShaderHygiene`, `ssaoEnable` ([IniOverride] calls at `2454`/`2457`/`1941`) were dropped (`ssaoEnable` equal to preset anyway).

### 1.4 `[Config]`
```
52:  Config: pipeline=0 buildingPipe=3 vehiclePipe=10 colorFilter=8 pipelineOverride=-1 colorFilterEnable=1
63/763: [Config] unknown INI key [SkyGfx] ragdollEnable = 1
65/765: [Config] resolved bp=3 vp=10 cf=8 grade=1
```
`[Config] resolved` line only reports bp/vp/cf/grade — no perf keys (ssao/smaa/bloom/godrays/radiosity) in the resolved receipt.

### 1.5 `[IVDeadKey]`
`ivSaturation`, `ivCurves`, `ivWater`, `ivShadows`, `ivPeds`, `ivWeather` — all stored, no render consumer (documented dead keys).

### 1.6 `[UISkin]`
```
112-116: radar hook installed ... ring-plane hook skipped reason=wrong_site_disabled ... compass hook installed
766:  [UISkin] radar cfg square=-1 overlay=-1 compass=-1
2809: [UISkin] radar draw mode=square src=mask zw=0 zt=0 atest=5 alpha=1 cull=1 RT=... VP=1920x1080@0,0
2810: [UISkin] radar accom overlay=off compass=off
2811: [UISkin] radar overlay=off src=radardisc
2812: [UISkin] radar compass=off src=north
```
`[UISkin] customSkinning=%d ui_preset="%s"` (`main_config.cpp:636`) is **not in the log** — `dbglog_first("UISkin")` collided (idx 49 with `iniovr_ivVignetteRadius`). Effective `customSkinning=1`, `ui_preset="V"` from INI; `draw mode=square` confirms the V auto-square path (`ui_radar_square=-1`).

### 1.7 `[Tonemap]`
```
1241: [Tonemap] cutscene exposure clamp: sceneExp 1.500 -> 1.000 (timecyc not authoritative in cutscenes)
1242: [Tonemap] TC sceneLuma=0.000 ... cutscene=1 interior=1
1243: [Tonemap] VAL exp=0.898 toe=0.283 bl=0.0020 ct=1.15 br=0.070 lift=0.012 curve=0.20 night=0.00 nfloor=0.00
1244: [Tonemap-L1] ... sceneExp=1.000 exp=0.90 auto=0 minE=0.150 maxE=0.269 key=1.00 toe=0.28 tint=(0.95,0.95,0.95)
1245: [FX] TonemapLUT enable: operator=2 ps=01A8F438 (operator 0 = filmic)
```
- `operator=2` accepted and active (ACES 2.0 LUT pass at 01A8F438).
- `auto=0` matches `tonemapAutoExposure=0`.
- `maxE=0.269` matches `tonemapMaxExposure=0.269`.
- **`minE=0.150` does not match `tonemapMinExposure=0.054`** — consumer floor `max(0.15f, min(v,1.0f))` at `postfx_colourfilter_modern.cpp:350-351` (applied at :352, :372, :437). See §4 fix 3.

### 1.8 Other resolved evidence
```
74:   [ShadowContract] off: shadowContractEnable=0 shadowMode=1
777:  [Shadows] mode=1 (legacy) from ini=1 contract=0
1206: [BloomInfo] cutscene=1 bloomEnabled=1 passRuns=0 threshold=1.25 intensity=0.50 quality=2
1209: [PF] FX pre-tonemap group: SunShafts->DOF->Bloom (gates: 0/0/1)
1252: DrawHeightFog enter     1253: DrawGodRays enter
1259: [RadOut] path=PS int=35 lim=0 fpass=2 rpass=4 iter=4 ... work=2048x2048 fb=2048x2048
2825: [GodRaysOut] ... c1=(0.0025,0.97,0.75,1.00) c2=(20) gain=0.038 ...
2602: [wx_amb] alt timecyc DISABLED (altTimecycEnable=0) - vanilla ambient in use
1305: [DepthPrepass] quarter-res depth 480x270 (screen 1920x1080)
```
`[RadOut] path=PS` is the **Shader radiosity** pixel-shader route (`postfx_radiosity.cpp:338`), not the PS2 path — confirms `vcsTrails` resolved to 0.

---

## 2. Perf-relevant keys: INI vs resolved

| key (skygfx.ini line) | INI | resolved / evidence | source read (main_config.cpp) | verdict |
|---|---|---|---|---|
| pbrAmbientFloor (:216) | 0.150000 | `floor=0.150` (SysDump); `rawAmb=(0.150,...)` | :2171 default 0.0f, **no clamp** | ok value; no clamp |
| pbrIblAmbientWeight (:217) | 0.350000 | `iblAmbW=0.35` (SysDump) | :2172 default 0.5f, clamp [0..2] :2175 | ok; receipt dropped (collision) |
| dofEnable (:118) | 0 | pre-tonemap gate DOF=0 (`[PF] gates 0/0/1`) | :2626 default 0 | ok |
| bloomIntensity (:53) / bloomThreshold (:56) | 0.500000 / 1.250000 | `[BloomInfo] intensity=0.50 threshold=1.25` | :2642 def 0.8f; :2640 def 1.0f; only `<0` clamp | ok; defaults drift |
| motionBlurStrength (:199) | 0.001500 | `[PostFX] ColourFilter_switch ... motionBlur=1`; armed in WfStage | :1960 default = preset-seeded `c->motionBlurStrength` (ULTRA = 0.4, :1394); consumer clamp [0..1] `postfx_temporal.cpp:944` | ok (effectively off — tiny) |
| godRaysExposure (:122) | 0.002500 | `[GodRaysOut] c1=(0.0025,...)`; 1 draw in 96 s (sun on-screen 02:14:44) | :2208 default = `c->godRaysExposure` (zero-init 0) | ok; self-fallback default |
| heightFogDensity (:133) | 0.002500 | `hfog=1` (SysDump), `DrawHeightFog enter` | :2198 default = `c->heightFogDensity` (zero-init 0); consumer [0.0015 default, cap 0.004] `postfx_atmos.cpp:170-171` | ok |
| edgeSmooth (:116) | 0 | `edge=0` (SysDump) | :1586 → `edgeSmoothEnable`; 0/1 pin :1587 | ok |
| shadowMode ([Shadows] :55) | 1 | `[Shadows] mode=1 from ini=1`; `[ShadowContract] off` | :2661 default 1, clamp 0..3 | ok |
| ssaoEnable (:264) | 1 | `ssao=1`, `DrawSSAO_Overhaul enter` | :1939 **preset-owned** (row 14 = 1) | ok; user INI toggle ignored while gamePreset=14 |
| smaaEnable (:258) | 1 | `smaa=1`, `[SMAA-DIAG] preset=2` | :1955 **preset-owned** (row 14 = 1) | ok; user INI toggle ignored while gamePreset=14 |
| radiosity (:237) | Shader | Shader PS path (`[RadOut] path=PS`) | :1858 map `Shader`→1, **preset-owned** (row 14 = 1 = Shader) | ok; receipt dropped (collision) |
| tonemapOperator (:303) | 2 | `[FX] TonemapLUT enable: operator=2` | :2635 default 0, clamp 0..5 | ok |
| tonemapAutoExposure (:295) | 0 | `[Tonemap-L1] ... auto=0` | :1655 default `legacyIni ? 0 : 1` | ok |
| tonemapMinExposure (:302) | 0.054000 | **`minE=0.150`** | :1658 default 0.5f; loader clamp [-0.5..0.5] :338 | **CLAMPED at consumer** (0.15 floor) |
| tonemapMaxExposure (:301) | 0.269000 | `maxE=0.269` | :1661 default 1.0f; clamp [-0.5..1.0] | ok |
| altTimecycEnable (:48) | 0 | `[wx_amb] alt timecyc DISABLED` | :2420 default 0 | ok |
| ui_radar_square/overlay/compass (:338/:340/:342) | -1 / -1 / -1 | `radar cfg square=-1 overlay=-1 compass=-1` | :2505-2507 default -1, clamp -1..1 :213-215 | ok |
| (extra) radiosityRenderPasses (:243) | 4 | `[RadOut] rpass=4 iter=4` | :1867 default **1** | explicit; default drift (perf) |
| (extra) ssaoSampleCount (:262) / ssaoBlurPasses (:259) | 16 / 2 | SSAO running | :1945/:2221 defaults 16/2 | ok |
| (extra) ssaoTemporalEnable (:261) | 0 | off (no temporal SSAO pass) | :2219 default non-legacy **1** | explicit; default drift |
| (extra) profilerEnable (:231) | 0 | `[Profiler] OFF (profilerEnable=0)` | :2622 default **1** | explicit; default drift (perf) |

Not logged at startup: no resolved receipt for bloom/godrays/heightfog/dof/radiosity/tonemap config (`[Config] resolved` only bp/vp/cf/grade); first numeric evidence is the first-frame FX log.

---

## 3. Stale / unknown / duplicate / dead keys

### 3.1 Unknown-key warning (all logs)
`[Config] unknown INI key [SkyGfx] ragdollEnable = 1` — skygfx_dbg.log:63, :763; also in `skygfx_dbg_2026-12-26_012006.log` (:62,:766), `_020206.log` (:62,:757), `_020250.log` (:63), `_021404.log` (:63). No other unknown key in any current log.

- No `cfg.get`/`cfg.set`/reader for `ragdollEnable` in `src/` or `shaders/` (grep empty; ragdoll code in this tree reads no INI key).
- Detection: `main_config.cpp:2705-2739`; known set = `cfg.readKeys` + `kExternalKeys[]` at `:2710-2716` (`debugOverlay`, `enableNormalMaps`, `forwardPlusFallback`, `stochastic`).
- `saveConfigTo` merges into the existing file (`:3221-3223`), so the key survives forever and warns on every load.

### 3.2 Retired-but-not-external keys (latent unknown warnings)
Comments say these are "accepted but ignored", but their `cfg.get` calls are commented out, so they are **not** in `readKeys` and would be reported as unknown if present in a user INI:
- `normalBufferOffset`, `normalBufferScale` (`main_config.cpp:1970-1974`, `:2293-2296`)
- `sssPostProcessThreshold` (`:2232-2238`)
- `ps2grassFiles` (`:1715`)
None present in the live INI today. `normalBufferOffset`/`normalBufferScale` are also no longer written by `saveConfigTo` (`:3512-3513`).

### 3.3 Duplicate aliases across sections (live INI)
`iniGet2()` (`main_config.cpp:923-926`): section value wins, `[SkyGfx]` is only a fallback. `saveConfigTo` writes only the primary section, so `[SkyGfx]` copies are dead and never cleaned.

| key | [SkyGfx] (line) | section copy (line) | effective | note |
|---|---|---|---|---|
| **ambientMult** | 0.985000 (:73) | [Ped] 1.000000 (:33) | **1.000000** | **value conflict** — [SkyGfx] 0.985 is dead; also nothing in `src/render` reads `ambientMult` (ini-audit-1: DEAD field) |
| ambientClampEnable | 1 (:71) | [Ped] 1 (:31) | 1 | dead dup |
| ambientFloor | 0.102000 (:72) | [Ped] 0.102000 (:32) | 0.102 | dead dup |
| defaultCbShaderHygiene | 1 (:110) | [Core] 1 (:2) | 1 | dead dup |
| stateBaselineEnable | 1 (:280) | [Core] 1 (:3) | 1 | dead dup |
| texAlphaClassify | 1 (:293) | [Effects] 1 (:13) | 1 | dead dup |
| transparencyEnable | 0 (:307) | [Ped] 0 (:34) | 0 | dead dup |

Other legacy aliases that are by-design fallbacks (only read if the new key is absent): `uiPreset` (for `ui_preset`, :2501), `stochastic` (for `noiseDetail`, :2431), `ivMode` (for `ivGradeEnable`, :2025), `Race`/`World` keys in `[SkyGfx]` (:2515-2529), `[SkyGfx]` `ivBuilding/ivVehicle/ivColorFilter/ivTone` (via `readint2`, :2070-2073). Live INI has `noiseDetail=1` + `stochasticTexturing=1` both saved (two persisted names for the same feature; `stochasticTexturing` also feeds `c->stochastic` at :1567).

### 3.4 Dead / inert keys present in live INI
- `ivSaturation`, `ivCurves`, `ivWater`, `ivShadows`, `ivPeds`, `ivWeather` — logged `[IVDeadKey]`, parsed+saved, no shader consumer.
- `[Effects]` stack (`effectsEnable=0`, `fireFx*`, `smokeFxEnable=0`, `emberFxEnable=0`) — documented inert (`main_config.cpp:2466-2468`).
- `[Shadows]` surface mostly inert except `shadowMode` (→ `Shadows_ConfigureFromIni`, log:777), `shadowStencilVolumes`; `shadowPed`/`shadowVehicle`/`shadowStatic`/`shadowFilterQuality`/`shadowDarkness`/`shadowBlendMode`/`shadowDecalPass`/`shadowBias*` have no/limited consumers (see `ini-audit-1.md`).
- `smaaPreset` preset column is written to `_reserved_smaaPreset` (`presets.cpp:60-63`) — dead; live SMAA internal preset is 2 (log:889) while row 14 says 3.

### 3.5 Read-only-fallback vs saved check (whole parser cross-check)
Script compared every `cfg.get`/`readint2`/`readfloat2`/`iniGet2` against every `cfg.set` in `main_config.cpp`:
- **Genuine read-not-saved**: none (all `READ but NOT SAVED` hits are aliases/fallbacks/commented lines above).
- **Genuine saved-not-read**: none (all hits are comment keys `; ...` written with `cfg.set(sec, "; ...", "")`).
- Keys read elsewhere only: `debugOverlay` (`debugmenu_ui.cpp:1609`), `forwardPlusFallback` (`forwardplus.cpp:162`) — both seeded in `kExternalKeys`.

---

## 4. Defaults drift: fresh INI vs live INI vs parser defaults

Fresh-INI block: `main_config.cpp:2741-2928`. Existing-INI `ADD_IF_MISSING` block: `:2929-3117`. Live INI is a fully materialised save (`legacyCompat=0`, non-legacy path).

| key | fresh INI writes | parser default (no key) | live INI | drift / risk |
|---|---|---|---|---|
| profilerEnable | **not written** | **1** (:2622) | 0 | **fresh install enables profiler** (menu default 1, `menu_core.cpp:135`) — perf |
| radiosityEnable | not written | **0** (non-legacy, :1997) | 1 | radiosity post pass off on fresh; menu default 1 (`menu_core.cpp:83`) |
| radiosityAO | not written | 0 (:1998) | 1 | fresh loses AO gate |
| radiosityRenderPasses | not written | 1 (:1867) | 4 | live is 4× the composite iterations (`[RadOut] iter=4`) |
| radiosityIntensity / FilterPasses | not written | 35 / 2 (:1868/:1866) | 35 / 2 | match |
| tonemapAutoExposure | not written | **1** (non-legacy, :1655) | 0 | opposite exposure mode |
| tonemapMinExposure | not written | **0.5** (:1658) | 0.054 | live value is then floored to 0.15 by consumer |
| tonemapMaxExposure | not written | 1.0 (:1661) | 0.269 | |
| tonemapOperator | not written | 0 (:2635) | 2 | |
| tonemapAdaptSpeed | not written | 0.12 (:1656) | 0.618 | |
| bloomEnable / Threshold / Intensity / Quality | not written | 0 / 1.0 / 0.8 / 2 (:2637-2642) | 1 / 1.25 / 0.50 / 2 | live bloom on |
| godRaysEnable | not written | `c->godRaysEnable` = zero-init **0** (:2207) | 1 | self-fallback class |
| godRaysExposure/Density/Decay/Weight/Samples | not written | self-fallback → **0** (:2208-2212) | 0.0025 / 0.75 / 0.97 / 1.0 / 20 | same zero-init class (consumer substitutes 0.84 density / 20 taps) |
| heightFogEnable | not written | self-fallback → **0** (:2197) | 1 | |
| heightFogDensity/falloff/… | not written | self-fallback → **0** (:2198-2204) | 0.0025 / 0.8 | consumer substitutes 0.0015 density / 0.1 falloff if ≤0 |
| pbrAmbientFloor | not written | 0.0 (:2171) | 0.15 | existing-INI ADD_IF_MISSING writes "0.0" (:3039); menu reset 0.0 (`menu_core.cpp:106`) |
| pbrIblAmbientWeight | not written | 0.5 (:2172) | 0.35 | ADD_IF_MISSING "0.5" (:3040) |
| ssaoTemporalEnable | not written | 1 (non-legacy, :2219) | 0 | |
| ssaoBlurPasses | not written | 2 (:2221) | 2 | |
| normalBufferEnable | not written | 1 (non-legacy, :1969) | 0 | |
| velocityBufferEnable | not written | 1 (:1966) | 1 | |
| sssEnable | not written | 1 (non-legacy, :2270) | 0 | |
| motionBlurEnable | **0** (:2795) | preset-seeded (ULTRA 1, :1393) | 1 | fresh writes 0; live 1 |
| motionBlurStrength | **0.4** (:2796) | preset-seeded 0.4 (ULTRA) | 0.0015 | fresh is 267× live |
| smaaEnable | **0** (:2794) | seeded by preset | 1 | **fresh 0 is ignored** — row 14 owns smaaEnable=1 |
| ivGradeEnable | **0** (:2807) | seeded by preset | 1 | **fresh 0 is ignored** — row 14 owns ivGradeEnable=1 |
| pbrAmbientFloor / pbrIblAmbientWeight / tonemap* / bloom* / godRays* / heightFog* | not written, not ADD_IF_MISSING | — | present | existing INIs never receive these keys via the add-missing path |

Zero-init self-fallback class (`readX(..., c->field)` on a zero-initialised `Config configs[10]`, `main.cpp:64`) was already documented for SSAO (:2214-2218) and sun (:2283-2286); it still applies to `godRays*`, `heightFog*` (harmless while their enables default 0), `motionBlur*` (seeded only if `qualityPreset` runs a case), and `dof*` (uses literals, ok).

Preset-seed side effect: `qualityPreset=3` (ULTRA, skygfx.ini) seeds `envPower=128`, `envMapSize=512`, `envMapFarClipMult=2.0`, `ivDesaturation=.15`, `envFresnel=.4` before row 14; row 14 overrides `envMapSize=256` / `envMapFarClipMult=1.0`, INI overrides `envPower=20`. Consistent but two preset layers are active at once (`qualityPreset=3` + `gamePreset=14`).

---

## 5. Receipt-loss bug: `dbglog_first` 64-slot hash collisions

`src/skygfx.h:144-153`: `idx = hash(tag) % 64`, one static bool per slot, no stored tag → two different tags mapping to the same slot: the second is silently suppressed forever.

Confirmed collisions in this startup (idx = hash % 64):

| dropped receipt (idx) | collides with (fired earlier) |
|---|---|
| `presetown_14_dualPassGrass` (37) | `presetown_14_dualPassBuilding` (37) |
| `presetown_14_stencilShadows` (27) | `presetown_14_dualPassVehicle` (27) |
| `presetown_14_radiosity` (50) | `presetown_14_ps2ModulateGrass` (50) |
| `iniovr_pbrIblAmbientWeight` (37) | `presetown_14_dualPassBuilding` (37) |
| `iniovr_stateBaselineEnable` (33) | `presetown_14_neoWaterDrops` (33) |
| `iniovr_defaultCbShaderHygiene` (60) | `presetown_14_nightVision` (60) |
| `iniovr_pipeChainIntensity` (56) | `presetown_14_ps2ModulateBuilding` (56) |
| `UISkin` customSkinning/ui_preset (49) | `iniovr_ivVignetteRadius` (49) |
| `LegacyFaithful` (4) | `presetown_14_envMapFarClipMult` (4) |

Every one of these is missing from skygfx_dbg.log exactly as predicted. `[IniOverride]` coverage is also only 8 instrumented keys total (`envPower` :1610, `chromeF0` :1640, `ssaoEnable` :1941, `pipeChainIntensity` :1979, `ivVignetteRadius` :2062, `pbrIblAmbientWeight` :2176, `stateBaselineEnable` :2454, `defaultCbShaderHygiene` :2457); all other explicit overrides of preset-seeded values (`motionBlurStrength`, `bloomIntensity`, etc.) have no receipt.

---

## 6. Preset row 14 ownership audit

Column list (`skygfx.h` `PresetConfig`, `presets_table.cpp:98-131`) vs read sites in `readIniFile`:

| column | row 14 | ApplyPreset (`presets.cpp`) | `skipPresetOwned` read site (`main_config.cpp`) | covered |
|---|---|---|---|---|
| buildingPipe | PBR | :42 | :1527 (+ tags :1900) | yes |
| vehiclePipe | Modern | :43 | :1550 | yes |
| colorFilter | Modern | :44 | :1792 | yes |
| ps2ModulateGlobal | 0 | :46 | :1512 (+ cascade read :1569 `ps2ModulateBuilding`, :1710 `ps2ModulateGrass`) | yes |
| dualPassGlobal | 1 | :47 | :1514 (+ cascade read :1571, :1591, :1712, :1726, :1728) | yes |
| radiosity | 1 (Shader) | :48 | :1857 | yes (receipt dropped §5) |
| doRadiosity | 1 | :49 | :1847 | yes |
| vcsTrails | 0 | :50 | :1860 | yes (INI conflict) |
| pedShadows | 1 | :84 | :1753 | yes |
| stencilShadows | 1 | :85 | :1755 | yes (receipt dropped §5) |
| grainFilter | 1 (PC) | :51 | :1834 | yes |
| infraredVision | 0 (PS2) | :52 | :1830 | yes |
| nightVision | 0 (PS2) | :53 | :1832 | yes |
| ssaoEnable | 1 | :54 | :1939 | yes |
| smaaEnable | 1 | :56-57 | :1955 | yes |
| smaaPreset | 3 | :61 `_reserved_smaaPreset` | n/a | **dead column** |
| ivGradeEnable | 1 | :62 | :2020 (+ ivMode :2021) | yes |
| detailMaps | 1 | :64 | :1564 | yes |
| stochastic | 1 | :65 | :1566 | yes |
| doglare (sunGlare) | 0 | :66 | :1702 | yes |
| neoWaterDrops | 1 | :67 | :1889 | yes |
| envMapSize | 256 | :68 | :1669 | yes |
| envMapFarClipMult | 1.0 | :69 | :1678 | yes |

`PresetDivergentField` (`presets.cpp:105-151`) mirrors the same list, so `saveConfigTo` persists `gamePreset=CUSTOM` when a live edit diverges. Ownership is complete; the only observable ownership problems are:
- live INI `vcsTrails=1` conflicts with owned 0 (not rewritten until a save);
- fresh-INI writer writes `smaaEnable=0` and `ivGradeEnable=0` that the default preset ignores (`main_config.cpp:2794`, `:2807`);
- user INI edits to `ssaoEnable`, `smaaEnable`, `sunGlare`, `detailMaps`, `envMapSize`, `vcsTrails` etc. are silently ignored while `gamePreset=14` (by contract; to change them the user must set `gamePreset=-1`).

---

## 7. Fixes (file:line)

| # | file:line | fix |
|---|---|---|
| 1 | `src/core/main_config.cpp:2710-2716` | Add `"ragdollEnable"` (comment: retired key, no consumer) to `kExternalKeys[]` so the warning stops on old INIs; alternatively delete skygfx.ini:244. Also add `normalBufferOffset`, `normalBufferScale`, `sssPostProcessThreshold`, `ps2grassFiles` as retired keys (§3.2). |
| 2 | `src/core/main_config.cpp:2171` | Clamp `pbrAmbientFloor` to the menu range `[0..1]` (same as `pbrIblAmbientWeight` at :2175) and add it to the save clamps (:3227-3232). Today an out-of-range geographic value flows into `LiftAmbientToFloor` (`pipeline_ambient.cpp:727-732`). |
| 3 | `src/core/main_config.cpp:1658` / `:338-342` (clampTonemapExposureRanges) / `menu_settings.cpp:716` | Align loader/menu min range with the consumer floor `[0.15..0.5]` (`postfx_colourfilter_modern.cpp:350-351`), or persist the floored value. Live INI 0.054 is currently accepted, saved back, and silently rendered as 0.150 (`[Tonemap-L1] minE=0.150`). Loader default `0.5f` also equals the clamp ceiling — consider 0.15. |
| 4 | `src/skygfx.h:144-153` | Widen `dbglog_first` table (e.g. 256/512 slots) or store the tag pointer and linear-probe on mismatch; restores 9 dropped startup receipts (§5) including `[PresetOwn] radiosity`, `stencilShadows`, `dualPassGrass`, `[IniOverride] pbrIblAmbientWeight`, `pipeChainIntensity`, `[UISkin] customSkinning`, `[LegacyFaithful]`. |
| 5 | `src/core/main_config.cpp:2786-2807` | Fresh-INI block: do not write `smaaEnable=0` / `ivGradeEnable=0` (inert under preset 14); write the effective values or omit like `ssaoEnable` (:2786-2789). Also add `ADD_IF_MISSING` entries (existing-INI path :2929-3117) for `bloomEnable/Threshold/Intensity/Quality`, `tonemapOperator/AutoExposure/Min/Max/AdaptSpeed/KeyStrength`, `godRays*`, `heightFog*`, `pbrAmbientFloor`, `pbrIblAmbientWeight`, `dof*` so existing INIs get explicit keys instead of relying on drifting parser defaults. |
| 6 | `src/core/main_config.cpp:2622` (+ `menu_core.cpp:135`) | `profilerEnable` default 1 (read + menu reset) while fresh INI does not write the key → fresh installs run the pass/frame profiler. Either default 0 or write `profilerEnable=0` in the fresh block. Same pattern for `radiosityEnable` default 0 vs menu/fresh 1 (:1997, `menu_core.cpp:83`), `radiosityAO` (:1998) and `radiosityRenderPasses` default 1 (:1867 vs live 4). |
| 7 | `src/core/main_config.cpp:2207-2212`, `:2197-2204` | Replace self-fallback (`c->field`, zero-init 0) with the documented literals (godRays: 0 enable, exposure 0.0025/0.0034, decay 0.97/1.0, density 0.75/0.84, weight 1.0, samples 20; heightFog: falloff 0.8, density 0.0015) as already done for SSAO (:2214-2218) and sun (:2283-2286). |
| 8 | live INI / `[SkyGfx]` duplicates | Remove the dead `[SkyGfx]` copies `ambientMult=0.985` (:73 — conflicts with `[Ped]` 1.0), `ambientClampEnable`, `ambientFloor`, `defaultCbShaderHygiene`, `stateBaselineEnable`, `texAlphaClassify`, `transparencyEnable`; or make `saveConfigTo` delete/mirror them. `ambientMult` is also unread by render code (ini-audit-1). |
| 9 | live INI :317 / `presets_table.cpp:106` | `vcsTrails=1` is stale vs preset row 14 (0). Set to 0 in skygfx.ini; next `saveConfig` already writes the effective 0. |
| 10 | `src/core/main_config.cpp:3131` | Extend the `[Config] resolved` line (and add a one-shot config receipt) with ssao/smaa/bloom/godrays/heightfog/dof/radiosity/tonemap values so INI-vs-resolved compares don't need first-frame FX logs. |

---

## 8. Perf-risky values in the live config (ranked)

1. **Radiosity (Shader path)** — `radiosityEnable=1`, `radiosity=Shader`, `radiosityAO=1` (strength 0.5), `radiosityFilterPasses=2`, `radiosityRenderPasses=4` → `[RadOut] work=2048x2048 fb=2048x2048 iter=4` + 2 filter passes + AO texture fetch, every frame in world. Heaviest single item. (`radiosityRenderPasses=4` vs default 1 and `doRadiosity=1` preset-owned.)
2. **SSAO** — `ssaoEnable=1` (preset-owned), `ssaoSampleCount=16`, `ssaoKernelSize=16`, `ssaoBlurPasses=2`; `ssaoTemporalEnable=0` (saves temporal pass). Cannot be turned off via INI while `gamePreset=14`.
3. **SMAA** — `smaaEnable=1` (preset-owned), internal preset 2, temporal=1, 3 passes at 1920x1080; `velocityBufferEnable=1` but `SMAA Pass3 skipped: motion vectors unavailable (velTex=00000000 produced=0)` (log:1272) — velocity buffer is enabled in config yet produces no texture.
4. **Bloom** — `bloomEnable=1`, `bloomQuality=2`, threshold 1.25, intensity 0.50: gated pass runs in gameplay (`[BloomInfo] passRuns=0` only because frame 1 was a cutscene).
5. **God rays** — `godRaysEnable=1`, 20 taps, exposure 0.0025, gain cap 0.25. Cost gated by sun-on-screen; only 1 of 32 sampled frames drew (log:2825 `n=2/32`).
6. **Height fog** — `heightFogEnable=1`, density 0.0025 (consumer caps 0.004, scales ×0.05, max 0.15). One fullscreen pass.
7. **Motion blur** — `motionBlurEnable=1` but `motionBlurStrength=0.0015` (effectively imperceptible; consumer clamp [0..1]); the pass cost is paid for a near-zero effect.
8. **pbrAmbientFloor=0.15 / pbrIblAmbientWeight=0.35** — no perf cost; `rawAmb=(0.150,0.150,0.150)` shows the floor lifting every PBR draw's ambient.
9. Good (off): `dofEnable=0`, `sunShaftsEnable=0`, `fxaaEnable=0`, `sunShadowEnable=0`, `shadowMode=1` (legacy), `normalBufferEnable=0`, `pipeChainEnable=0`, `profilerEnable=0`, `depthPrepassEnable=0`, `gpuParticlesEnable=0`, `grassInstancing=0` (quarter-res depth prepass does run: log:1305, driven by SSAO/sun shadow, not `depthPrepassEnable`).
10. **Fresh-install trap**: `profilerEnable` default 1 and `ssaoTemporalEnable` default 1 (non-legacy) mean a brand-new INI runs the profiler and temporal SSAO that the live INI explicitly disables.

---

Fix type: audit | Duration: 2026-12-26T02:21:08Z | Files: docs/reports/config-audit-02h14.md
