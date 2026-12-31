# IV rework (Waves 1-6) landing audit — read-only

Lane: `fixer` (audit). Tree state audited: working tree at 2026-12-24T05:44Z, after
`docs/reports/iv-mode-rework-plan.md` Waves 1-6 landed. No source edits, no build run.

## TL;DR — what can break

1. **HIGH — `pipeline=GTAIV` / `gamePreset=IV` on load loses `colorFilter=GTAIV`.**
   `main_config.cpp:1057-1062` sets `colorFilter = COLORFILTER_GTAIV` for
   `PIPELINE_GTAIV`, but the unconditional colour-filter read at
   `main_config.cpp:1531` (`StrAssoc::get(colorFilterMap, cfg.get("SkyGfx","colorFilter",""))`,
   `""` → `COLORFILTER_PC`) overwrites it whenever the INI has no explicit
   `colorFilter=` key. Only PBR is re-forced (`main_config.cpp:1537-1545`);
   `derivePipelineFromPipes` (`main_config.cpp:400-414`) also only forces the PBR
   filter. Result: a minimal/fresh INI with `pipeline=GTAIV` (or
   `gamePreset=12` / IV PC, or `pipelineOverride=4`) loads as `bp=2 vp=9 **cf=2**
   grade=1`, not `cf=7`; `cfPassGTAIV` never runs and the IV colour-filter bypass is
   absent. Fails plan §3.2 acceptance ("fresh `pipeline=GTAIV` INI ⇒ bp=2 vp=9 cf=7")
   and §6.3 ("IV-on identity test"). Saved INIs that already contain
   `colorFilter=GTAIV` and the menu `ApplyPreset(PRESET_IV_PC)` path are unaffected.
2. **HIGH (contract) — `[Preset] applied=…` receipt does not exist.**
   `presets.cpp` only logs `[Preset] ApplyPreset(NULL, …)` (`:9`) and
   `[Preset] preset=… out of range` (`:15`). No success receipt on any
   `ApplyPreset` call (menu IV button, Style combo, `gamePreset` load). Plan §6.3/§6.4
   requires "`[Preset] applied=…` must exist on preset apply".
3. **MED — grade family default is computed before `[GTAIV]` aliases**
   (`main_config.cpp:1727-1733` vs alias block `:1759-1822`). An old INI with only
   `[GTAIV] ivBuilding=1` (or `ivVehicle=1` / `ivColorFilter=1`) and no
   `ivMode`/`ivGradeEnable` migrates the pipe but leaves `ivGradeEnable=0`. Same as
   the old `ivMode` default (0) unless `ivMode=1` was present, so low blast radius;
   still worth noting if "IV pipe implies grade on" was expected.
4. **MED/LOW — `[SkyGfx]`-located legacy alias is lost on the second load.**
   `readint2` → `iniGet2` (`main_config.cpp:723-736`) falls back `[GTAIV]` → `[SkyGfx]`.
   If an old INI stores the alias under `[SkyGfx]` (`ivBuilding=1`, `buildingPipe=PS2`)
   and has no `[GTAIV]` section: load 1 migrates buildingPipe→GTAIV in memory, then
   `ADD_IF_MISSING` (`main_config.cpp:2580-2587`) writes `[GTAIV] ivBuilding=-1` and
   rewrites the file — but `buildingPipe=PS2` (existing key) is not rewritten. Load 2
   reads `[GTAIV] ivBuilding=-1` (shadows `[SkyGfx] ivBuilding=1`), keeps
   `buildingPipe=PS2` → the migration is silently undone until the user saves.
5. **LOW — dangling extern declarations** in `menu_internal.h:326` (`s_ivChoice`),
   `:332` (`s_ivPresetNames`), `:340` (`s_pipeFamilyWasIV`) — no definitions and no
   readers anywhere in `src/`; harmless today, link error if anything ever uses them.
6. **LOW — stale comments/labels** (see §6); no runtime effect.

---

## 1. Preset table + `ApplyPreset` — PASS

