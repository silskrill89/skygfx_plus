# IV Mode Hardwiring Audit

Scope: `src/` (primary) and `shaders/` (where relevant). Read-only lane.
Grep terms: `ivMode, BUILDING_GTAIV, CAR_GTAIV, COLORFILTER_GTAIV, IVGrade,
ivDesaturation, ivGamma, ivVignette, ivBloom, ivExposure, ivSaturation,
ivCurves, neoCarpipe IV, GTAIVVehicle/GTAIVBuilding` shader handles.

## Headline numbers

- **340 matches in `src/` across 16 files** (grep of the term set).
- **Zero `IV`/`GTAIV` matches inside `neoCarpipe.cpp`** — the "IV uses the
  CarPipe class" note in `iv_mode.cpp:5/37` is historical; today the IV
  vehicle path is a **PS2-callback shader swap** (`vehiclePipe.cpp`), not
  CarPipe.
- `shaders/`: raw `IV` substring matched 87 lines, but most are English
  (`ADD**IV**E`, `MULTIPLICAT**IV**E`, `PERSPECT**IV**E`, `UN**IV**ERSAL`). The
  **genuinely IV-related shader files** are: `vs/GTAIVBuilding_vs.hlsl`,
  `ps/VehiclePaint_GTAIV.hlsl`, `ps/ColorFilter_CrossMix.hlsl`
  (`FilterGTAIV`), `ps/Water_Parallax.hlsl` (`main_iv`), `ps/GTA_SA_ModernColor.hlsl`
  (IV tonemap embedded in the *Modern* filter), plus the frozen
  `GTAIVBuilding_ps/vs.cso`, `GTAIVVehicle_ps/vs.cso`, `GTAIVForwardPlus_*.cso`.

16 files: `skygfx.h`, `presets.cpp`, `custom_mode.cpp`, `menu_inject.cpp`,
`xbox_mode.cpp`, `mobile.cpp`, `pc_patched_mode.cpp`, `ps2_mode.cpp`,
`iv_mode.cpp`, `pipeline_shaders.cpp`, `buildingPipe.cpp`, `vehiclePipe.cpp`,
`pipeline_ibl.cpp`, `postfx.cpp`, `main.cpp`, `debugmenu_ui.cpp`.

---

## 1. Full hit table

Owner key: **B**=building, **V**=vehicle, **CF**=colour-filter, **G**=IV post-grade,
**P**=pipeline derivation, **C**=config/INI, **M**=menu/UI, **PR**=preset/mode,
**W**=water, **TM**=tonemap, **IBL**=ibl. "Read kind": `mode` = reads
`config->ivMode`; `flag` = per-subsystem pipe/flag; `raw` = reads a slider value.

