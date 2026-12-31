# IV-mode settings audit - the full key surface and what can kill the process

Lane: read-only code walk + this one document.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Question: _turning IV mode ON makes the game turn off (silent vanish) - which setting
combination can kill it?_

Line numbers are from the working tree at audit time; the tree is being edited by other
lanes, so a line number may shift by a few. Every cited line is quoted in the text so it
stays findable after a shift.

Evidence classes used below:

| Class | Meaning |
|---|---|
| **[V]** | Verified in source in this tree |
| **[L]** | Log/dump-correlated (existing receipts in `docs/reports/`, not re-derived here) |
| **[H]** | Hypothesis - consistent with the evidence, not proven |
| **[M]** | Menu/UI only - no render consumer |

---

## 0. What "IV mode ON" actually changes

`ivMode` is not one switch. Turning it on (the `ivMode` row, `ivModeRowEdit` at
`src/core/menu_presets.cpp:155`) fans out into **five** independent mechanisms:

1. **The grade gate** - `DrawIVGrade()` runs when `IV_Sub(IV_TONE)` is true
   (`src/render/postfx.cpp:4727 if(!IV_Sub(IV_TONE)) return;`; call site `:7015`).
2. **The IV building shader swap** - inside the PS2 building callback,
   `bool wantIVBuilding = IV_Sub(IV_BUILDING) != 0;` and
   `bool ivBound = wantIVBuilding && gtaivBuildingVS && gtaivBuildingPS;`
   (`src/render/buildingPipe.cpp:1520-1521`, bind at `:1658-1669`).
3. **The IV vehicle shader swap** - inside the PS2 vehicle callback,
   `const bool ivPath = IV_Sub(IV_VEHICLE) != 0;` (`src/render/vehiclePipe.cpp:309`,
   bind at `:334-407`, draw at `:562`).
4. **The pipe/filter preset** - `ivModeRowEdit` -> `IVMode_ApplyDefaults(config)`
   (`src/render/iv_mode.cpp:63-114`) writes `buildingPipe = BUILDING_GTAIV`,
   `vehiclePipe = CAR_GTAIV`, `colorFilter = COLORFILTER_GTAIV`, `preset = PRESET_IV_PC`,
   `dualPass* = 0`, `radiosity/doRadiosity = 0`, `ssaoEnable = 0`, `envMapSize = 256`,
   `ivMode = 1`.
5. **Pipeline re-derivation** - `derivePipelineFromPipes()` (`src/core/main_config.cpp:350-467`)
   sees the GTAIV pipes and sets `pipeline = PIPELINE_GTAIV`, which re-locks the pipes
   on the next INI read.

Note the asymmetry that the menu itself flags (`src/core/menu_sections.cpp:694-703`):
the grade runs on `ivMode` alone, while the shader swaps run on `ivMode || pipe == GTAIV`.
Ticking only the raw `menu_inject.cpp:123` toggle writes `ivMode` directly and does
**not** apply the preset, so grade-on-over-PS2-pipes is a legal reachable state.

The four IV shader consumers (`buildingPipe`, `vehiclePipe`, `postfx`, plus the façade)
each include `iv_mode_modular.h` through `__has_include`
(`buildingPipe.cpp:28-33`, `vehiclePipe.cpp:37-42`, `postfx.cpp:4103-4116`), so the
per-subsystem overrides are live in this tree - the local fallbacks in those files are
dead code here.

---

## 1. Key table - every IV setting

19 IV-named keys: 11 in `[SkyGfx]`, 8 in `[GTAIV]`. `pipeline` and `preset` are derived
fields the mode rewrites; `buildingPipe`/`vehiclePipe`/`colorFilter` are the pipe keys it
overwrites. Defaults are the shipped first-run values (`src/core/main_config.cpp:2174-2183`,
`2276-2297`) or the parse default.

### 1a. `[SkyGfx]` grade keys