- `presets_table.cpp:65-68`: both IV rows (`"IV Xbox 360"`, `"IV PC"`) decode to
  `bp=BUILDING_GTAIV(2) vp=CAR_GTAIV(9) cf=COLORFILTER_GTAIV(7) ps2Mod=0 dualPass=0
  radiosity=0 doRadiosity=0 vcsTrails=0 pedShadows=-1 stencilShadows=-1 grainFilter=0
  infrared=0 nightVision=0 ssao=0 smaaEnable=-1 smaaPreset=0 ivGradeEnable=1
  detailMaps=0 stochastic=0 doglare=0 neoWaterDrops=0 envMapSize=256
  envMapFarClipMult=1.0f`. Field count matches `PresetConfig` (`skygfx.h:292-320`,
  17 int + 5 int + 1 float after `name`).
- All non-IV rows: grade column `0`, six new columns `-1`/`-1.0f`, smaaEnable
  unchanged 0/1 (`presets_table.cpp:33-62,71-160`). Vanilla rows `-1` are correct —
  `ApplyVanillaBaseline` sets the extras itself (`presets_vanilla.cpp:83,87,109-112`).
- `presets.cpp:41-42` guards `smaaEnable >= 0` (IV row `-1` leaves live SMAA alone);
  `:49-54` guard each new column with `>= 0` / `>= 0.0f`; `:47` copies
  `ivGradeEnable` unconditionally. `smaaPreset` → `_reserved_smaaPreset` (`:46`).
  Non-IV rows therefore perform no new writes (byte-identical to pre-rework).
- `presets_vanilla.cpp:44` renamed to `ivGradeEnable = 0`.

## 2. `main_config.cpp` — migration, writes, derivation

Verified good:
- Legacy `[SkyGfx] ivMode` fallback (`main_config.cpp:1718-1727`): new key
  `ivGradeEnable` wins; `ivMode` read only when new key absent, logs
  `[IVMigrate] key=ivMode value=%d -> ivGradeEnable`; absent both →
  IV pipe/filter family default (`:1728-1731`).
- `[GTAIV]` aliases (`:1759-1822`): explicit alias value wins over explicit
  `buildingPipe`/`vehiclePipe`/`colorFilter`/`ivGradeEnable` keys because the block
  runs after those reads; `1` maps to GTAIV, `0` maps back to PS2/PS2/PC/grade 0;
  `ivTone` overrides the grade after the `ivMode` migration (documented order);
  live fields normalised to `-1` in memory (`:1805-1808`) then saved as `-1`
  (`:3004-3011`); dead keys stored verbatim + `[IVDeadKey]` (`:1811-1818`); a
  second `derivePipelineFromPipes` runs when pipes changed (`:1820-1821`).
- `derivePipelineFromPipes` (`:338-415`): ivMode sync block/statics/`[IVModeSrc]`
  removed; rules 1-7 and PBR rule-3 lock unchanged; `refreshIni` still calls it
  (`:457`) and emits `[IVGrade] enable=%d mask=0x%02X` (`:459-460`).
- `PIPELINE_GTAIV` sets `colorFilter=COLORFILTER_GTAIV` (`:1061`), mirroring PBR —
  **but see finding 1: overridden at `:1531`**.
- Fresh INI (`:2384-2459`): writes `ivGradeEnable=0` (`:2450`), no `ivMode`.
- `ADD_IF_MISSING` (`:2567`): adds `ivGradeEnable` with the effective
  post-migration value; no `ivMode` add; `[GTAIV]` live keys written from the
  normalised `-1` fields (`:2580-2587`).
- `saveConfigTo` (`:2990`): writes `ivGradeEnable`; no `ivMode` write (stale legacy
  key in an existing file is preserved by `DirtyIni` merge, intended "never delete").
- `applyLegacyFaithfulOverrides` untouched, still forces PS2/PC pipes
  (`:889-951`), called before write-back (`:2679`).

Semantic changes for old configs (intended by plan §1.2, flag for release notes):
- `ivMode=1` no longer engages IV building/vehicle shaders when the pipes are not
  GTAIV (old façade predicate was `ivMode || pipe`). It now only sets the grade
  bool. Old INI `ivMode=1` + `buildingPipe=PS2` → grade on, PS2 building swap.