| file:line | owner | read kind | controls |
|---|---|---|---|
| skygfx.h:207 | V | flag | `CAR_GTAIV` enum |
| skygfx.h:217 | B | flag | `BUILDING_GTAIV` enum |
| skygfx.h:311 | C | raw | duplicate `int ivMode` (legacy struct) |
| skygfx.h:489-498 | C/G | mode+raw | `ivMode` + 9 grade sliders on `Config` |
| skygfx.h:1033 | CF | flag | `COLORFILTER_GTAIV = 7` |
| skygfx.h:1306 | V | flag | extern `gtaivVehicleVS/PS` |
| presets.cpp:26,62,64 | PR | flag | IV Xbox360 / IV PC presets (pipes+filter+ivMode) |
| presets.cpp:186 | PR | mode | default `ivMode=0` |
| presets.cpp:401 | PR | mode | `ApplyPreset` copies `p->ivMode` |
| iv_mode.cpp:6-45,59 | PR | flag | IV preset table (pipes, filter, ivMode=1) |
| iv_mode.cpp:65-67 | PR | flag | `IVMode_ApplyDefaults` sets building/vehicle/filter |
| iv_mode.cpp:71 | PR | flag | forces `preset = PRESET_IV_PC` |
| iv_mode.cpp:96 | PR | mode | sets `ivMode=1` |
| iv_mode.cpp:105-106 | G | raw | resets `ivSaturation/ivCurves` (dead fields) |
| custom_mode.cpp:23,64,131-140 | PR | mode+raw | custom preset defaults (ivMode=0, grade values) |
| xbox_mode.cpp:20,57,87-91 | PR | mode+raw | Xbox preset zeroes grade |
| mobile.cpp:20,57,87-91 | PR | mode+raw | Mobile preset zeroes grade |
| pc_patched_mode.cpp:21,58,88-92 | PR | mode+raw | PC patched preset zeroes grade |
| ps2_mode.cpp:20,60,91-95 | PR | mode+raw | PS2 preset zeroes grade |
| menu_inject.cpp:123 | M | mode | "GTA IV Mode" toggle → `&config->ivMode` |
| pipeline_shaders.cpp:14 | B | flag | extern `gtaivBuildingVS/PS` |
| pipeline_shaders.cpp:261-267,298-301 | B/V | flag | `makeVS/PS(IDR_GTAIV{VEHICLE,BUILDING}…)` + logs |
| buildingPipe.cpp:16-17 | B | flag | defs `gtaivBuildingVS/PS` |
| buildingPipe.cpp:1706,2195-2203,3494 | B | flag | comments / forward+ note / IBL combo note |
| **buildingPipe.cpp:2150** | **B** | **mode+flag** | `wantIVBuilding = ivMode \|\| buildingPipe==BUILDING_GTAIV` |
| buildingPipe.cpp:2151 | B | flag | `ivBound = wantIVBuilding && handles` |
| buildingPipe.cpp:2160 | B | flag | tree-wind CPU tilt gated on `ivBound` |
| buildingPipe.cpp:2277-2304 | B | flag | binds `gtaivBuildingVS/PS`, env-UV c0 fix, s1 diffuse |
| buildingPipe.cpp:2288-2296 | B | flag | logs missing IV shaders → PS2 fallback |
| **buildingPipe.cpp:4736** | **B** | **flag** | `case BUILDING_GTAIV:` falls through to **PS2 callback** |
| vehiclePipe.cpp:176-177 | V | flag | defs `gtaivVehicleVS/PS` |
| vehiclePipe.cpp:708 | V | flag | log label "GTAIV" vs "Switch" |
| vehiclePipe.cpp:1678 | V | flag | comment: entry before `D3D9RenderDual` |
| **vehiclePipe.cpp:1791** | **V** | **mode+flag** | `ivMode \|\| vehiclePipe==CAR_GTAIV` → c28 prelight fallback |
| **vehiclePipe.cpp:1806** | **V** | **mode+flag** | `ivPath = ivMode \|\| vehiclePipe==CAR_GTAIV` |
| vehiclePipe.cpp:1834-2021 | V | flag | IV VS/PS swap, c21=0, matCol halving, receipts, legacy fallback |
| **vehiclePipe.cpp:5402-5404** | **V** | **flag** | `case CAR_GTAIV:` → **PS2 callback** |
| pipeline_ibl.cpp:16 | IBL | flag | note: GTAIV buildings + Modern vehicles still need IBL stamp |
| postfx.cpp:1990 | G | mode | comment (trusted-size doctrine) |
| postfx.cpp:3777-3790 | G | raw | header: IV grade is the consumer of sliders |
| postfx.cpp:4180-4197 | G | raw | `EnsureIVGradePS` (embedded bytecode) |
| **postfx.cpp:4223** | **G** | **mode** | `if(!config->ivMode) return;` — the grade gate |
| postfx.cpp:4215-4222,4256-4260 | G | mode | throttle gate logs |
| postfx.cpp:4274-4349 | G | raw | frame-copy raster, c0/c1/c2 upload from sliders, draw |
| postfx.cpp:4332-4334 | G | raw | `c0={exposure,desaturation,gamma,0}` |
| postfx.cpp:4337-4342 | G | raw | `c1={vigI,vigR,vigC,bloom}` |
| postfx.cpp:5343,5536-5556 | P | mode | logs `derivePipelineFromPipes` inputs incl. `ivMode` |
| postfx.cpp:5817,5902-5910 | CF | flag | `COLORFILTER_GTAIV` = **bypass**, unbinds shaders |
| postfx.cpp:5956-5961 | G | mode | `PERF_SCOPE("IVGrade"); DrawIVGrade();` |
| postfx.cpp:6385,9635 | G | raw | grade frame-copy raster lifecycle |
| main.cpp:553,581-587,602,739 | P | mode | `derivePipelineFromPipes` doctrine comments |
| **main.cpp:617-619** | **P** | **flag** | rules: `bp==BUILDING_GTAIV` or `vp==CAR_GTAIV && bp∈{PS2,Xbox}` → `PIPELINE_GTAIV` |
| **main.cpp:674-698** | **P** | **mode** | re-derives `ivMode` **only when pipes changed** and nobody wrote ivMode |
| main.cpp:3675-3676 | P | flag | `PIPELINE_GTAIV` → sets building/vehicle GTAIV |
| main.cpp:3725-3728,3751-3754 | PR | raw | quality presets zero grade |
| main.cpp:3782-3788 | PR | raw | HIGH preset grade values |
| main.cpp:3833-3841 | PR | raw | ULTRA preset grade values |
| main.cpp:3882,3903,4109 | P | flag | INI name→enum maps (GTAIV building/vehicle/filter) |
| main.cpp:3916,4268-4270 | P/C | mode | INI `ivMode` read + family-aware default |
| main.cpp:4272-4280 | C | raw | INI read of 9 grade sliders |
| main.cpp:4871-4880 | C | mode+raw | `cfg.set` block (first-run defaults) |
| main.cpp:4972-4982 | C | mode+raw | `ADD_IF_MISSING` defaults |
| main.cpp:5357-5366 | C | mode+raw | save-back `cfg.set` |
| main.cpp:5742-5749 | C | mode+raw | X-macro of persisted IV keys |
| debugmenu_ui.cpp:68 | M | mode | comment: family-aware pipeline |
| debugmenu_ui.cpp:155-162 | M | raw | X-macro menu keys |
| debugmenu_ui.cpp:335-342 | M | mode+raw | DebugMenu bool + 8 slider widgets |
| debugmenu_ui.cpp:884 | M | mode | `RG_IVGRADE` gate bit "while ivMode=0" |
| debugmenu_ui.cpp:953-955 | M | raw | slider key list |
| debugmenu_ui.cpp:1095-1150 | M | mode+flag | `SyncIvModeFromPipeFamily` (menu pipe edits re-sync ivMode on family change) |
| debugmenu_ui.cpp:1184 | M | flag | IV style combo sets pipes GTAIV |
| debugmenu_ui.cpp:1198,1228-1248,1271 | M | mode | `ivModeRowEdit` snapshot/restore around the checkbox |
| debugmenu_ui.cpp:1655,1665 | M | mode | tooltips |
| debugmenu_ui.cpp:1696-1700 | M | mode | Main-pane "IV mode" row |
| debugmenu_ui.cpp:2240-2260 | M | mode+raw | Effects-pane mirror row + sliders |
| debugmenu_ui.cpp:2471-2494 | M | mode | switchboard pipe rows tooltips |
| debugmenu_ui.cpp:2854,2879,2909-2911 | M | raw | defaults table |
| debugmenu_ui.cpp:3106-3107 | M | mode | "IV grade off" hint |
| debugmenu_ui.cpp:3159-3173 | M | mode+flag | inconsistency warnings (family vs ivMode) |
| debugmenu_ui.cpp:3367 | M | mode | "advanced" key classification |
| debugmenu_ui.cpp:4540 | M | mode | `EF_IV_GRADE` enable state |
| debugmenu_ui.cpp:4911-4920,5000-5001 | M | mode | status labels |
| debugmenu_ui.cpp:5165 | M | mode | pipe-family snapshot |

