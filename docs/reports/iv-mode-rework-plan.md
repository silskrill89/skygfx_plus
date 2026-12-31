# IV-mode rework plan — GTA IV becomes an ordinary preset (no hard-wired mode)

Lane: `fixer` (docs only). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Scope of this file: `docs/reports/iv-mode-rework-plan.md` ONLY. No source edits, no build.
Verified against the working tree at **2026-12-24T05:05Z–05:40Z** (see §10 for stale/concurrent edits).

## 0. Directive (user clarification, verbatim)

> "thats whole pitn there hsoudlbne thave tyo be a fuckign hard wire mode for that, its
> suppose to be a preset to chose made up out of all the parts of the mod we got and gta
> iv preset got waht the iv mode got goin nowe"

Interpretation implemented by this plan: **there is no "IV mode"**. GTA IV is one
ordinary preset entry built from the mod's existing ordinary parts. Selecting it applies
a normal `PresetConfig` row (pipes, colour filter, feature toggles, grade enable, and the
non-IV resets the old mode performed) exactly like PS2/Xbox/PBR/Vanilla do. Everything
that today hangs off `ivMode`, `IV_Sub`, `IVMode_ApplyDefaults`, the `[GTAIV]` façade and
the special menu rows is either (a) re-keyed to an existing ordinary field, (b) becomes a
new ordinary field carried by presets, or (c) retired with INI aliases so old files keep
working.

## 1. Target design (decisions and justification)

### 1.1 One-sentence target

`buildingPipe==BUILDING_GTAIV`, `vehiclePipe==CAR_GTAIV` and
`colorFilter==COLORFILTER_GTAIV` are plain pipe/filter selections; the IV grade is a
plain effect bool `ivGradeEnable`; the "GTA IV" preset rows are plain `PresetConfig`
rows; no mode flag, no façade, no snapshot/restore, no pipe↔flag synchronisation.

### 1.2 Decisions