- Old `[GTAIV] ivBuilding=1` now rewrites `buildingPipe` to `GTAIV` even when the
  INI selected `buildingPipe=PBR` (migration table, `:1766-1771`).
- Menu pipeline dropdown `GTAIV` (`menu_presets.cpp:34-36`) sets pipes+filter but
  no longer auto-enables the grade (old derive sync did). Only the IV preset row
  (`ApplyPreset(PRESET_IV_PC)`) sets `ivGradeEnable=1`. Intended per plan, but a
  user who picked `GTAIV` from the Unified pipeline combo previously got the grade
  via the derive sync.

## 3. Menu

- Two grade rows keyed `ivGradeEnable`: `menu_settings.cpp:314` (Main > Effects,
  "GTA IV grade") and `:891` (GTA IV > Grade, "IV grade on"), both `RK_BOOL` bound
  to `&config->ivGradeEnable`, `onEdit = NULL`. Duplicate key is intentional, but
  the comment at `:884-885` ("no key is listed twice") is now false; only
  `GetCoverageRows` dedupes (`:2217-2225`).
- Pause menu: `menu_inject.cpp:132` label `"GTA IV Grade"`, `offsetof(Config,
  ivGradeEnable)`, toggle only (pipes untouched). Enum name `OPT_IV_MODE` `:108`
  is a stale identifier only.
- Preset apply from menu: `debugmenu_ui.cpp:947-949` (Style combo idx 6) and
  `:965` ("IV" button) call `ApplyPreset(config, PRESET_IV_PC); resetValues();`.
  No `ApplyIvPresetStack` / `PipeRowEdit` / snapshot-rollback / `IV_ApplyPipeline`
  call remains (`rg` → 0).
- `ApplyPipelineFromMenu` (`menu_presets.cpp:9-49`) GTAIV case sets
  `colorFilter=COLORFILTER_GTAIV`; `buildingPipe`/`vehiclePipe` rows have no
  onEdit (`menu_settings.cpp:282-285`).
- `menu_sections.cpp:120-122,386,718-722,808-809`, `menu_rows.cpp:60-95`,
  `menu_settings.cpp:24,159-160,1624,1661-1667,1865-1866,2125-2126`: all rekeyed to
  `ivGradeEnable` / "grade=%d"; dead `[GTAIV]` rows kept `RK_STATIC` `[dead]`.

## 4. Runtime consumers — PASS

- `buildingPipe.cpp:1791`: `wantIVBuilding = config && buildingPipe == BUILDING_GTAIV && !bldLegacyFaithful()`; `ivBound :1792`; `[IVFallback] :1944,2021`, `[IVBld] :1989` intact.
- `vehiclePipe.cpp:542`: c28 prelight gate `config && vehiclePipe == CAR_GTAIV`; `:568` `ivPath = config && vehiclePipe == CAR_GTAIV`; IV body, fences, `[VehIV*]` receipts unchanged.
- `pipeline_shaders.cpp:376-386`: `PipeIvBuildingWant`/`PipeIvVehicleWant` direct pipe checks; receipt `:555-568`.
- `postfx_ivgrade_draw.cpp:191`: gate `if(!config || !config->ivGradeEnable) return;`; mask early-out `:199-201`; SEH copy `:262-301`; gate log `:183`.
- `postfx_colourfilter_dispatch.cpp:74-96`: `cfPassGTAIV` bypass unconditional; table entry for `COLORFILTER_GTAIV`.
- `postfx_colourfilter_switch.cpp:57-59` `ivGradeEnable=%d`; `:499` `DrawIVGrade(colorFilter)`; `postfx_receipts.cpp:649,661` and `postfx_wfreceipt.cpp:277,290` renamed.
- Leftover grep (`rg` over `src/`): `ivMode` only as legacy INI key strings in
  `main_config.cpp:1719,1725`; `IV_Sub(`/`IV_IsActive`/`IV_LegacyActive`/`IV_SetSub`/
  `IV_ApplyPipeline`/`IV_Init`/`IV_Shutdown`/`iv_mode_modular`/`ivModeRowEdit`/
  `PipeRowEdit`/`PipeFamilyIsIV`/`ApplyIvPresetStack`/`s_ivSubUi`/`IvSubRowEdit` = 0.
  `src/render/iv_mode*` deleted; `build/skygfx.vcxproj` has no `iv_mode` entry.
  Dead unbuilt TUs (`custom_mode/mobile/pc_patched_mode/ps2_mode/xbox_mode.cpp`)
  updated to `ivGradeEnable`.