| # | Key | Default | Consumer (file:line) | Effect | Can it crash/hang when IV is ON? |
|---|---|---|---|---|---|
| 1 | `ivMode` | family default: `1` if `pipeline == GTAIV`, else `0` (`main_config.cpp:1539`) | `postfx.cpp:4727` (grade gate), `buildingPipe.cpp:1520`, `vehiclePipe.cpp:309` (shader swaps via `IV_LegacyActive`), `iv_mode_modular.cpp:67` | master: grade + IV shader swaps + `ivModeRowEdit` preset apply | **Yes, indirectly.** It is the gate that puts the IV vehicle branch and the grade on screen. Alone it changes no pipe; combined with the IV pipes (what the row does) it is the entry to every kill path below. |
| 2 | `ivDesaturation` | `0.15` (`main_config.cpp:2175`; also preset seed `:1081`) | `postfx.cpp:4844 float ds = config->ivDesaturation;` -> c0.y | grey wash, `saturate(desat*0.5)` in the PS | No. Shader-saturated; unbounded INI value only changes colour. |
| 3 | `ivGamma` | `1.0` | `postfx.cpp:4843 float gm = (config->ivGamma > 0.05f) ? config->ivGamma : 1.0f;` -> c0.z | midtone curve | No - guarded to `1.0` when `<= 0.05`. Negative/NaN via `std::stof("nan")` survives the guard only as NaN (`NaN > 0.05` is false -> 1.0). |
| 4 | `ivSaturation` | `0.3` (`:1083`) | **none** - `postfx.cpp:4592-4595` documents no shader consumer; row is marked `[dead]` (`menu_settings.cpp:945`) | nothing | No - **[M]** dead field. |
| 5 | `ivCurves` | `1.0` (`:1084`) | **none** - same as above (`menu_settings.cpp:948`) | nothing | No - **[M]** dead field. |
| 6 | `ivVignetteIntensity` | `0.15` | `postfx.cpp:4845 float vi = config->ivVignetteIntensity;` -> c1.x; zeroed when the vignette bit is off (`:4850`) | corner darkening | No by itself. |
| 7 | `ivVignetteRadius` | `0.70` | `postfx.cpp:4857 config->ivVignetteRadius,` -> c1.y - **uploaded even when the vignette stage is masked off** (`:4850` only zeroes intensity: `// radius/contrast stay: rcp(0) would be inf`) | vignette falloff; the PS does `rcp(radius)` | **Yes, bad-constant class.** The menu range is `0.0f..2.0f` (`menu_settings.cpp:953`) and the INI read is unclamped (`main_config.cpp:1555`). `0` -> `rcp(0)` = inf -> `inf * 0` = NaN when intensity is 0 -> NaN propagates to the frame (black), not a process kill. |
| 8 | `ivVignetteContrast` | `1.5` | `postfx.cpp:4858` -> c1.z | edge hardness | No - same inf-family as radius only through radius. |
| 9 | `ivBloomIntensity` | `0.05` | `postfx.cpp:4846 float bl = config->ivBloomIntensity;` -> c1.w, zeroed when the bloom bit is off (`:4851`) | bloom weight | No. |
| 10 | `ivExposure` | `2.5` | `postfx.cpp:4842 float ex = (config->ivExposure > 0.01f) ? config->ivExposure : 1.0f;` -> c0.x | exposure | No - guarded. |
| 11 | `ivGradeMask` | `0x7F` (`main_config.cpp:1573`) | `postfx.cpp:4625-4629 ResolveIvGradeMask` -> `IVGradeEffectiveMask` (`:4664`) | per-stage bits: 0 exposure, 1 desat, 2 gamma, 3 vignette, 4 bloom, 5-6 reserved | **Bad-constant class, not a kill.** `ResolveIvGradeMask` maps `0` to `IVG_ALL` (`:4628 return m ? m : IVG_ALL;`) - so the menu's **"IV Off" preset, which writes mask 0** (`menu_presets.cpp:1224`), resolves to *all stages on*. The vignette bit off still leaves radius/contrast uploaded. |