| Question | Decision | Why |
|---|---|---|
| Does `ivMode` survive? | **No — replaced.** The `Config` slot is renamed `ivGradeEnable` (same 4-byte slot, append-safe) and means only "run the IV grade pass". The `PresetConfig::ivMode` column is renamed `ivGradeEnable`. | Removes the last master-mode flag; grade becomes a normal effect toggle like `bloomEnable`/`grainEnable`. Renaming in place keeps `Config` offsets stable (comments in `skygfx.h:965-990` require append-only layout). |
| Grade tied to `COLORFILTER_GTAIV`? | **No.** `ivGradeEnable` is independent; default on when an IV pipe/filter is selected, explicit INI/preset value wins. | Coupling to the filter would make a filter dropdown secretly run a full-screen pass and would kill grade when the filter changes. An ordinary bool is what every other PostFX effect uses. |
| `IV_Sub` / `IV_LegacyActive` / `IV_SetSub` / `IvSubsystem` façade? | **Deleted** (`iv_mode_modular.h/.cpp`). Consumers use normal selectors: `buildingPipe==BUILDING_GTAIV`, `vehiclePipe==CAR_GTAIV`, `colorFilter==COLORFILTER_GTAIV`, `ivGradeEnable`. | The façade exists only to keep a mode flag + 8 overrides alive; all four live subsystems map 1:1 onto ordinary fields. |
| `[GTAIV]` INI section? | **Migration-only for the 4 live keys** (`ivBuilding/ivVehicle/ivColorFilter/ivTone` → pipes/filter/grade at load, then normalised to `-1`); **kept as inert storage** for the 4 dead keys (`ivWater/ivShadows/ivPeds/ivWeather`) with `[IVDeadKey]` receipts preserved. Never delete user keys. | Old INIs keep working; dual ownership is removed; truly-dead keys stay round-trippable and visible. |
| `derivePipelineFromPipes` ivMode branch? | **Deleted.** Pipeline is derived only from pipes (rules 1–7 unchanged); grade no longer follows the pipe family after load. | Three co-owners of one flag is the core bug class; presets own the flag at apply time. |
| `IVMode_ApplyDefaults`? | **Deleted**; every field it wrote moves into the IV preset rows (§3). | The mode's whole job becomes "the preset row". |
| Menu "IV mode" row / snapshot / `PipeFamilyIsIV` sync? | **Removed.** The grade is an ordinary checkbox (no onEdit); pipe rows have no IV sync; the IV preset button calls `ApplyPreset(PRESET_IV_PC)` like PS2/Xbox. | Eliminates the whole-`Config` snapshot hazard (K4) and the raw-toggle grade-over-arbitrary-pipes hazard. |
| `pipeline=GTAIV` mapping? | Keep the normal locked-preset case, but also set `colorFilter=COLORFILTER_GTAIV` (like PBR→Modern). | Makes `pipeline=GTAIV` self-consistent with the IV preset row; today it leaves `colorFilter=PC` (`main_config.cpp:1595`) so a bare `pipeline=GTAIV` INI never got the IV bypass. |
| SMAA on IV preset? | IV rows set `smaaEnable = -1` (new "leave unchanged" sentinel); `ApplyPreset` only writes `smaaEnable` when `>= 0`. | Preserves the deliberate "IVMode_ApplyDefaults does not stomp SMAA" behaviour (`iv_mode.cpp:102-106`) while staying a normal preset column. |
| Non-IV feature resets (`detailMaps/stochastic/doglare/neoWaterDrops/envMapSize/envMapFarClipMult`)? | **New ordinary `PresetConfig` columns**; non-IV rows use `-1` = leave unchanged (today's behaviour), IV rows carry `0/0/0/0/256/1.0f`. | The user asked the preset to carry "what the iv mode got going"; these are ordinary Config fields, not mode state. Sentinel keeps every other preset byte-identical. |
| Dead `*_mode.cpp` TUs / `MODE_GTAIV`? | Dead (not in `build/skygfx.vcxproj`); delete or leave untouched until the final sweep. `modeManager.h:37 MODE_GTAIV` + stub `ModeManager_GetAlias` case are inert (manager is a stub). | No runtime effect; optional cleanup, not on the critical path. |

## 2. What the hard-wired IV mode sets/does today → ordinary target

Every item `ivMode=1` / `IVMode_ApplyDefaults` / `IV_Sub` / `[GTAIV]` / the IV grade gate
actually changes, mapped to an existing ordinary field or a new ordinary field:

| # | Current IV-mode item (site today) | Target ordinary field / mechanism | Class |
|---|---|---|---|
| 1 | `ivMode = 1` master (`iv_mode.cpp:108`, `Config::ivMode` `skygfx.h:489`) | `Config::ivGradeEnable` (renamed slot) — grade pass only | new ordinary bool (preset column) |
| 2 | `buildingPipe = BUILDING_GTAIV` (`iv_mode.cpp:71`) | existing `Config::buildingPipe` / `BUILDING_GTAIV` enum (`skygfx.h:217`) | keep-as-normal-pipe |
| 3 | `vehiclePipe = CAR_GTAIV` (`iv_mode.cpp:72`) | existing `Config::vehiclePipe` / `CAR_GTAIV` (`skygfx.h:207`) | keep-as-normal-pipe |
| 4 | `colorFilter = COLORFILTER_GTAIV` (`iv_mode.cpp:73`) | existing `Config::colorFilter` / `COLORFILTER_GTAIV` (`skygfx.h:1087`) | keep-as-normal-pipe |
| 5 | `preset = PRESET_IV_PC` (`iv_mode.cpp:77`) | existing `Config::preset` via `ApplyPreset` (`presets.cpp:21`) | keep-as-normal-pipe |
| 6 | `ps2ModulateGlobal/Building/Grass = 0` (`iv_mode.cpp:79-81`) | existing `PresetConfig::ps2ModulateGlobal` column + cascades (`presets.cpp:31,48-49`) | keep-as-normal-pipe |
| 7 | `dualPassGlobal/Building/Vehicle/Ped/Grass/Default = 0` (`iv_mode.cpp:82-87`) | existing `PresetConfig::dualPassGlobal` + cascades (`presets.cpp:32,50-54`) | keep-as-normal-pipe |
| 8 | `radiosity = 0`, `doRadiosity = 0` (`iv_mode.cpp:89-90`) | existing preset columns (`presets.cpp:33-34`) | keep-as-normal-pipe |
| 9 | `vcsTrails = 0` (`iv_mode.cpp:94`) | existing preset column (`presets.cpp:35`) | keep-as-normal-pipe |
| 10 | `pedShadows = -1`, `stencilShadows = -1` (`iv_mode.cpp:95-96`) | existing preset columns (`presets.cpp:60-61`) | keep-as-normal-pipe |
| 11 | `grainFilter = 0`, `infraredVision = 0`, `nightVision = 0` (`iv_mode.cpp:98-100`) | existing preset columns (`presets.cpp:36-38`) | keep-as-normal-pipe |
| 12 | `ssaoEnable = 0` (`iv_mode.cpp:102`) | existing preset column (`presets.cpp:39`) | keep-as-normal-pipe |
| 13 | SMAA deliberately not stomped (`iv_mode.cpp:102-106`) | new sentinel `smaaEnable = -1` on IV rows; `ApplyPreset` skips negative | new ordinary preset semantics |
| 14 | `detailMaps = 0` (`iv_mode.cpp:121`) | new ordinary `PresetConfig::detailMaps` (existing `Config::detailMaps` `skygfx.h:385`) | new ordinary preset column |
| 15 | `stochastic = 0` (`iv_mode.cpp:122`) | new `PresetConfig::stochastic` (`Config::stochastic` `skygfx.h:386`) | new ordinary preset column |
| 16 | `doglare = 0` (`iv_mode.cpp:123`) | new `PresetConfig::doglare` (`Config::doglare` `skygfx.h:322`, asm-pinned) | new ordinary preset column |
| 17 | `neoWaterDrops = 0` (`iv_mode.cpp:124`) | new `PresetConfig::neoWaterDrops` (`Config::neoWaterDrops` `skygfx.h:368`) | new ordinary preset column |
| 18 | `envMapSize = 256` (`iv_mode.cpp:125`) | new `PresetConfig::envMapSize` (`Config::envMapSize` `skygfx.h:388`) | new ordinary preset column |
| 19 | `envMapFarClipMult = 1.0f` (`iv_mode.cpp:126`) | new `PresetConfig::envMapFarClipMult` (`skygfx.h:389`) | new ordinary preset column |
| 20 | Grade sliders untouched by the mode (`iv_mode.cpp:109-119`) | existing ordinary `ivDesaturation/ivGamma/ivVignette*/ivBloomIntensity/ivExposure` (`skygfx.h:490-498`), normal INI/menu fields | keep-as-normal-pipe |
| 21 | `ivGradeMask` stage bits (`skygfx.h:985-991`, `postfx_ivgrade_draw.cpp:61-77`) | existing ordinary stage mask; "IV Off" preset writes 0 | keep-as-normal-pipe |
| 22 | IV building shader swap `IV_Sub(IV_BUILDING)` (`buildingPipe.cpp:1826`, bind `:1990-2034`) | `config->buildingPipe == BUILDING_GTAIV` + loaded handles + `!bldLegacyFaithful()` | keep-as-normal-pipe |
| 23 | IV vehicle branch `ivPath = IV_Sub(IV_VEHICLE)` (`vehiclePipe.cpp:606`, body `:658-884`, c28 gate `:578`) | `config->vehiclePipe == CAR_GTAIV` (dispatch `case CAR_GTAIV` `:4263-4266` unchanged) | keep-as-normal-pipe |
| 24 | IV colour-filter bypass `IV_Sub(IV_COLORFILTER)` (`postfx_colourfilter_dispatch.cpp:82`) | `colorFilter == COLORFILTER_GTAIV` already selects `cfPassGTAIV` via the dispatch table (`:95-105`); bypass becomes unconditional | keep-as-normal-pipe |
| 25 | IV grade gate `IV_Sub(IV_TONE)` (`postfx_ivgrade_draw.cpp:192`) | `config->ivGradeEnable` | new ordinary bool |
| 26 | `IV_Sub` overrides `ivBuilding/ivVehicle/ivColorFilter/ivTone` (`iv_mode_modular.cpp:47-55`, `[GTAIV]` `main_config.cpp:1824-1828`) | load-time aliases → `buildingPipe` / `vehiclePipe` / `colorFilter` / `ivGradeEnable`, then normalised to `-1` | compat-migration needed |
| 27 | Dead `IV_WATER/IV_SHADOWS/IV_PEDS/IV_WEATHER` (`iv_mode_modular.cpp:51-55`, no consumer) | keep `Config` fields + `[GTAIV]` keys as inert storage; `[IVDeadKey]` receipts unchanged; no render path | dead (compat storage) |
| 28 | `IV_ApplyPipeline` pins `pipeline=PIPELINE_GTAIV` (`iv_mode_modular.cpp:179-187`) | normal `derivePipelineFromPipes` rules 1–2 + `PIPELINE_GTAIV` switch case | keep-as-normal-pipe |
| 29 | `IVMode_ApplyDefaults` side-channel writer (`iv_mode.cpp:62-131`) | deleted; fields live in the preset rows (§3) | remove-special-case |
| 30 | `IVMode_GetPreset` (`iv_mode.cpp:133-137`, 0 callers — `docs/reports/dead-source-inventory.md:242`) | deleted | remove-special-case |
| 31 | `IV_Init`/`IV_Shutdown` log seams (`main_config.cpp:3341`, `main.cpp:907-911`) | deleted; load receipt becomes `[Preset]`/`[IVGrade]` | remove-special-case |
| 32 | `[IVMode]` / `[IVModeSrc]` receipts (`iv_mode_modular.cpp:147-152`, `main_config.cpp:474-477`) | replaced by `[Preset] applied=…`, `[IVGrade] …`, `[IVMigrate] …` | remove-special-case |
| 33 | Menu snapshot/restore `ivModeRowEdit` (`menu_presets.cpp:142-190`) | deleted; preset apply is one-way like every other preset | remove-special-case |
| 34 | Menu pipe↔flag sync `PipeFamilyIsIV`/`SyncIvModeFromPipeFamily` (`menu_presets.cpp:5-62`) | deleted; pipe edits only change pipes | remove-special-case |
| 35 | `derivePipelineFromPipes` ivMode re-sync (`main_config.cpp:451-483`) | deleted | remove-special-case |
| 36 | Raw pause-menu toggle `offsetof(Config, ivMode)` (`menu_inject.cpp:132`) | re-labelled "GTA IV Grade", bound to `ivGradeEnable` (ordinary effect toggle) | keep-as-normal-pipe |
| 37 | `MODE_GTAIV` alias in dead mode manager (`modeManager.h:37`, stub `debugmenu_ui.cpp:1931`) | dead; optional removal in final sweep | dead |

## 3. New preset rows (ordinary `PresetConfig` entries)

`src/core/presets_table.cpp` keeps both existing IV rows as ordinary rows; they carry
everything the mode applied. Proposed `PresetConfig` extension (Wave 1):

```c
struct PresetConfig {                    // skygfx.h:292-312 (extended)
    ... existing 17 columns ...          // name..smaaPreset unchanged
    int  ivMode;                         // renamed ivGradeEnable in Wave 6 (0/1)
    // NEW ordinary columns (Wave 1); -1 = leave the live Config value alone
    int  detailMaps;         // IV row: 0
    int  stochastic;         // IV row: 0
    int  doglare;            // IV row: 0
    int  neoWaterDrops;      // IV row: 0
    int  envMapSize;         // IV row: 256
    float envMapFarClipMult; // IV row: 1.0f
    // smaaEnable semantic: >=0 = assign, -1 = keep current (IV rows use -1)
};
```

Exact IV rows (`presets_table.cpp:61-64`), in struct order:

| column | value |
|---|---|
| name | `"IV Xbox 360"` / `"IV PC"` (both kept; currently identical) |
| buildingPipe / vehiclePipe / colorFilter | `BUILDING_GTAIV`, `CAR_GTAIV`, `COLORFILTER_GTAIV` |
| ps2ModulateGlobal / dualPassGlobal | `0`, `0` (cascades zero the per-surface copies) |
| radiosity / doRadiosity | `0`, `0` |
| vcsTrails | `0` |
| pedShadows / stencilShadows | `-1`, `-1` |
| grainFilter / infraredVision / nightVision | `0`, `0`, `0` |
| ssaoEnable | `0` |
| smaaEnable | `-1` (leave the user's AA choice — matches `IVMode_ApplyDefaults`) |
| smaaPreset | `0` (padding slot, as today) |
| grade (`ivMode` column → `ivGradeEnable`) | `1` |
| detailMaps / stochastic / doglare / neoWaterDrops | `0`, `0`, `0`, `0` |
| envMapSize / envMapFarClipMult | `256`, `1.0f` |

All other preset rows: grade column `0`, six new columns `-1` (leave unchanged — byte-
identical to today's `ApplyPreset`), `smaaEnable` keeps its current 0/1 values.
`ApplyVanillaBaseline` already sets the six extras itself (`presets_vanilla.cpp:83,87,
109-112`), so `-1` on the Vanilla rows is correct.

`ApplyPreset` additions (`presets.cpp:28-61`):

```c
if(p->smaaEnable >= 0)            c->smaaEnable = p->smaaEnable;
if(p->detailMaps >= 0)            c->detailMaps = p->detailMaps;
if(p->stochastic >= 0)            c->stochastic = p->stochastic;
if(p->doglare >= 0)               c->doglare = p->doglare;
if(p->neoWaterDrops >= 0)         c->neoWaterDrops = p->neoWaterDrops;
if(p->envMapSize >= 0)            c->envMapSize = p->envMapSize;
if(p->envMapFarClipMult >= 0.0f)  c->envMapFarClipMult = p->envMapFarClipMult;
c->ivMode = p->ivMode;            // Wave 6: c->ivGradeEnable = p->ivGradeEnable;
```

Grade sliders and `ivGradeMask` are intentionally **not** preset columns (the old mode
deliberately left them alone — `iv_mode.cpp:109-119`); they stay ordinary tunables.

## 4. Complete inventory of IV special cases

Class legend: **K** = keep-as-normal-pipe (behaviour survives, re-keyed to ordinary
fields), **R** = remove-special-case, **D** = dead, **M** = compat-migration needed.
Line numbers verified 2026-12-24; `vehiclePipe.cpp`/`buildingPipe.cpp` are being edited
concurrently — re-anchor before each edit (§10).

| file:line | what it does | class |
|---|---|---|
| `src/skygfx.h:207,217,230` | `CAR_GTAIV` / `BUILDING_GTAIV` / `PIPELINE_GTAIV` enums | K |
| `src/skygfx.h:271-272` | `PRESET_IV_XBOX360`, `PRESET_IV_PC` | K |
| `src/skygfx.h:292-312` | `PresetConfig::ivMode` column (last field) | R (rename + extend) |
| `src/skygfx.h:488-498` | `Config::ivMode` + grade sliders | R (rename slot to `ivGradeEnable`; sliders K) |
| `src/skygfx.h:971-984` | `[GTAIV]` fields `ivBuilding..ivWeather` | M (live 4 migrate; dead 4 stored) |
| `src/skygfx.h:985-991` | `ivGradeMask` stage bitmask | K |
| `src/skygfx.h:1087` | `COLORFILTER_GTAIV = 7` | K |
| `src/skygfx.h:1422-1423` | `gtaivVehicleVS/PS` externs (comment says "ivMode path") | K (comment update) |
| `src/skygfx.h:1689-1690` | `IVMode_ApplyDefaults` / `IVMode_GetPreset` declarations | R |
| `src/render/iv_mode.cpp:41-60` | private `iv_preset` duplicate of the preset table | R |
| `src/render/iv_mode.cpp:62-131` | `IVMode_ApplyDefaults` — the whole mode writer | R (fold into §3 rows) |
| `src/render/iv_mode.cpp:133-137` | `IVMode_GetPreset` (0 callers) | R |
| `src/render/iv_mode_modular.h:57-99` | `IvSubsystem`, `IvSubsysState`, `IV_IsActive/IV_Sub/IV_LegacyActive/IV_SetSub/IV_ApplyPipeline/IV_Init/IV_Shutdown` API | R |
| `src/render/iv_mode_modular.cpp:29-200` | façade implementation, `s_ivSub[8]`, `IV_LogReceipt`, lifecycle | R |
| `src/render/buildingPipe.cpp:19-51` | `__has_include` façade include + local fallback `IV_Sub` | R |
| `src/render/buildingPipe.cpp:1826` | `wantIVBuilding = IV_Sub(IV_BUILDING) && !bldLegacyFaithful()` | K (→ `buildingPipe==BUILDING_GTAIV`) |
| `src/render/buildingPipe.cpp:1958-1967` | stale "ivMode OR pipe" comment at the swap site | R (comment) |
| `src/render/buildingPipe.cpp:1983-2034` | `[IVFallback]` / `[IVBld]` receipts, IV bind | K |
| `src/render/buildingPipe.cpp:4626-4630` | `case BUILDING_GTAIV:` → PS2 callback | K |
| `src/render/vehiclePipe.cpp:29-61` | `__has_include` façade + local fallback `IV_Sub` | R |
| `src/render/vehiclePipe.cpp:578` | c28 pre-light gate `if(IV_Sub(IV_VEHICLE))` | K (→ `vehiclePipe==CAR_GTAIV`) |
| `src/render/vehiclePipe.cpp:606` | `ivPath = IV_Sub(IV_VEHICLE) != 0` | K (→ `vehiclePipe==CAR_GTAIV`) |
| `src/render/vehiclePipe.cpp:658-884` | IV shader branch (PBR VS + `gtaivVehiclePS`, matCol halving, receipts) | K |
| `src/render/vehiclePipe.cpp:898-964` | fenced IV draw/FX (`vehIvFence*`, `[VehIVpost]`) | K (POD/C2712 constraint) |
| `src/render/vehiclePipe.cpp:4263-4266` | `case CAR_GTAIV:` → PS2 callback | K |
| `src/render/pipeline_shaders.cpp:10-18` | façade `__has_include` / `PIPE_IV_FACADE` | R |
| `src/render/pipeline_shaders.cpp:386-404` | `PipeIvBuildingWant` / `PipeIvVehicleWant` (`IV_Sub` or `ivMode OR pipe`) | K (→ direct pipe checks) |
| `src/render/pipeline_shaders.cpp:506-512,548-551` | loads `gtaivVehicle*/gtaivBuilding*` handles | K |
| `src/render/pipeline_shaders.cpp:574-578` | `[PipeShaders] ivBldWant/ivVehWant` receipt | K |
| `src/render/postfx_state.cpp:133-160` | local façade fallback (`__has_include`) | R |
| `src/render/postfx_internal.h:17` | `#include "iv_mode_modular.h"` | R |
| `src/render/postfx_colourfilter_dispatch.cpp:74-93` | `cfPassGTAIV` gated by `IV_Sub(IV_COLORFILTER)` + else-fallback | K (bypass unconditional; table entry K `:103`) |
| `src/render/postfx_ivgrade_draw.cpp:61-143` | stage map / `ivGradeMask` resolve + receipts | K |
| `src/render/postfx_ivgrade_draw.cpp:168-193` | `DrawIVGrade` gate `IV_Sub(IV_TONE)` + GATE log | K (→ `ivGradeEnable`) |
| `src/render/postfx_ivgrade_draw.cpp:262-305` | SEH frame-copy (`__try/__finally`) | K (stability-critical; POD only) |
| `src/render/postfx_colourfilter_switch.cpp:32-40` | every-frame `derivePipelineFromPipes` (comment mentions ivMode writes) | K (comment update) |
| `src/render/postfx_colourfilter_switch.cpp:56-59` | `[PostFX] CF-SRC … ivMode=%d` | K (field rename) |
| `src/render/postfx_colourfilter_switch.cpp:490-499` | `DrawIVGrade(colorFilter)` call + IV_TONE comment | K |
| `src/render/postfx_receipts.cpp:661` | summary prints `config->ivMode` | K (field rename) |
| `src/render/postfx_wfreceipt.cpp:290` | white-frame receipt prints `config->ivMode` | K (field rename) |
| `src/core/main_config.cpp:302-364` | derive header "ivMode ownership" comments + `s_ivModeSeedCfg/s_ivModeIniSeed` | R |
| `src/core/main_config.cpp:386-449` | pipeline derivation rules 1–7 + PBR lock | K |
| `src/core/main_config.cpp:451-483` | ivMode pipe-change sync + `[IVModeSrc]` | R |
| `src/core/main_config.cpp:523-528` | `refreshIni` derive call/comment ("covers IVMode writers") | K (comment) |
| `src/core/main_config.cpp:858-868` | `clampIvSub` (parse clamp for façade fields) | M (keep for alias parse) |
| `src/core/main_config.cpp:936-949` | `logIvDeadKey` → `[IVDeadKey]` | M (keep; dead keys only) |
| `src/core/main_config.cpp:956-1018` | `applyLegacyFaithfulOverrides` (forces PS2/PC; no ivMode write) | K (verify unchanged) |
| `src/core/main_config.cpp:1065-1147` | `pipeline` StrAssoc map + `case PIPELINE_GTAIV` (pipes only, deferred façade) | K (add `colorFilter=GTAIV`, drop deferral) |
| `src/core/main_config.cpp:1317-1333` | `gamePreset` → `ApplyPreset` (the normal preset path) | K |
| `src/core/main_config.cpp:1343-1383` | explicit `buildingPipe`/`vehiclePipe` maps + derive | K |
| `src/core/main_config.cpp:1590-1616` | `colorFilter` map (`GTAIV` entry) + PBR Modern force | K |
| `src/core/main_config.cpp:1783-1800` | `ivMode` seed read + `IV_ApplyPipeline` façade pin | M (→ `ivGradeEnable` + legacy alias) |
| `src/core/main_config.cpp:1820-1838` | `[GTAIV]` 8-key read + dead-key logs + `ivGradeMask` | M |
| `src/core/main_config.cpp:2465` | fresh INI writes `ivMode=0` | M (write `ivGradeEnable`) |
| `src/core/main_config.cpp:2578-2602` | `ADD_IF_MISSING` `ivMode` family default + `[GTAIV]` keys | M |
| `src/core/main_config.cpp:3002-3024` | `saveConfigTo` writes `ivMode` + `[GTAIV]` keys | M |
| `src/core/main_config.cpp:3338-3341` | `IV_Init()` in `afterStreamIni` | R |
| `src/core/main.cpp:425` | `MENUSETTINGS` X-macro lists `ivMode` | M (rename) |
| `src/core/main.cpp:907-911` | `__try { IV_Shutdown(); }` on DLL detach | R |
| `src/core/main_internal.h:31` | `#include "iv_mode_modular.h"` | R |
| `src/core/presets_table.cpp:26` | format comment lists `ivMode` column | R (update) |
| `src/core/presets_table.cpp:61-64` | the two IV preset rows (grade=1 today) | K (extend per §3) |
| `src/core/presets.cpp:45` | `c->ivMode = p->ivMode` | K (rename + extras) |
| `src/core/presets_vanilla.cpp:44` | `c->ivMode = 0` in baseline | K (rename) |
| `src/core/menu_inject.cpp:108,132` | pause-menu "GTA IV Mode" raw toggle on `offsetof(Config, ivMode)` | K (relabel + rebind grade) |
| `src/core/menu_internal.h:29` | `#include "iv_mode_modular.h"` | R |
| `src/core/menu_internal.h:225-229,235-237,319,347` | decls `IvPreset*`, `IvSubRowEdit`, `PipeFamilyIsIV`, `PipeRowEdit`, `ivModeRowEdit`, `s_ivSubUi` | R |
| `src/core/menu_presets.cpp:5-62` | `PipeFamilyIsIV`, `s_pipeFamilyWasIV`, `SyncIvModeFromPipeFamily` | R |
| `src/core/menu_presets.cpp:67-140` | `ApplyPipelineFromMenu`/`ApplyPipelineOverrideFromMenu` (sync call) | K (drop sync; keep mapping) |
| `src/core/menu_presets.cpp:142-190` | `ivModeRowEdit` + whole-`Config` snapshot/restore | R (K4 hazard) |
| `src/core/menu_presets.cpp:192-220` | `s_ivSubUi` mirror + `IvSubRowEdit` → `IV_SetSub` | R |
| `src/core/menu_presets.cpp:858-1039` | IV subsystem preset combo (Full/Lite/Off) + adopt logic | R |
| `src/core/menu_presets.cpp:1256-1560` | grade mask/preset `PresetChoice` (`IvGrade*`) | K (normal grade component) |
| `src/core/menu_settings.cpp:24,159-160,1927-1928` | `RG_IVGRADE` gate on `ivMode` | K (rebind grade) |
| `src/core/menu_settings.cpp:219-221` | `s_ivSubState` tri-state labels | R |
| `src/core/menu_settings.cpp:275-295,1265-1291` | pipe rows with `PipeRowEdit` IV sync + help text | R (hook removed; rows kept) |
| `src/core/menu_settings.cpp:317-322` | Main "IV mode" row with snapshot onEdit | R (replace with ordinary grade row) |
| `src/core/menu_settings.cpp:886-896` | GTA IV section "IV grade on" row with snapshot onEdit | K (ordinary bool row, no onEdit) |
| `src/core/menu_settings.cpp:898-966` | grade stage bits / grade preset / sliders | K |
| `src/core/menu_settings.cpp:985-996,1001-1004` | live subsystem rows (`ivBuilding/ivVehicle/ivColorFilter/ivTone`) via `IV_SetSub` | R |
| `src/core/menu_settings.cpp:997-1000,1005-1015` | dead rows `ivWater/ivShadows/ivPeds/ivWeather` (`RK_STATIC`, `[dead]`) | K (truly dead; keep inert) |
| `src/core/menu_settings.cpp:1017-1044` | `ivPreset` Full/Lite/Off combo + cross-mix note | R |
| `src/core/menu_settings.cpp:1687-1729` | `kKeyDefaults` `ivMode`/`ivPreset`/`iv*` entries | M (add `ivGradeEnable`; drop `ivPreset`) |
| `src/core/menu_settings.cpp:1978-1997` | `RowWarnReason` ivMode-family mismatch warnings | R |
| `src/core/menu_settings.cpp:2190-2196` | coverage group puts `ivMode` in CG_PIPELINES | M (group `ivGradeEnable` with postfx/grade) |
| `src/core/menu_sections.cpp:120-125` | "GTA IV" section description (façade/subsystems) | K (rewrite: grade only) |
| `src/core/menu_sections.cpp:389` | `EF_IV_GRADE` reads `ivMode` | K (rebind grade) |
| `src/core/menu_sections.cpp:721-731` | effective-summary IV mismatch warnings + "IV mode: %d" | R (replace with `grade=%d`) |
| `src/core/menu_sections.cpp:817-818` | diagnostics `ivMode=%d` | K (rebind) |
| `src/core/menu_rows.cpp:92-93` | `ivPreset` combo sync hook | R (row removed) |
| `src/core/debugmenu_ui.cpp:921-968` | `IvGradePresetSelectByName` + `ApplyIvPresetStack` (ApplyPreset+ApplyDefaults+IV_ApplyPipeline+subsystem reset) | R |
| `src/core/debugmenu_ui.cpp:979-1015` | Style combo / "IV" button call `ApplyIvPresetStack`, `PipeRowEdit` | K (→ plain `ApplyPreset(PRESET_IV_PC)`) |
| `src/core/debugmenu_ui.cpp:1097-1101` | per-frame `s_pipeFamilyWasIV` snapshot | R |
| `src/core/debugmenu_ui.cpp:1188-1196` | derive comment names IVMode_ApplyDefaults | R (comment) |
| `src/core/debugmenu_ui.cpp:1915-1935` | `ModeManager_*` inert stubs incl. `MODE_GTAIV` alias | D |
| `src/core/modeManager.h:30-42` | `MODE_GTAIV` in dead mode-manager enum | D |
| `src/render/custom_mode.cpp:23,64,133` | `ivMode=0` in dead Custom mode TU (not in vcxproj) | D |
| `src/render/mobile.cpp:20,57,89` | `ivMode=0` dead mode TU (not in vcxproj) | D |
| `src/render/pc_patched_mode.cpp:21,58,94` | `ivMode=0` dead mode TU (not in vcxproj) | D |
| `src/render/ps2_mode.cpp:20,60,95` | `ivMode=0` dead mode TU (not in vcxproj) | D |
| `src/render/xbox_mode.cpp:20,57,93` | `ivMode=0` dead mode TU (not in vcxproj) | D |
| `src/render/pipeline_ibl.cpp:107` | comment mentions GTAIV building + CAR_MODERN combo | K (comment) |
| `src/render/bld_variants.cpp:122,342-343` | `BLD_V_IV` variant wired to `gtaivBuilding*` handles | K |
| `src/render/shader_variants.cpp:45-49,86` | IV CSO resource entries | K |
| `src/render/treeWind.h:10,22`, `src/render/motion_fx.cpp:211,359,471` | GTAIV has no wind-VS; CPU tilt comments | K |
| `src/render/vehicle_env.cpp:191-200` | pipe-name tables include `GTAIV` | K |
| `src/render/bld_receipts.h:15` | `BldReceiptArgs.iv` flag (PS2 cb running IV swap) | K |
| `build/skygfx.vcxproj:144,179` | duplicate `ClInclude iv_mode_modular.h` | R (dedupe) |
| `build/skygfx.vcxproj:244-246` | duplicate `ClCompile iv_mode_modular.cpp` + `iv_mode.cpp` entry | R (remove both with files) |
| `src/core/menu_settings.cpp:2092-2104` | `ModeManager_*` badge (stub always NONE) | D (optional cleanup) |

### 4.1 Inventory counts (rows above)

| class | rows |
|---|---|
| keep-as-normal-pipe (K) | 52 |
| remove-special-case (R) | 39 |
| compat-migration needed (M) | 11 |
| dead (D) | 8 |
| **total** | **110** |

## 5. Ordered, file-disjoint waves

Waves are ordered; steps inside a wave touch disjoint files (safe to run in parallel
inside the wave). A file may reappear in a later wave only after the earlier wave has
merged (serialize). Every step ends with a build (`python tools/fast_build.py`) and the
listed greps.

---

### Wave 0 — baseline capture (no source edits)

- **Files:** none (read-only + log capture).
- **Action:** with `ivMode=0` (non-IV preset) and with `PRESET_IV_PC` selected, capture
  `skygfx_dbg.log` receipts: `[PostFX] CF-SRC`, `[PostFX] IVGrade GATE`,
  `[PipeShaders]`, `[BldDraw]`, `[VehIV]`/`[VehIVpost]`, `[IVBld]`.
- **Acceptance:** baseline files stored outside the repo (temp dir).
- **Default path:** this is the reference for every "byte-identical" claim below.

---

### Wave 1 — Ordinary preset row foundation (serial; touches `skygfx.h` + presets only)

**Step 1.1 — extend the preset schema**
- **Files:** `src/skygfx.h`, `src/core/presets_table.cpp`, `src/core/presets.cpp`,
  `src/core/presets_vanilla.cpp`.
- **Sites:**
  - `skygfx.h:292-312` — append the six columns of §3 after `smaaPreset`; document
    `-1`/`>=0` sentinel semantics for `smaaEnable` and the new columns; keep the
    `ivMode` column name until Wave 6 (no Config rename here).
  - `presets_table.cpp:26` — rewrite format comment; `:29-153` — append six `-1`
    values to every non-IV row; IV rows `:61-64` get grade `1`,
    `detailMaps/stochastic/doglare/neoWaterDrops = 0`, `envMapSize = 256`,
    `envMapFarClipMult = 1.0f`, and `smaaEnable = -1` (leave AA alone).
  - `presets.cpp:28-61` — copy the new columns with `>=0`/`>0` guards (§3 snippet);
    keep cascades `:47-54` untouched.
  - `presets_vanilla.cpp:44` — unchanged semantics (`ivMode=0` still written; renamed
    in Wave 6); the six extras are already set by the baseline (`:83,87,109-112`).
- **Deletes/adds:** adds 6 preset columns + sentinel rules; no deletions.
- **Risks:** initializer-count mismatch (compile error is the guard); sentinel must not
  change non-IV rows (`-1` = leave ⇒ `ApplyPreset` skips). `doglare` is asm-pinned at
  offset 12 (`skygfx.h:1025`) — never move it in `Config`.
- **Acceptance:** `python tools/fast_build.py` green; `rg -n "IV Xbox 360|IV PC" src/core/presets_table.cpp`
  shows both rows with grade `1`; A/B: applying `PRESET_SA_PS2`/`PRESET_BEST_PC`
  writes exactly the same Config fields as before (no extra column fires).
- **Default path byte-identical:** yes — non-IV rows carry `-1` in the new columns, so
  `ApplyPreset` performs no new writes for them.

---

### Wave 2 — Render consumers become normal pipe/filter/grade checks (parallel steps; disjoint files)

**Step 2.1 — building pipe**
- **File:** `src/render/buildingPipe.cpp`.
- **Sites:** delete façade/fallback `:19-51`; `:1826` becomes
  `bool wantIVBuilding = config && config->buildingPipe == BUILDING_GTAIV && !bldLegacyFaithful();`
  (keep `ivBound` `:1827`, `bldSetActiveVariant` `:1831`, wind gate `:1841`);
  rewrite stale comment `:1958-1967`; `[IVFallback]`/`[IVBld]` `:1983-2034` keep
  their names (log `config->ivMode` → leave until Wave 6 rename).
- **Deletes:** the `__has_include` block and local `IV_Sub`.
- **Risks:** `legacyFaithful` must keep vetoing the swap (`!bldLegacyFaithful()`); the
  `__try` at `:3164` is in a different helper — do not add non-POD objects anywhere in
  SEH scopes (C2712).
- **Acceptance:** build; with `buildingPipe=GTAIV` ⇒ `[IVBld]` + `iv=1` in `[BldDraw]`;
  with `buildingPipe=PS2` ⇒ no `[IVBld]`, no IV swap; `legacyFaithful=1` ⇒ no swap.
- **Default path byte-identical:** yes — for non-IV pipes and `ivMode=0` the old
  `IV_Sub` resolved `0`, the new predicate is `false`.

**Step 2.2 — vehicle pipe**
- **File:** `src/render/vehiclePipe.cpp`.
- **Sites:** delete façade/fallback `:29-61`; `:578` and `:606` become
  `config && config->vehiclePipe == CAR_GTAIV` (keep `ivPath` name for the receipts);
  IV body `:658-884`, fenced draw/FX `:898-964`, dispatch `:4263-4266` unchanged.
- **Deletes:** local `IV_Sub`/`IV_IsActive`.
- **Risks:** this file is being edited concurrently (SEH fences `vehIvFencePre/Draw/Fx`
  at `:287-325`, `:488+`, `:898-964` — verify line anchors first). The fence helpers
  are POD-only by contract (`:224`, `:4186`): keep every new variable POD; no
  `std::string`/RAII inside `__try` (C2712). `legacyFaithful` early-exit at the Switch
  (`:4185+`) stays ahead of dispatch.
- **Acceptance:** build; `vehiclePipe=CAR_GTAIV` ⇒ `[VehIVpre]→[VehIV]→[VehIVpost]`
  sequence with `postfxDumpDebug=1`; `vehiclePipe=CAR_PS2` ⇒ none of those receipts;
  every `[VehIV] n=` has a matching `[VehIVpost] n=` (fenced draw returns).
- **Default path byte-identical:** yes — old `IV_Sub(IV_VEHICLE)` was `ivMode || pipe`;
  with `ivMode=0` and non-GTAIV pipe it was `0`, identical to the new predicate.

**Step 2.3 — shader-loader wants**
- **File:** `src/render/pipeline_shaders.cpp`.
- **Sites:** delete `:10-18`; `PipeIvBuildingWant` `:386-394` →
  `config && config->buildingPipe == BUILDING_GTAIV`; `PipeIvVehicleWant` `:396-404`
  → `config && config->vehiclePipe == CAR_GTAIV`; keep loads `:506-512` and receipt
  `:574-578`; update warning text `:509` ("ivMode vehicle path" → "CAR_GTAIV vehicle
  path").
- **Risks:** none beyond stale comments; handles may legitimately be NULL (frozen CSOs).
- **Acceptance:** build; `[PipeShaders] … ivBldWant=1 ivVehWant=1` under IV pipes,
  `0` otherwise; null-handle warning still prints when CSOs are missing.
- **Default path byte-identical:** yes — same predicate reduction as 2.1/2.2.

**Step 2.4 — PostFX façade removal + normal gates**
- **Files:** `src/render/postfx_state.cpp`, `src/render/postfx_internal.h`,
  `src/render/postfx_colourfilter_dispatch.cpp`, `src/render/postfx_ivgrade_draw.cpp`,
  `src/render/postfx_colourfilter_switch.cpp`.
- **Sites:**
  - `postfx_state.cpp:133-160` — delete the whole fallback façade block.
  - `postfx_internal.h:17` — delete `#include "iv_mode_modular.h"`.
  - `postfx_colourfilter_dispatch.cpp:74-93` — `cfPassGTAIV` loses the
    `IV_Sub(IV_COLORFILTER)` if/else; the bypass (`:83-87`) runs unconditionally
    (the dispatch table already guarantees `colorFilter==COLORFILTER_GTAIV`); keep the
    `postfx_lf()` early-out `:76`.
  - `postfx_ivgrade_draw.cpp:168-193` — gate becomes
    `if(!config || !config->ivMode) return;` (field renamed Wave 6); GATE log prints
    `ivMode` (renamed later) as `enable=`; keep mask/`IVGradeEffectiveMask`/SEH
    `:61-143,262-305`.
  - `postfx_colourfilter_switch.cpp:32-40,56-59,490-499` — comments/`CF-SRC` keep
    reading the grade field (renamed Wave 6); `DrawIVGrade` call unchanged.
- **Deletes:** façade include, fallback, `IV_Sub` calls.
- **Risks:** `cfPassGTAIV`'s else-branch existed only for `ivColorFilter=0`; migration
  (Wave 3) maps that alias to `colorFilter=PC`, so removing it is safe — but only after
  Wave 3 lands; if Waves 2 and 3 run in parallel, the intermediate build still
  compiles (the else-branch is simply dead), just do not ship Wave 2 alone with an
  old INI that has `ivColorFilter=0` + `colorFilter=GTAIV` (behaviour falls back to
  vanilla PC only after Wave 3). Grade gate before the `__try` at `:282` — no new
  objects in the SEH scope (C2712).
- **Acceptance:** build; `rg -n "IV_Sub\(" src/render` returns 0 matches;
  `colorFilter=GTAIV` ⇒ shader unbind receipt path; `ivMode=0` ⇒
  `[PostFX] IVGrade GATE … -> SKIP` with no camera End/Begin.
- **Default path byte-identical:** yes — grade off + non-IV filter ⇒ both old and new
  predicates false; non-IV colour-filter passes untouched.

---

### Wave 3 — `main_config.cpp`: normal pipeline ownership + INI migration (single file, serial)

**Step 3.1 — strip the mode from `derivePipelineFromPipes`**
- **File:** `src/core/main_config.cpp`.
- **Sites:** delete ownership comment `:338-364`, seed statics `:363-364`, the whole
  ivMode sync block `:451-483` (including `s_prevIv` in the statics `:380-381` and
  `[IVModeSrc]` `:474-477`); keep rules `:386-449` and the PBR lock; update the
  header comment `:302-312` and `refreshIni` comment `:523-528`.
- **Deletes:** all ivMode writes/receipts from the derive path.
- **Risks:** none for pipeline values (rules untouched). The PBR lock's bp/vp snapshot
  sync `:445-448` stays.
- **Acceptance:** build; `rg -n "IVModeSrc|s_prevIv|s_ivModeSeedCfg" src/core/main_config.cpp`
  → 0; pipeline re-derive receipts unchanged.
- **Default path byte-identical:** yes — the deleted block only ever wrote `ivMode`;
  with `ivMode=0` it was a no-op.

**Step 3.2 — `PIPELINE_GTAIV` becomes a complete locked preset**
- **File:** `src/core/main_config.cpp`.
- **Sites:** `:1104-1147` — remove `ivPipelineSelected` (`:1107`) and the deferred-
  façade comment; `case PIPELINE_GTAIV` (`:1127-1133`) additionally sets
  `c->colorFilter = COLORFILTER_GTAIV;` (mirrors PBR→Modern `:1110-1113`).
- **Adds:** filter assignment. **Deletes:** deferral flag/comments.
- **Risks:** an old INI with `pipeline=GTAIV` and no `colorFilter` key now gets the IV
  bypass instead of `COLORFILTER_PC` (`:1595`) — intentional completion of the locked
  preset (§1.2); an explicit `colorFilter=` key still wins (`:1602`).
- **Acceptance:** build; fresh `pipeline=GTAIV` INI ⇒ `bp=2 vp=9 cf=7`;
  explicit `colorFilter=PC` in the same INI ⇒ `cf=2` after parse.
- **Default path byte-identical:** yes for every non-GTAIV pipeline (PBR/PS2/Xbox/
  Mobile cases untouched); only `pipeline=GTAIV` changes, which is the IV path.

**Step 3.3 — grade read + legacy `ivMode` alias**
- **File:** `src/core/main_config.cpp`.
- **Sites:** replace `:1783-1800` with:
  1. read `[SkyGfx] ivGradeEnable` (raw string; still stored into the `ivMode` slot
     until Wave 6);
  2. if the new key is absent and `[SkyGfx] ivMode` is present → use the legacy value
     and log `[IVMigrate] key=ivMode value=N -> ivGradeEnable`;
  3. absent both → family default
     `(buildingPipe==BUILDING_GTAIV || vehiclePipe==CAR_GTAIV || colorFilter==COLORFILTER_GTAIV) ? 1 : 0`;
  4. delete the `IV_ApplyPipeline(c)` call and `ivModeExplicit` façade logic.
- **Risks:** ordering — this must run *after* pipe/filter reads (`:1343-1376`,
  `:1602`) and *before* the `[GTAIV]` alias block (3.4) so `ivTone` can override.
  The default must match `ADD_IF_MISSING` (3.5) or the next reload flips the value
  (the exact bug the comment at `:2578-2580` warns about).
- **Acceptance:** build; old INI `ivMode=1` + IV pipes ⇒ grade on, `[IVMigrate]` logged
  once; new key `ivGradeEnable=0` + legacy `ivMode=1` ⇒ grade off (new key wins);
  no `IV_ApplyPipeline` reference remains.
- **Default path byte-identical:** yes — non-IV INI without either key ⇒ family default
  `0`, same as today's `(pipeline==PIPELINE_GTAIV)?1:0` for non-GTAIV.

**Step 3.4 — `[GTAIV]` alias migration + dead keys**
- **File:** `src/core/main_config.cpp`.
- **Sites:** replace `:1820-1837` with a migration block:
  ```
  read raw ivBuilding/ivVehicle/ivColorFilter/ivTone/ivWater/ivTone/ivShadows/ivPeds/ivWeather
  via readint2(cfg,"GTAIV",key,-1) + clampIvSub (keep :858-868);
  live aliases (only when value != -1):
    ivBuilding 1 -> buildingPipe=BUILDING_GTAIV; 0 + buildingPipe==GTAIV -> BUILDING_PS2;
    ivVehicle  1 -> vehiclePipe=CAR_GTAIV;       0 + vehiclePipe==CAR_GTAIV -> CAR_PS2;
    ivColorFilter 1 -> colorFilter=GTAIV;        0 + colorFilter==GTAIV -> COLORFILTER_PC;
    ivTone     0/1 -> ivGradeEnable = value;
  then set the four live Config fields to -1 in memory (consumed);
  keep ivWater/ivShadows/ivPeds/ivWeather values as stored + logIvDeadKey each;
  log [IVMigrate] key=... value=... -> field=... for each live alias applied;
  if any pipe changed, call derivePipelineFromPipes(c) once more (or rely on
  refreshIni/ColourFilter_switch; prefer an explicit second derive here).
  ```
- **Keeps:** `logIvDeadKey` `:936-949` and the four dead-key calls; `ivGradeMask` read
  `:1838`.
- **Risks:** migration must not fight `applyLegacyFaithfulOverrides` (`:956-1018`,
  runs at `:2693` and forces PS2/PC — it does not touch the grade field; leave that
  interaction unchanged). Never delete keys: live aliases are normalised to `-1`, not
  removed, so `saveConfigTo` round-trips them as inert. `readint2` keeps the documented
  `[GTAIV]` → `[SkyGfx]` fallback (`:795-805`).
- **Acceptance:** build; matrix tests —
  | old INI | expected after load |
  |---|---|
  | `ivMode=1`, IV pipes, no `[GTAIV]` | grade on, pipes unchanged, `[IVMigrate] ivMode` |
  | `[GTAIV] ivBuilding=0` + `buildingPipe=GTAIV` | `buildingPipe=PS2`, field `-1`, `[IVMigrate]` |
  | `[GTAIV] ivVehicle=1` + `vehiclePipe=PS2` | `vehiclePipe=CAR_GTAIV`, field `-1` |
  | `[GTAIV] ivColorFilter=0` + `colorFilter=GTAIV` | `colorFilter=PC` |
  | `[GTAIV] ivTone=0` + `ivMode=1` | grade off |
  | `[GTAIV] ivWater=1` | stored, `[IVDeadKey] key=ivWater`, no behaviour |
  Save → reload → the four live keys read `-1` and nothing re-migrates.
- **Default path byte-identical:** yes — an INI with no `ivMode`/`ivGradeEnable`/
  `[GTAIV]` live keys parses exactly as before (all aliases `-1`, no writes).

**Step 3.5 — INI write-back (fresh / ADD_IF_MISSING / save)**
- **File:** `src/core/main_config.cpp`.
- **Sites:**
  - fresh INI `:2465` → `cfg.set("SkyGfx","ivGradeEnable","0");` (key rename); keep the
    grade sliders `:2466-2474`;
  - `ADD_IF_MISSING` `:2578-2602` → add `ADD_IF_MISSING("SkyGfx","ivGradeEnable",
    (family ? "1" : "0"));` using the same family predicate as 3.3; **stop adding
    `ivMode`**; keep the eight `[GTAIV]` adds (live fields now read `-1` after
    migration, dead fields as stored);
  - `saveConfigTo` `:3002-3024` → write `ivGradeEnable`; **stop writing `ivMode`**
    (a stale legacy key left by an old file is ignored when the new key exists —
    never delete user keys); write `[GTAIV]` live aliases from the normalised `-1`
    fields and dead fields as stored.
- **Risks:** `ADD_IF_MISSING` must use the *effective* value (post-migration), exactly
  as the comment at `:2591-2593` requires; otherwise the next reload flips the state.
  Fresh INI no longer contains `ivMode` — old builds that only read `ivMode` will see
  the key absent and default from pipes (documented downgrade caveat).
- **Acceptance:** build; fresh install writes `ivGradeEnable=0` and no `ivMode`;
  existing INI + Save → `ivMode` untouched (stale), `ivGradeEnable` present, `[GTAIV]`
  live keys `-1`, dead keys preserved; reload is stable (no `[IVMigrate]` re-fire for
  live aliases).
- **Default path byte-identical:** rendering yes; the INI file gains one key name
  (`ivGradeEnable`) on fresh installs — unavoidable format change, old keys still read.

**Step 3.6 — drop the load-time façade receipt**
- **File:** `src/core/main_config.cpp`.
- **Sites:** delete `IV_Init()` `:3338-3341`; optionally emit one bounded
  `[IVGrade] enable=%d mask=0x%02X` line from `refreshIni` after `derivePipelineFromPipes`.
- **Acceptance:** `rg -n "IV_Init" src` → 0; load log contains `[Preset]`/`[IVGrade]`
  instead of `[IVMode] init`.
- **Default path byte-identical:** yes — `IV_Init` only logged.

---

### Wave 4 — Menu/UI: ordinary rows only (parallel steps; disjoint files)

**Step 4.1 — `menu_presets.cpp`**
- **File:** `src/core/menu_presets.cpp` (untracked new split file — snapshot first).
- **Sites:** delete family-sync block `:5-62` (`PipeFamilyIsIV`, `s_pipeFamilyWasIV`,
  `SyncIvModeFromPipeFamily`); delete snapshot block `:142-190`
  (`s_preIvConfig`, `s_ivSnapValid`, `ivModeRowEdit`); delete subsystem mirror
  `:192-220` (`s_ivSubUi`, `s_ivSubApplied`, `IvSubRowEdit`); delete IV subsystem
  preset block `:858-1039` (`IvPreset*`, `IvChoice*`, `s_ivPresets`, `s_ivChoice`);
  keep the grade preset block `:1256-1560` (`IvGrade*`) untouched;
  `ApplyPipelineFromMenu` `:67-115` — remove `wasIV`/`SyncIvModeFromPipeFamily`
  (`:74,111-114`) and add `config->colorFilter = COLORFILTER_GTAIV;` to the
  `PIPELINE_GTAIV` case `:96-98` (mirror Wave 3 step 3.2); delete `PipeRowEdit`
  `:117-124`.
- **Deletes:** all snapshot/sync/subsystem-preset machinery.
- **Risks:** the whole-`Config` snapshot was the documented correctness bug
  (`docs/reports/deep-audit-core.md:360`); removing it must not leave any row bound to
  `s_ivSubUi` (those rows are removed in 4.3). `menu_presets.cpp` contains embedded
  NUL bytes (binary-ish file) — edit with byte-safe tools, verify with
  `rg -a`.
- **Acceptance:** build; `rg -n "ivModeRowEdit|PipeFamilyIsIV|PipeRowEdit|IvSubRowEdit|IvPresetRowEdit|s_ivSubUi|s_preIvConfig" src` → 0; Style combo PS2/Xbox/PC/Vanilla paths
  still call `ApplyPreset` + `resetValues`.
- **Default path byte-identical:** yes — non-IV pipe rows performed the sync only when
  the family changed; with non-IV pipes the sync was a no-op.

**Step 4.2 — `menu_internal.h`**
- **File:** `src/core/menu_internal.h`.
- **Sites:** delete include `:29`; delete decls `:225-229` (`IvPreset*`, `IvSubRowEdit`),
  `:235-237` (`PipeFamilyIsIV`, `PipeRowEdit`), `:319` (`ivModeRowEdit`), `:347`
  (`s_ivSubUi`); keep grade decls `:217-223,341-345`.
- **Acceptance:** build (no dangling decls).
- **Default path byte-identical:** header-only, no runtime effect.

**Step 4.3 — `menu_settings.cpp`**
- **File:** `src/core/menu_settings.cpp`.
- **Sites:**
  - `:24,159-160,1927-1928` — `RG_IVGRADE` comment + gate read the grade field
    (still named `ivMode` until Wave 6; text becomes "IV grade is off…").
  - `:219-221` — delete `s_ivSubState`.
  - `:275-295` and `:1265-1291` — pipe rows keep their combos but drop the
    `PipeRowEdit` onEdit (pass `NULL`); help text loses the ivMode-sync promises.
  - `:317-322` — replace the Main "IV mode" snapshot row with an ordinary
    `A("ivGradeEnable", "GTA IV grade", RK_BOOL, &config->ivGradeEnable, …, NULL, …)`
    (key renamed in Wave 6; until then bind `&config->ivMode` with key `"ivMode"` and
    rename both in 6.1).
  - `:886-896` — GTA IV section master row: same ordinary bool, `onEdit = NULL`.
  - `:898-966` — grade bits/preset/sliders unchanged (normal grade component).
  - `:984-1015` — delete live subsystem rows `:985-996,1001-1004`; **keep** dead rows
    `:997-1000,1005-1015` (`RK_STATIC`, `[dead]`, truly dead) but reword help to
    "stored, saved, [IVDeadKey]; no consumer" (drop `IV_Sub` mentions).
  - `:1017-1044` — delete `ivPreset` combo + cross-mix note.
  - `:1687-1729` — `kKeyDefaults`: replace the `ivMode` entry with the new grade key,
    delete `ivPreset`, keep the eight `iv*` defaults (dead keys + grade tunables).
  - `:1978-1997` — delete the `RowWarnReason` ivMode mismatch body (function may stay
    returning `NULL`, or be removed with its two call sites `menu_rows.cpp:415,495`).
  - `:2190-2196` — coverage grouping: grade key joins the postfx/grade group, not
    CG_PIPELINES.
- **Risks:** live-pointer rows — after 4.1 no row points at `s_ivSubUi`; all remaining
  rows bind `config` fields directly (the normal pattern). `GetSettingRows` cache is
  keyed by the `config` pointer (`menu_settings.cpp:1597-1605`), unaffected.
- **Acceptance:** build; `rg -n "ivBuilding|ivVehicle|ivColorFilter|ivTone|ivPreset|PipeRowEdit|ivModeRowEdit" src/core/menu_settings.cpp`
  → only dead rows/comments; grade toggle flips the pass without touching pipes;
  dead rows still render `[dead]`.
- **Default path byte-identical:** yes — non-IV rows and pipe combos write the same
  fields; only the removed onEdit hooks (which were no-ops off the IV boundary) disappear.

**Step 4.4 — `menu_sections.cpp`**
- **File:** `src/core/menu_sections.cpp`.
- **Sites:** section description `:120-125` → grade-only wording (no façade/subsystems);
  `EffectSwitchOn` `:389` → grade field; `DrawEffectiveSummary` `:721-731` — delete
  the two mismatch warnings and the "IV pipe family … auto-syncs" line, print
  `grade=%d` from the field; diagnostics `:817-818` rekey.
- **Acceptance:** build; summary shows `grade=0/1` and no "family mismatch" text.
- **Default path byte-identical:** display-only.

**Step 4.5 — `menu_rows.cpp`**
- **File:** `src/core/menu_rows.cpp`.
- **Sites:** delete `ivPreset` sync `:92-93`; keep `ivGradePreset` sync `:94-95`.
- **Acceptance:** build; no reference to `IvPresetSyncChoice`.
- **Default path byte-identical:** the removed hook only ran for the deleted row.

**Step 4.6 — `debugmenu_ui.cpp`**
- **File:** `src/core/debugmenu_ui.cpp`.
- **Sites:** delete `IvGradePresetSelectByName` + `ApplyIvPresetStack` `:921-968`;
  Style combo `:979-1015` — the `presetIdx==6` branch and the "IV" button become
  `ApplyPreset(config, PRESET_IV_PC); resetValues();` (identical to the PS2/Xbox/PC
  buttons `:1009-1013`); delete the `PipeRowEdit()` calls `:992,996`; delete
  `s_pipeFamilyWasIV = PipeFamilyIsIV();` `:1097-1101`; rewrite the derive comment
  `:1188-1196` (no IVMode_ApplyDefaults).
- **Risks:** `styleStr` index 6 still maps to `PRESET_IV_PC`; do not change the index
  mapping (it is display-only).
- **Acceptance:** build; Style "GTA IV" and the "IV" button apply exactly the preset
  row (log one `[Preset]` line); no `ApplyIvPresetStack` symbol remains.
- **Default path byte-identical:** non-IV Style entries unchanged.

**Step 4.7 — `menu_inject.cpp`**
- **File:** `src/core/menu_inject.cpp`.
- **Sites:** `:132` label `"GTA IV Mode"` → `"GTA IV Grade"`; `offsetof(Config, …)`
  stays on the grade slot (renamed in Wave 6); no onEdit exists here, so the raw toggle
  now flips only the grade — it can no longer activate pipes/shaders by itself.
- **Acceptance:** build; pause-menu toggle changes `[PostFX] IVGrade GATE` only; pipes
  and `[VehIV]`/`[IVBld]` unchanged.
- **Default path byte-identical:** with grade off the toggle does nothing visible.

---

### Wave 5 — Delete the mode files + lifecycle (serial after Waves 2–4)

**Step 5.1 — remove façade/lifecycle references**
- **Files:** `src/skygfx.h`, `src/core/main.cpp`, `src/core/main_internal.h`.
- **Sites:** `skygfx.h:1689-1690` delete `IVMode_*` declarations (keep `PS2Mode_*` etc
  for the dead TUs); `main.cpp:907-911` delete the `__try{IV_Shutdown();}__except`
  block (leave `Shadows_Shutdown`/`Ragdoll_Shutdown` blocks untouched);
  `main_internal.h:31` delete the façade include.
- **Risks:** C2712 — only remove the SEH block; do not add C++ objects to the
  remaining `__try` scopes.
- **Acceptance:** build; `rg -n "IV_Shutdown|IVMode_ApplyDefaults|IVMode_GetPreset" src`
  → 0.
- **Default path byte-identical:** the removed code only logged on shutdown.

**Step 5.2 — delete the mode TUs**
- **Files:** delete `src/render/iv_mode.cpp`, `src/render/iv_mode_modular.h`,
  `src/render/iv_mode_modular.cpp`; edit `build/skygfx.vcxproj`.
- **Sites:** vcxproj — remove `ClCompile ..\src\render\iv_mode.cpp` (`:245`),
  `ClCompile ..\src\render\iv_mode_modular.cpp` (both `:244` and `:246` — dedupe),
  `ClInclude ..\src\render\iv_mode_modular.h` (both `:144` and `:179` — dedupe).
- **Risks:** the vcxproj is shared with the build lane — serialize; also check
  `build/skygfx.vcxproj.filters` (no IV entries today). `fast_build.py` reads the
  vcxproj; a stale entry = build break.
- **Acceptance:** `python tools/fast_build.py` green; `rg -n "iv_mode" build/ src/` → 0
  (except docs); ASI deploys.
- **Default path byte-identical:** the deleted TUs had no remaining callers.

---

### Wave 6 — Final rename `ivMode` → `ivGradeEnable` + receipt/label cleanup (serial, last)

**Step 6.1 — mechanical field/key rename (same slot, no behaviour change)**
- **Files:** `src/skygfx.h` (`Config::ivMode` `:489` → `ivGradeEnable`;
  `PresetConfig::ivMode` `:311` → `ivGradeEnable`), `src/core/presets.cpp:45`,
  `src/core/presets_table.cpp` (format comment + grade column), `src/core/presets_vanilla.cpp:44`,
  `src/core/main.cpp:425` (X-macro), `src/core/main_config.cpp` (read `:1789-1793`,
  save `:3003`, `ADD_IF_MISSING` `:2581`, migration logs, `[GTAIV]` comments),
  `src/core/menu_inject.cpp:132` (`offsetof`), `src/core/menu_sections.cpp:389,725-731,817-818`,
  `src/core/menu_settings.cpp` (row keys `ivGradeEnable`, `kKeyDefaults` `:1687`,
  coverage `:2194`, gate text), `src/core/menu_presets.cpp` (comments),
  `src/core/debugmenu_ui.cpp` (comments), `src/render/postfx_receipts.cpp:661`,
  `src/render/postfx_wfreceipt.cpp:290`, `src/render/postfx_colourfilter_switch.cpp:57-59`,
  `src/render/postfx_ivgrade_draw.cpp:183-184`, `src/render/buildingPipe.cpp:1985-1986`,
  `src/render/pipeline_shaders.cpp:509`.
- **INI keys:** row/key names become `ivGradeEnable` everywhere (menu key, `kKeyDefaults`,
  coverage, `cfg.get/set`); the *string* `"ivMode"` survives only as the legacy alias
  read in `main_config.cpp` (Wave 3 step 3.3).
- **Dead TUs (optional, same step):** update `c->ivMode = 0` in
  `custom_mode.cpp/mobile.cpp/pc_patched_mode.cpp/ps2_mode.cpp/xbox_mode.cpp` or delete
  those files (not in the vcxproj). Optional dead-mode cleanup: drop `MODE_GTAIV` from
  `modeManager.h:37` and its `ModeManager_GetAlias` case `debugmenu_ui.cpp:1931`.
- **Risks:** pure rename; `offsetof(Config, ivGradeEnable)` must be recompiled
  everywhere (full rebuild). Keep the Config slot in place — no offset shift.
- **Acceptance:** full rebuild; greps (post-wave):
  ```
  rg -n "\bivMode\b" src            # only the legacy INI key string(s) in main_config.cpp
  rg -n "IV_Sub\(|IV_LegacyActive|IV_SetSub|IVMode_ApplyDefaults|IVMode_GetPreset|IV_ApplyPipeline|IV_Init|IV_Shutdown" src   # 0
  rg -n "ivModeRowEdit|PipeFamilyIsIV|ApplyIvPresetStack|s_ivSubUi|IvSubRowEdit" src   # 0
  rg -n "\[IVMode\]|\[IVModeSrc\]" src   # 0
  rg -n "ivGradeEnable" src         # present in skygfx.h, presets*, main_config, menus, postfx
  rg -n "\[IVBld\]|\[VehIV\]|\[IVDeadKey\]|\[IVMigrate\]" src   # present
  ```
- **Default path byte-identical:** rename-only; no logic touched.

## 6. Rollback / safety

1. **Snapshot before each wave** into a temp dir outside the repo. Critical: many files
   are *untracked* in git (`?? src/core/main_config.cpp`, `?? src/core/menu_presets.cpp`,
   `?? src/render/iv_mode_modular.*`, most `menu_*`/`postfx_*` splits) — `git checkout`
   cannot restore them. `buildingPipe.cpp`/`vehiclePipe.cpp` are tracked but already
   modified by a concurrent lane.
2. **Default-off identity test (every wave):** run with a non-IV config
   (`ivMode/ivGradeEnable=0`, `buildingPipe=PS2/XBOX/PBR`, `vehiclePipe≠CAR_GTAIV`,
   `colorFilter≠GTAIV`, no `[GTAIV]` live keys, `legacyFaithful=0` and `=1`):
   - `[PostFX] IVGrade GATE … -> SKIP` and no `[PostFX] DrawIVGrade:` line;
   - no `[IVBld]`, no `[VehIV]`/`[VehIVpost]`, `[BldDraw] iv=0`;
   - `[PostFX] CF-SRC` pipeline/bp/vp/cf fields identical to Wave-0 baseline;
   - `[PipeShaders] … ivBldWant=0 ivVehWant=0`;
   - fixed-capture A/B of one outdoor frame (byte-compare or perceptual diff).
3. **IV-on identity test (after Wave 3):** `PRESET_IV_PC` (or `pipeline=GTAIV`)
   produces `bp=2 vp=9 cf=7 grade=1`, `[IVBld]`, `[VehIV]`+`[VehIVpost]` pairs,
   `[PostFX] IVGrade GATE … -> RUN`, `[Preset] applied=IV PC`.
4. **Receipt contract after the rework:**
   | receipt | status |
   |---|---|
   | `[Preset] applied=…` (new, from `ApplyPreset` or menu) | must exist on preset apply |
   | `[IVGrade] enable=%d mask=0x%02X …` (renamed from the GATE line) | must exist (throttled) |
   | `[IVMigrate] key=… value=… -> field=…` | once per legacy key per parse |
   | `[IVDeadKey] key=ivWater/ivShadows/ivPeds/ivWeather/ivSaturation/ivCurves` | unchanged, must exist |
   | `[IVBld]`, `[VehIV]`, `[VehIVstate]`, `[VehIVpost]`, `[VehIVpre]`, `[VehIVfx]`, `[VehIVfault]`, `[IVFallback]` | unchanged, must exist under IV pipes |
   | `[IVMode]`, `[IVModeSrc]`, `[Menu] pipe family … ivMode …` | must be **absent** |
5. **Rollback unit:** each wave is one commit/patch set; revert the wave's file set
   wholesale (Wave 5's file deletions revert by restoring the three files + vcxproj).
   Because Waves 2–4 leave `iv_mode_modular.*` compiled but unreferenced, any intermediate
   state still builds — do not delete the façade before Waves 2–4 are green.
6. **Concurrent-lane guard:** serialize Wave 2 with whatever lane is editing
   `vehiclePipe.cpp`/`buildingPipe.cpp` (they currently carry the `vehIvFence*` SEH
   additions); serialize Wave 5 with the build lane (`skygfx.vcxproj`).

## 7. Parallel vs serialize map

| can run in parallel (disjoint files, after Wave 1) | must serialize |
|---|---|
| Wave 2 steps 2.1–2.4 (buildingPipe ‖ vehiclePipe ‖ pipeline_shaders ‖ postfx_*) | Wave 1 before everything (schema) |
| Wave 3 (main_config only) ‖ Wave 2 ‖ Wave 4 (menu files) — three disjoint file sets | Wave 5 after 2+3+4 (needs zero references) |
| Wave 4 steps 4.1–4.7 (menu_presets ‖ menu_internal ‖ menu_settings ‖ menu_sections ‖ menu_rows ‖ debugmenu ‖ menu_inject) | Wave 6 after 5 (rename sweep) |
| — | `build/skygfx.vcxproj` only inside Wave 5; never parallel with another build-lane edit |
| — | `main_config.cpp` is single-owner: no parallel writer ever |
| — | `vehiclePipe.cpp` / `buildingPipe.cpp`: serialize with the concurrent SEH-fence lane |
| — | `menu_presets.cpp` (untracked): snapshot + single writer |

## 8. Contradictions found in the tree

1. **Façade "not on disk" comments are false.** `buildingPipe.cpp:19-51`,
   `vehiclePipe.cpp:29-61`, `postfx_state.cpp:133-160`, `pipeline_shaders.cpp:10-18`
   all keep `__has_include("iv_mode_modular.h")` fallbacks claiming the header is
   missing; the header exists and is listed (twice) in `build/skygfx.vcxproj:144,179`.
   The fallbacks are dead code.
2. **Duplicate vcxproj entries:** `iv_mode_modular.h` (`:144`,`:179`) and
   `iv_mode_modular.cpp` (`:244`,`:246`).
3. **Stale cross-references:** `iv_mode.cpp:15,28-31` cites `vehiclePipe.cpp:2177`,
   `postfx.cpp:1423`, `buildingPipe.cpp:290-292` — all pre-split line numbers;
   `main_config.cpp:2578-2580` cites `:1896`/`:3576` for reads that are now at
   `:1791`/`:1824`.
4. **`IVMode_ApplyDefaults` over-claims parity with the preset table:** it zeroes
   `detailMaps/stochastic/doglare/neoWaterDrops/envMapSize/envMapFarClipMult`
   (`iv_mode.cpp:121-126`) but the IV preset rows have no such columns
   (`presets_table.cpp:61-64`) — the "matching iv_preset / preset table" comment
   (`iv_mode.cpp:92`) is wrong. Wave 1 fixes this by adding the columns.
5. **`pipeline=GTAIV` ≠ IV preset:** the locked-preset case sets only pipes
   (`main_config.cpp:1127-1133`) while the IV rows also set `colorFilter=GTAIV`; a bare
   `pipeline=GTAIV` INI therefore ran with `COLORFILTER_PC` (`main_config.cpp:1595`).
6. **`ivColorFilter=1` is inert off the GTAIV filter:** the dispatch table only calls
   `cfPassGTAIV` for `COLORFILTER_GTAIV` (`postfx_colourfilter_dispatch.cpp:95-105`),
   so the façade override can only *disable* the bypass, never enable it — yet the menu
   presents it as a symmetric On/Off gate.
7. **Three co-owners of `ivMode`:** `IVMode_ApplyDefaults` (`iv_mode.cpp:108`),
   `derivePipelineFromPipes` (`main_config.cpp:451-483`) and
   `SyncIvModeFromPipeFamily` (`menu_presets.cpp:47-62`), plus a fourth raw writer in
   the pause menu (`menu_inject.cpp:132`).
8. **SMAA inconsistency:** the checkbox path preserves SMAA (`iv_mode.cpp:102-106`)
   but the Style-combo path calls `ApplyPreset(PRESET_IV_PC)` first, whose row sets
   `smaaEnable=0` (`presets_table.cpp:62-64`) — two different "turn IV on" results.
9. **`ivGradeMask=0` docs are stale:** `docs/reports/iv-settings-audit.md` §4 #1 says
   mask 0 resolves to all-on; the current code treats 0 as all-off
   (`postfx_ivgrade_draw.cpp:74-77`, menu comment `menu_presets.cpp:1276-1279`).
10. **Opposite plan on disk:** `docs/plans/iv-mode-modular.md` targets a *stronger*
    per-subsystem façade (M1–M4). This plan supersedes it for the user's directive;
    mark that document superseded when this plan is executed.
11. **Dead mode manager:** `modeManager.h` advertises `MODE_GTAIV` profiles but the
    implementation is an inert stub (`debugmenu_ui.cpp:1915-1935` returns
    `MODE_NONE`); the menu badge at `menu_settings.cpp:2092-2104` therefore always
    shows nothing.
12. **Concurrent edits:** `vehiclePipe.cpp` gained `vehIvFencePre/Draw/Fx` SEH wrappers
    and `buildingPipe.cpp` is modified during this audit (`git status`); all line
    anchors above are re-verify-before-edit.

## 9. Unverified / deferred

- Exact visual A/B of the six new preset columns (Wave 1) needs a run; the values are
  copied verbatim from `IVMode_ApplyDefaults` (`iv_mode.cpp:121-126`), so intent is
  verified, pixels are not.
- `applyLegacyFaithfulOverrides` (`main_config.cpp:956-1018`) does not mention the
  grade field today; whether legacyFaithful should also force `ivGradeEnable=0` is a
  **deliberate non-goal** of this plan (would change `legacyFaithful=1` + old
  `ivMode=1` behaviour). Flag for a follow-up ticket.
- The dead `*_mode.cpp` TUs and `MODE_GTAIV` cleanup are optional; they are not in the
  build and cannot break the rework.
- `docs/INI Configuration.md` / `docs/Backwards Compatibility.md` still document
  `ivMode` as a live key; update them when Wave 6 lands (out of this lane's write
  scope).

---

Fix type: docs | Duration: 2026-12-24T05:05:33Z–2026-12-24T05:32:20Z | Files: docs/reports/iv-mode-rework-plan.md