## 5. Receipt contract

| receipt | status |
|---|---|
| `[Preset] applied=…` | **MISSING** (only NULL/out-of-range logs, `presets.cpp:9,15`) |
| `[IVGrade] enable=%d mask=0x%02X` | present `main_config.cpp:459-460` (refreshIni only, not throttled, not per-frame); draw gate still `[PostFX] IVGrade GATE:` `postfx_ivgrade_draw.cpp:183`; also `[IVGrade] op=` `:126`, `[IVGradeMask]` `:137` |
| `[IVMigrate]` | present `main_config.cpp:1725,1771,1775,1782,1786,1793,1797,1801` |
| `[IVDeadKey]` | present `main_config.cpp:881` via `:1742,1743,1815-1818` (fires every parse even when keys absent) |
| `[IVBld]` / `[IVFallback]` | present `buildingPipe.cpp:1989` / `:1944,2021` (+ `vehiclePipe.cpp:627,635,836,844`) |
| `[VehIV]`, `[VehIVpre]`, `[VehIVdraw]`, `[VehIVfx]`, `[VehIVstate]`, `[VehIVpost]`, `[VehIVfault]` | present `vehiclePipe.cpp:245,260,289,331,424,442,446,763,779,894` |
| `[IVMode]`, `[IVModeSrc]` | absent (good) |

## 6. Stale comments (no runtime effect)

- `skygfx.h:998-999`: "`ivGradeMask` … 0 is treated as 0x7F" — actual semantics are
  0 = no grade (`postfx_ivgrade_draw.cpp:194-201`, `ResolveIvGradeMask` returns
  `raw & IVG_ALL`).
- `postfx_ivgrade_draw.cpp:178-181`: claims `derivePipelineFromPipes` flips
  `ivGradeEnable` and cites `presets.cpp:130` — both false now.
- `debugmenu_ui.cpp:327-328`: "grade sliders + ivGradeEnable master + subsystem
  switches" — subsystems removed.
- `menu_settings.cpp:884-885`: "no key is listed twice" — `ivGradeEnable` is listed
  at `:314` and `:891`.
- `menu_inject.cpp:108`: enum name `OPT_IV_MODE` (label is correct "GTA IV Grade").

## Recommended fixes (for a follow-up edit lane)

1. `main_config.cpp:1531`: guard the colour-filter read (only assign when the key
   is present, or skip `COLORFILTER_PC` default under `PIPELINE_GTAIV`), or re-force
   `COLORFILTER_GTAIV` for the GTAIV pipeline next to the PBR force at `:1537`.
   Verify fresh `pipeline=GTAIV` ⇒ `cf=7` and explicit `colorFilter=PC` still wins.
2. `presets.cpp`: emit one bounded `[Preset] applied=%s(%d) bp=%d vp=%d cf=%d grade=%d`
   on the success path (`dbglog` or `dbglog_first` per preset).
3. Move the grade family default (`main_config.cpp:1727-1733`) after the `[GTAIV]`
   alias block, or recompute `ivGradeEnable` family default when aliases changed
   pipes and neither `ivGradeEnable`/`ivMode`/`ivTone` was present.
4. Make `ADD_IF_MISSING` for `[GTAIV]` live aliases not shadow a `[SkyGfx]` fallback
   (e.g. only add `[GTAIV]` live keys when the `[SkyGfx]` fallback is also absent),
   or persist migrated `buildingPipe`/`vehiclePipe`/`colorFilter` on the dirty write.
5. Delete the three dangling externs in `menu_internal.h:326,332,340` and fix the
   stale comments in §6.

Fix type: audit | Duration: 2026-12-24T05:44:24Z–2026-12-24T05:45:41Z | Files: docs/reports/iv-rework-audit.md