### 1b. `[GTAIV]` subsystem keys (parsed at `main_config.cpp:1565-1572`, clamped to -1/0/1 by `clampIvSub` `:807-814`)

| # | Key | Default | Consumer (file:line) | Effect | Can it crash/hang when IV is ON? |
|---|---|---|---|---|---|
| 12 | `ivBuilding` | `-1` | `IV_Sub(IV_BUILDING)` -> `buildingPipe.cpp:1520` | forces the IV building swap on/off inside the PS2 building callback | **Hazard carrier.** `1` with `buildingPipe = PS2` runs the IV shader pair under a non-IV pipe; `0` with `BUILDING_GTAIV` runs PS2 shaders under the IV pipe. Needs `gtaivBuildingVS && gtaivBuildingPS` (otherwise PS2 fallback, `:1653-1655`). |
| 13 | `ivVehicle` | `-1` | `IV_Sub(IV_VEHICLE)` -> `vehiclePipe.cpp:291` (c28) and `:309` (`ivPath`) | forces the IV vehicle swap on/off inside the PS2 vehicle callback | **Hazard carrier - strongest.** `1` with `vehiclePipe = CAR_PS2` reproduces the IV PS + PBR VS pairing without IV mode/grade. `0` does **not** remove the `CAR_GTAIV` dispatch (that is `vehiclePipe`, `:3592-3595`), so it is not a clean A/B for the vehicle path. |
| 14 | `ivColorFilter` | `-1` | `IV_Sub(IV_COLORFILTER)` -> `postfx.cpp:6521` in `cfPassGTAIV` | `1`/follow keeps the IV bypass (unbinds shaders/textures `:6523-6526`); `0` runs the generic `ColourFilter` instead (`:6530`) | No direct kill. It changes whether shaders are left unbound for the passes that follow. |
| 15 | `ivWater` | `-1` | **only** `iv_mode_modular.cpp` (`IV_LogReceipt`) | nothing | No - **[M]** no render consumer anywhere (`grep ivWater` finds only config/save/menu/façade). |
| 16 | `ivTone` | `-1` | `IV_Sub(IV_TONE)` -> `postfx.cpp:4727` | forces the grade on/off independently of `ivMode` | **Hazard carrier.** `1` + `ivMode = 0` runs `DrawIVGrade` with no IV pipes (the camera End/Begin path below); `0` + `ivMode = 1` turns the grade off under IV pipes. |
| 17 | `ivShadows` | `-1` | **only** `iv_mode_modular.cpp` | nothing | No - **[M]** no render consumer. |
| 18 | `ivPeds` | `-1` | **only** `iv_mode_modular.cpp` | nothing | No - **[M]** no render consumer. |
| 19 | `ivWeather` | `-1` | **only** `iv_mode_modular.cpp` | nothing | No - **[M]** no render consumer. |

### 1c. Derived / rewritten fields

| Field | Written by IV ON | Consequence |
|---|---|---|
| `pipeline` | `derivePipelineFromPipes` `main_config.cpp:350-467` (rule 1 `:377-378`), `IV_ApplyPipeline` `iv_mode_modular.cpp:174` | `pipeline = PIPELINE_GTAIV` re-locks the pipes on every reload |
| `preset` | `iv_mode.cpp:71 c->preset = PRESET_IV_PC;` | Style combo jumps to IV PC |
| `buildingPipe` / `vehiclePipe` / `colorFilter` | `iv_mode.cpp:65-67` | routes building+vehicle to the PS2 callbacks (`buildingPipe.cpp:3817-3821`, `vehiclePipe.cpp:3592-3595`) |
| `envMapSize` | `iv_mode.cpp:112 c->envMapSize = 256;` | env FB recreated at the next capture (`envmap.cpp:1081-1091`, recreate at `:172-201`) |

---

## 2. Ranked: the ways IV-ON can kill the process

Ranked by evidence strength for a **process death**, not by visual severity.