Shader files (relevant subset):

| file | owner | controls |
|---|---|---|
| vs/GTAIVBuilding_vs.hlsl | B | IV building VS (rebuild of frozen cso) |
| ps/VehiclePaint_GTAIV.hlsl | V | IV/V vehicle paint PS |
| ps/ColorFilter_CrossMix.hlsl:20-21,103-104,154 | CF | `FilterGTAIV` branch (filterIndex 6) — **not** the live `COLORFILTER_GTAIV` path |
| ps/Water_Parallax.hlsl:1304-1414,1801 | W | `main_iv` / `WaterIV` water look |
| ps/GTA_SA_ModernColor.hlsl:89-162 | TM | IV filmic tonemap inside the *Modern* filter |

---

## 2. Subsystem ranking (safe to toggle independently → entangled)

1. **IV post-grade (postfx `DrawIVGrade`)** — *most independent*. Single gate
   `config->ivMode` at `postfx.cpp:4223`; consumes 7 sliders, self-contained
   full-screen pass. Could be keyed on its own `ivGradeEnable` with no other
   change.
2. **Water IV look** (`Water_Parallax.hlsl main_iv`) — *already independent*:
   it is a water preset entry, **not** driven by `ivMode` at all.
3. **Colour filter (`COLORFILTER_GTAIV`)** — independent enum, but today it is
   a **bypass** (`postfx.cpp:5902`). Selectable separately from `ivMode`.