### K1 - The IV vehicle draw: IV pixel shader paired with the PBR vertex shader, on a pipe third-party vehicle mods also hook

**What the code does [V]:** the IV branch (`vehiclePipe.cpp:334-407`) binds
`RwD3D9SetVertexShader(vehiclePBRVS)` together with `vehBindPS(gtaivVehiclePS, "iv_vehicle_ps")`
(`:349-351`) - a frozen IV PS paired with a VS it was never compiled against - sets
`c21 = 0` (`:354`), halves `c19` (`:398-401`) and then draws:
`:562 D3D9RenderDual(config->dualPassVehicle, resEntryHeader, instancedData);`
The `[VehIVpost]` receipt at `:563` is emitted **only if the draw returns**.

**Evidence it is the death site [L]:**
- `docs/reports/logdiss-10-deaths.md:39-41` - three runs (S1-S3), all "VANISHED
  (silent)", no dump, no `[PROBE] TERM/FAILFAST`, no `[HANG]`, and in every one
  `[VehIV] frame=...` is the **last own line**; `docs/reports/crash-window-logs.md:49-51`
  shows the same tail (`physically: [VehIV]` then silence 7 s before the capture).
- `docs/reports/iv-dump-forensics.md:6-12, 415-423` - 47 new dumps, all
  `0xC0000005` in `Renewed120.asi+0xD41D` (`mov eax,[eax+0x18]`, `EAX=0x11`) reached
  from the `DrawFinalEffects`/PostFX path, **with IV mode active** (`pipeline=4,
  ivMode=1, vehiclePipe=9`); the author's own ranked hypothesis #2 is "IV-mode
  vehicle-pipeline data mismatch feeds Renewed the bad pointer" (medium
  confidence), and the AVs are *caught*, while the process later dies silently.
- `vehiclePipe.cpp:3592-3595`: `case CAR_GTAIV:` still dispatches to the PS2
  callback - IV mode is the legacy PS2 vehicle path plus an IV shader swap, which
  is exactly the path vehicle mods hook.

**Why a kill and not a crash dialog [H]:** the faulting AVs are swallowed by the
first-chance VEH path (they are dumped, not fatal), and the final death has no
exception record (the fail-fast hook was not installed in those sessions -
`logdiss-10-deaths.md:89-90`). Accumulated handled AVs + corrupted state, or a
fail-fast/heap-corruption death, both leave exactly this trace.

**Discriminating tests (in order of cleanliness):**
1. `vehiclePipe = CAR_PS2` (or `CAR_MODERN`) with `ivMode = 1` - keeps the grade and
   the IV building swap, removes the IV vehicle branch. If the vanish stops, it is K1.
2. `ivVehicle = 1` with `vehiclePipe = CAR_PS2` and `ivMode = 0` - forces the IV
   vehicle pairing with no grade. If it reproduces, the pairing (not the grade) is
   implicated. (`ivVehicle = 0` is **not** a valid A/B: the `CAR_GTAIV` dispatch
   still runs.)
3. `postfxDumpDebug = 1`: a `[VehIV] n=` without the matching `[VehIVpost] n=` proves
   the draw never returned (`vehiclePipe.cpp:553-554` documents this contract).
4. Remove `Renewed120.asi` and replay - the forensics doc's own next step
   (`iv-dump-forensics.md:429-431`). AVs gone but vanish persists => the pairing,
   not Renewed.

### K2 - `DrawIVGrade`: manual camera End/Begin around a private render-target copy, on the every-frame path

**What the code does [V]:** `postfx.cpp:4794 RwCameraEndUpdate(Scene.camera);` is
outside the SEH block; the copy is guarded (`:4804-4814`) and the `__finally` does
`RwCameraBeginUpdate(Scene.camera);` - whose return value is **not checked**.
The frame copy raster is a `D3DPOOL_DEFAULT` camera texture created at
`guardedCreateCameraTexture(w, h, camRas->depth, ...)` (`:4780`), destroyed on device
reset in `ReleaseDefaultPoolResources` (`:7453`).

**Why it is a kill candidate [V]/[L]:**
- If `RwCameraBeginUpdate` fails (device lost / reset in progress / raster not
  settable), the camera stays ended and the RW raster-context stack is unbalanced;
  the grade then draws and `CPostEffects::UpdateFrontBuffer()` (`:4886`) does another
  End/Begin pair - a pop on an unbalanced stack is a hard fault inside the RW driver.
- The death window in `docs/reports/crash-window-logs.md:161-166` is precisely a
  reset window (two `ReleaseDefaultPoolResources` events, `RESOLUTION CHANGE`, and an
  incomplete `ResetSwapChain` in the DXVK log at death). The grade is the only IV
  pass that both holds a default-pool RT and flips the camera every frame.
- Not kill-proof either way: the copy itself is fail-open (`:4815-4818`).

**Discriminating tests:**
1. `ivTone = 0` while `buildingPipe/vehiclePipe = GTAIV` (grade off, IV shaders on).
   If the vanish stops, K2; if not, K1 continues.
2. Alt-tab / change resolution / toggle fullscreen with IV ON - a reset while the
   grade is live. Repeated vanish on reset = K2.
3. Check the log for `DrawIVGrade: frame-copy raster create failed` and for a
   missing `[PostFX] IVGrade pixel shader created` line (`:4699`).

### K3 - NULL shader handles when an IV CSO is missing (frozen prebuilts)

**What the code does [V]:** all three IV bind sites guard NULL today -
`buildingPipe.cpp:1521` (`ivBound = ... && gtaivBuildingVS && gtaivBuildingPS`),
`vehiclePipe.cpp:336-348` (IV PS missing -> PS2 pair, draw skipped if that is missing
too), `postfx.cpp:4729-4731` (`EnsureIVGradePS` failure -> return).
`pipeline_shaders.cpp:370-376` loads `IDR_GTAIVVEHICLEVS/PS`, `IDR_GTAIVBUILDINGVS/PS`
and warns for the vehicle pair only.

**Why it still matters [V]:** `resources/Resource.rc:11-18` ships these as **frozen
prebuilts** (`GTAIVVehicle_vs/ps`, `GTAIVBuilding_ps` have no HLSL; `GTAIVBuilding_vs`
is the only rebuilt one), `*.cso` is gitignored and `docs/reports/deep-audit-build-docs.md:32,52`
records that a clean checkout cannot produce them. A build without them silently
degrades - and `vehiclePipe.cpp:520`'s legacy path (`vehBindVS(gtaivVehicleVS,...)`)
is the branch that used to bind NULL.
**Kill risk today: low** (guards), **historically real** (commit `e21b697` dropped
`IDR_GTAIVBUILDINGVS/PS` and produced the IV-only floating-white-squares artifact,
per `buildingPipe.cpp:1643-1652`).

**Discriminating test:** read `CreateShaders GTAIV vehicle handles: ...` /
`... building handles: ...` in `skygfx_dbg.log`; any `00000000` means the IV swap is
inert and the IV look is coming from the fallback, not the IV shaders.

### K3b - Third-party ASI state + IV shader state

Covered inside K1: the only new dump signature during IV mode
(`Renewed120.asi+0xD41D`, `iv-dump-forensics.md:381`) is in another module, reached
from the PostFX path. If the next replay excludes Renewed and the vanish persists,
this collapses back into K1/K2.

### K4 - The `ivMode` row's whole-`Config` snapshot + preset side effects

**What the code does [V]:** `menu_presets.cpp:161 s_preIvConfig = *config;` and
`:169 *config = s_preIvConfig;`. One snapshot max, but it restores **every** field,
including ones edited while IV was on (already flagged as a correctness bug in
`docs/reports/deep-audit-core.md:360`). `IVMode_ApplyDefaults` also writes
`envMapSize = 256` (`iv_mode.cpp:112`) and `preset = PRESET_IV_PC` (`:71`) at runtime.
**Kill potential [H]:** the env-map recreation is cadence-guarded
(`envmap.cpp:1081-1091`, recreate `:172-201`), so no UAF is proven; the snapshot is
POD so no double-free. Ranked here because a whole-struct restore across a config
slot switch or a runtime env-size change is the one state-level hazard in the row
itself.