4. **IBL stamp** (`pipeline_ibl.cpp`) — independent shared stamp; only
   *mentions* the GTAIV+Modern combo.
5. **Presets / mode files** (`iv_mode.cpp`, `presets.cpp`, `*_mode.cpp`) —
   write groups of fields together; entangled by construction but not by
   rendering.
6. **Menu / UI** (`debugmenu_ui.cpp`, `menu_inject.cpp`) — reflects and
   *re-derives* `ivMode` from pipe family; coupled to pipeline derivation.
7. **Vehicle pipe (`CAR_GTAIV`)** — `case` routes to the PS2 callback, then a
   swap inside it gated on `ivMode || vehiclePipe==CAR_GTAIV`. Entangled with
   PS2.
8. **Building pipe (`BUILDING_GTAIV`)** + **Pipeline derivation** — *most
   entangled*: `BUILDING_GTAIV` → PS2 callback + IV swap, and `ivMode` is
   co-owned by three writers (IVMode_ApplyDefaults, derivePipelineFromPipes,
   menu SyncIvModeFromPipeFamily).

---

## 3. The 8 subsystem groups

### G1. Building pipe (entangled)
- `BUILDING_GTAIV` is **not** a separate callback: `buildingPipe.cpp:4736`
  falls through to `BUILDING_PS2`. The IV look is a shader swap **inside the
  PS2 callback** at `2150-2304`, gated `ivMode || buildingPipe==BUILDING_GTAIV`.
- So "IV building" == PS2 geometry/lighting path + `gtaivBuildingVS/PS`.
- **Entangled item:** building-pipe selection vs PS2 fallback (they are the
  same code path). Missing handles → silent PS2 shaders (`2288`).
- Also couples to tree-wind (`2160` tilts because IV VS has no wind).

### G2. Vehicle pipe (entangled with PS2)
- `CAR_GTAIV` → `vehiclePipe.cpp:5404` calls `..._PS2`. Inside the PS2
  vehicle callback (`1708`), `1791/1806` decide `ivPath` and swap to
  `gtaivVehiclePS` + `vehiclePBRVS` (`1834-2021`).
- Same `ivMode || vehiclePipe==CAR_GTAIV` predicate as buildings (`2150`).
- **Entangled item:** vehicle-pipe selection vs PS2 callback (shared body);
  the frozen `GTAIVVehicle_vs.cso` is unusable (smeared UV) so the path pairs
  the IV PS with the PBR VS (`1820-1832`) and halves matCol (`1885-1888`).

### G3. Colour filter (independent, bypass)
- `COLORFILTER_GTAIV` (`skygfx.h:1033`) → `postfx.cpp:5902` **bypass**
  (unbind shaders, no grade). Independent of `ivMode`.
- `ColorFilter_CrossMix.hlsl FilterGTAIV` and `GTA_SA_ModernColor` IV tonemap
  are **other** filters' IV-flavoured math, not this enum.

### G4. IV post-grade (most independent)
- `DrawIVGrade` (`postfx.cpp:4202-4349`), gate at `4223` on `ivMode` alone.
- Consumes exposure/desaturation/gamma/vignette*/bloom.
- `ivSaturation` and `ivCurves` are **dead**: set in mode defaults
  (`iv_mode.cpp:105-106`, `custom_mode.cpp:134-135`), read from INI, shown in
  menu, but **never uploaded** to any shader (no consumer in `render/`).