**Discriminating test:** toggle IV ON then OFF after changing `envMapSize` or
switching config slots; compare `[EnvMap] envFB recreated` lines and whether the
config selector still reads the expected slot.

### K5 - NaN/Inf grade constants (unbounded sliders)

`ivVignetteRadius = 0` (menu range allows it, `menu_settings.cpp:953`; INI unclamped,
`main_config.cpp:1555`) -> `rcp(0)` in the IV grade PS even when the vignette stage is
masked off (`postfx.cpp:4850` zeroes intensity only). `std::stof` also accepts
`nan`/`inf` (`main_config.cpp:627-634`), and no IV slider is range-checked at parse.
**Kill potential: none proven** - NaN renders black/poisoned frames, not a process
exit. Included because it is the "mask producing a bad constant" case and a
one-line clamp would retire it.

---

## 3. Safe / unsafe matrix

Legend: **Safe** = no stability effect; **Visual** = wrong pixels only;
**Hazard** = code path that can fault/hang under the right device state;
**Kill** = process-death evidence exists.

| Combination | IV ON? | Stability | Evidence |
|---|---|---|---|
| `ivMode=0`, all `[GTAIV]` keys `-1` | off | Safe | baseline |
| `ivMode=1` alone (raw `menu_inject` toggle, no preset) | on | Visual | grade runs over whatever pipes are set; menu warns `menu_sections.cpp:696-697` |
| IV row ON (preset applied: pipes+filter+grade) | on | **Kill** (K1/K2) | `[VehIV]` tail `[L]`; 47 AV dumps `[L]` |
| `pipeline=GTAIV` in INI, `ivMode` absent | on | Hazard | `IV_ApplyPipeline` pins 1 (`iv_mode_modular.cpp:172-174`) |
| `pipeline=GTAIV` + explicit `ivMode=0` | shaders on, grade off | Hazard | legal per `main_config.cpp:1531-1539`; `ivVehicle` branch still runs |
| `vehiclePipe=CAR_GTAIV` + `ivVehicle=0` + `ivMode=1` | on | Hazard | IV branch off, but the PS2 callback dispatch (`:3592-3595`) unchanged |
| `vehiclePipe=CAR_PS2` + `ivVehicle=1` + `ivMode=0` | grade off, IV vehicle on | Hazard | pure shader-pairing repro (K1 test 2) |
| `buildingPipe=PS2` + `ivBuilding=1` | on | Hazard | IV building pair under a PS2 pipe (`buildingPipe.cpp:1520-1521`) |
| `colorFilter=GTAIV` + `ivColorFilter=0` | on | Visual | generic filter instead of bypass (`postfx.cpp:6527-6531`) |
| `ivTone=1` + `ivMode=0` | grade on | Hazard | `DrawIVGrade` without IV pipes (K2) |
| `ivTone=0` + `ivMode=1` + IV pipes | grade off | Visual | isolates the grade from K1 |
| `colorFilter=Modern` + `ivMode=1` + `tonemapPassPS` valid | on | Visual | double tonemap prevented by `IVGradeEffectiveMask` (`postfx.cpp:4669-4671`) |
| `colorFilter=Modern` + `ivMode=1` + `tonemapPassPS` NULL | on | Visual | `IVGradeTonemapOp` returns -1 (`:4651`) -> IV exposure+gamma stack on top of nothing |
| `ivGradeMask=0` (the "IV Off" grade preset) | on | Visual | resolves to all-on (`postfx.cpp:4628`); preset values are neutral so it only bites after the next edit |
| `ivVignetteRadius=0` (or `nan`/`inf` in INI) | on | Visual | `rcp(0)` (`postfx.cpp:4850,4857`) |
| `ivExposure<=0.01` / `ivGamma<=0.05` | on | Safe | neutral fallbacks (`:4842-4843`) |
| `ivWater/ivShadows/ivPeds/ivWeather` any value | any | Safe | no render consumer (table 1b #15,17,18,19) |
| `ivSaturation` / `ivCurves` any value | any | Safe | dead fields (table 1a #4,5) |
| IV grade + device reset / resolution change | on | Hazard | `s_ivGradeRas` release `postfx.cpp:7453`; reset window `[L]` `crash-window-logs.md:161-166` |
| IV vehicle draw with `Renewed120.asi` loaded | on | **Kill** | 47 dumps `iv-dump-forensics.md:381` `[L]` |
| `postfxDumpDebug=1` + IV ON | on | Hazard (slow) | `bldPSProbe` readback stall (`bld_receipts.cpp:533-618`), one per frame max |

---

## 4. Side findings (not kills, worth a ticket)

1. **`ivGradeMask = 0` is "all on", not "all off"** (`postfx.cpp:4628`). The grade
   preset combo's "IV Off" entry writes exactly 0 (`menu_presets.cpp:1224`), so the
   only reason it looks off is that the preset also writes neutral values. Any
   subsequent slider edit flips to Custom with mask 0 (= all stages on).
2. **The vignette radius is not gated with its stage.** `postfx.cpp:4850` deliberately
   keeps radius/contrast uploaded because of `rcp`, but that is exactly what lets a
   0 radius poison the output while the stage is off. Clamping radius to a floor at
   parse (or feeding `max(radius, 1e-3)`) retires K5.
3. **Four of the eight `[GTAIV]` subsystem keys have no consumer.**
   `ivWater`, `ivShadows`, `ivPeds`, `ivWeather` only appear in the façade receipt
   and INI round-trip. The menu presents them as working switches
   (`menu_settings.cpp:984-1002`).
4. **Two IV grade fields have no shader stage.** `ivSaturation`, `ivCurves` are
   stored, saved and shown, marked `[dead]` in the menu (`menu_settings.cpp:945-950`).
5. **Duplicate `ivMode` definition.** `skygfx.h:311` (legacy struct) vs `:490-498`
   (Config) - the plan `docs/plans/iv-mode-modular.md:255` already tracks this.
6. **`postfx.cpp` carries a dead local `IV_Sub`/`IV_IsActive` fallback**
   (`postfx.cpp:4105-4116`): `__has_include("iv_mode_modular.h")` is true in this
   tree, so the façade is used - but the fallback block silently diverges from the
   façade if the header ever moves (it resolves `IV_WATER/IV_SHADOWS` to `false`,
   the façade resolves them to `ivMode`).

---

## 5. Recommended test order for the vanish

1. Reproduce with `postfxDumpDebug=1`, note whether the last line is `[VehIV]`
   without `[VehIVpost]` (draw never returned) or a `PERF`/`[FrameTail]` line
   (death elsewhere).
2. `vehiclePipe=CAR_PS2`, `ivMode=1` - grade on, IV vehicle off.
3. `vehiclePipe=CAR_PS2`, `ivMode=0`, `ivVehicle=1` - IV vehicle pairing, grade off.
4. `ivTone=0`, IV pipes - IV vehicle on, grade off.
5. Remove `Renewed120.asi` with the original IV config - separates K1 from K3b.
6. Repeat 2-5 through one resolution change / alt-tab to also exercise the K2 reset
   window.

The config in which the vanish has been observed (`iv-dump-forensics.md:10`,
`logdiss-10-deaths.md:39-41`) is the full IV row: `pipeline=4, buildingPipe=2,
vehiclePipe=9, colorFilter=7, ivMode=1` - i.e. **every IV mechanism on at once**.
The audit cannot yet name a single key: the evidence pins the IV **vehicle draw** as
the last action, and the code shows the IV shader pairing plus a third-party hook on
the same path as the only new work in that frame.