### G5. Config / INI persistence
- INI keys read at `main.cpp:4270-4280`, written `4871-4880`/`5357-5366`,
  X-macro `5742-5749`. Persists `ivMode` + 9 grade fields.
- Family-aware default: `ivMode` defaults from `pipeline==PIPELINE_GTAIV`
  (`4973`, comment `4268-4269`).

### G6. Menu / UI (coupled to derivation)
- `menu_inject.cpp:123` toggle; `debugmenu_ui.cpp` has a full mirror in both
  Main and Effects panes, plus `SyncIvModeFromPipeFamily` (`1095-1150`) and
  `ivModeRowEdit` snapshot/restore (`1244-1271`).
- **Entangled item:** menu pipe edits re-derive `ivMode` (same policy as G8).

### G7. Presets / mode-manager
- `IVMode_ApplyDefaults` (`iv_mode.cpp:63`) writes pipes + filter + `ivMode`
  + many unrelated fields; `presets.cpp`, `*_mode.cpp` set per-mode grade
  defaults (most zero it).

### G8. Pipeline derivation (most entangled)
- `derivePipelineFromPipes` (`main.cpp:590-699`): pipeline from pipes
  (`617-619`), then **`ivMode` re-derived from pipe family only when pipes
  changed and ivMode was not written** (`674-698`).
- **Three co-owners of `ivMode`:** `IVMode_ApplyDefaults`, this derive, and
  menu `SyncIvModeFromPipeFamily`.

---

## 4. INI keys consumed per subsystem

| subsystem | INI keys |
|---|---|
| Building | `buildingPipe` (`BUILDING_GTAIV` via map `main.cpp:3882`) |
| Vehicle | `vehiclePipe` (`CAR_GTAIV`, `3903`) |
| Colour filter | `colorFilter` (`COLORFILTER_GTAIV`, `4109`) |
| IV grade | `ivMode`, `ivDesaturation`, `ivGamma`, `ivSaturation`*, `ivCurves`*, `ivVignetteIntensity`, `ivVignetteRadius`, `ivVignetteContrast`, `ivBloomIntensity`, `ivExposure` |
| Pipeline | `pipeline` (`PIPELINE_GTAIV`) |

\* `ivSaturation`, `ivCurves` are read/persisted but have no render consumer.

---

## 5. Top 3 entanglements

1. **`ivMode` is both the grade gate and the IV-shader-swap trigger, but the
   two disagree on their predicate.** `DrawIVGrade` gates on `ivMode` **alone**
   (`postfx.cpp:4223`), while building/vehicle swaps use
   `ivMode || pipe==GTAIV` (`buildingPipe.cpp:2150`,
   `vehiclePipe.cpp:1791/1806`). Result: IV pipes with `ivMode=0` render IV
   shaders **without** the grade; `ivMode=1` over non-IV pipes runs the grade
   **over** PS2 shaders. The menu explicitly flags this (`debugmenu_ui.cpp:
   3159-3173, 4911-4914`).

2. **`BUILDING_GTAIV`/`CAR_GTAIV` are not separate pipelines — they dispatch
   to the PS2 callback** (`buildingPipe.cpp:4736`, `vehiclePipe.cpp:5402`)
   and rely on an `ivMode`-gated shader swap inside it. Building-pipe
   selection, vehicle-pipe selection and PS2 fallback are the same code path;
   missing IV handles silently degrade to PS2 shaders.

3. **`ivMode` has three writers with override semantics.**
   `IVMode_ApplyDefaults` (`iv_mode.cpp:96`) sets it with the pipes;
   `derivePipelineFromPipes` (`main.cpp:674-698`) re-derives it from the pipe
   family *only when pipes changed and no one wrote ivMode*; the menu
   `SyncIvModeFromPipeFamily` (`debugmenu_ui.cpp:1095-1150`) does the same for
   UI edits. Any refactor to make the grade independently toggleable must
   untangle these before changing the gate.
