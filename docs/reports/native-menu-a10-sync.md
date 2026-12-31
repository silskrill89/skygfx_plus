# Native menu A10 — PresetChoice sync + MASK/noise ENUM shims + generic edit-shim parity

Lane: Agent A10 (ch 81). Single-writer token held for `src/core/menu_native.cpp`,
`src/core/menu_native_bridge.cpp`, `src/core/menu_native.h`. `menu_presets.cpp` was NOT
modified (the four sync helpers are already exported through `menu_internal.h`, so the
bridge calls them directly; no shared dispatcher edit was needed). `menu_core.*` untouched.

Start: 16:27:46 UTC (2026-12-25). End: see footer.

## What landed (ch 81 steps 1–8)

1. **`NativeBridge_RowSyncChoice(row)`** (`menu_native_bridge.cpp:248`): dispatches by exact row
   key to the existing shared helpers — `reflectionStyle` → `ReflectionStyleSyncChoice`,
   `radiosityType` → `RadiositySyncChoice`, `waterPreset` → `WaterPresetSyncChoice`,
   `ivGradePreset` → `IvGradePresetSyncChoice`. NULL row/key/config safe; returns 1 when the key
   is a PresetChoice row. Called:
   - before every section page build — `menu_native.cpp:526-533` (PT_SECTION row scan, every
     MERK_ENUM row on the page goes through the dispatcher);
   - before editing an ENUM row — `menu_native.cpp:630-633` (`ApplySettingEdit`, MERK_ENUM, before
     `RowGetInt`, so `s_radChoiceInit`/`s_waterChoiceInit`/`s_ivGradeChoiceInit` exist and the
     active index is honest before the ±1 step).
2. **No duplicated choice state**: `s_*Choice.active` remains the row `ptr`; names come from
   `NativeBridge_RowEnumCount/Name` (already include `Custom`); the bridge only reads
   `active`/`customIndex` for the receipt and tracks last emitted state in a 4-slot POD table.
3. **MASK generic bit RMW** (`menu_native_bridge.cpp:125-140`): `NativeBridge_RowSetInt` RK_MASK now
   does `*(int*)r->ptr |= r->base` / `&= ~r->base`; `FinishRowEdit` then calls `r->onEdit`
   (`IvGradeMaskRowEdit`) so the IV grade combo flips to Custom like ImGui
   (`menu_presets.cpp:1173-1189`). Fallback kept for rows with no `onEdit` and `ptr ==
   &config->ivGradeMask`: `IvGradeMaskSet(r->base, v != 0)` (idempotent).
4. **NOISEQ** (`menu_native_bridge.cpp:176-192`, `menu_native.cpp:684-697`): display now matches
   ImGui (`menu_rows.cpp:117-140`) — `s_noise[shown]` where `shown = q<=3 ? q : (q>3 ? 3 : -1)`,
   else `invalid (q=%d)` (no more `"32 px (q=0)"`). Cycle via `NativeBridge_MenuGet/SetNoiseQuality`
   over 0..3; q>=3 enters at the 1024 px index (3), q<0 enters at 0, and only 0..3 is ever written
   (old code could write negative values). `q>=3 -> 1024` preserved.
5. **onEdit shim audit** (all 19 shims from `native-menu-feature-parity.md:104-125`):
   - Every native edit (`ApplySettingEdit`, `menu_native.cpp:604-735`) is raw write via
     `NativeBridge_RowSetInt/Float` (or MenuSetNoiseQuality) → `NativeBridge_FinishRowEdit(row,1)`
     inside `__try` (SEH fallback `resetValues()` preserved) → `PersistConfigAndExtras()`.
   - `NativeBridge_FinishRowEdit` (`menu_native_bridge.cpp:267-275`) calls `FinishRowEdit(*r, true)`
     (`menu_rows.cpp:171-188`), which dispatches `reflField >= 0` → `ReflectionFieldRowEdited`,
     then `r->onEdit()`, then `resetValues()`. Then `BridgeSyncAll()` (SEH-fenced per slot) re-syncs
     the four choices and emits change-only `[NativeMenu] sync` receipts.
   - Shim-name lookup `NativeBridge_RowEditShimName` (`menu_native_bridge.cpp:520-560`) maps every
     shim pointer to its name for the edit receipt; all 19 mapped (checked against
     `menu_settings.cpp`; only false positive `FinishRowEdit` is not an onEdit).
   - Shim table (key → onEdit → verification):
     | Key(s) | onEdit | Native path | Notes |
     |---|---|---|---|
     | pipeline | ApplyPipelineFromMenu | ENUM write → FinishRowEdit → onEdit | re-derives pipes; row `menu_settings.cpp:102` |
     | pipelineOverride | ApplyPipelineOverrideFromMenu | INT write → FinishRowEdit → onEdit | `:104` |
     | gta5Mode | Gta5ModeRowEdit | INT 0..1 step → FinishRowEdit → onEdit | `:118` |
     | vanillaMode | vanillaModeRowEdit | BOOL on `&s_vanillaMode` → onEdit | menu-local snapshot `menu_presets.cpp:74-115`; General tab |
     | treeFx | treeFxRowEdit | ENUM (Main? General + Vegetation) → onEdit | `:1001`, `:1276` |
     | envMapSize | EnvMapSizeRowEdit | INT step → onEdit snaps pow2 | `:1122` |
     | reflectionMsaaLevel | MsaaLevelRowEdit | INT step → onEdit snaps {0,2,4,8} | `:894`, `:1130`, `:1290` |
     | reflectionStyle (x2) | ReflectionStyleRowEdit | ENUM; sync before edit → onEdit stages/restores | `:1075`, `:1295`; sync `NativeBridge_RowSyncChoice` |
     | radiosityType | RadiosityTypeRowEdit | ENUM; sync before edit (sets `s_radChoiceInit`) → onEdit | `:629` |
     | doRadiosity/radiosityEnable/radiosity/radiosityFilterPasses/radiosityRenderPasses/radiosityIntensity/radiosityAO/radiosityAOStrength | RadiosityFieldRowEdited | write → FinishRowEdit → onEdit → RadiositySyncChoice | `:637-649`; flips combo to Custom |
     | waterPreset | WaterPresetRowEdit | ENUM; sync before edit → onEdit | `:850` |
     | rFw water rows + waterNormalStrength/waterReflectionStrength/waterReflectionMix | WaterPresetSyncChoice | write → FinishRowEdit → onEdit (sync) | `:69` macro, `:868`, `:940`, `:944`; flips combo to Custom |
     | ivGradePreset | IvGradePresetRowEdit | ENUM; sync before edit → onEdit | `:758` |
     | rFg grade floats (ivDesaturation/Gamma/VignetteIntensity/Radius/Contrast/BloomIntensity/Exposure) | IvGradePresetSyncChoice | write → FinishRowEdit → onEdit (sync) | `:772-794` |
     | rM mask bits (ivGradeMaskVignette/ivGradeMaskBloom) | IvGradeMaskRowEdit | MASK RMW → FinishRowEdit → onEdit flips active to Custom | `:92` macro, rows `:740-751` |
     | rFr/rWr reflection fields | `reflField >= 0` dispatch | write → FinishRowEdit → ReflectionFieldRowEdited | `menu_rows.cpp:176-182`; `:60-63` macros |
     | colorFilterEnable (Main + Colour filter mirror) | cfEnableRowIntent | BOOL → onEdit | `:138`; CF mirror row is plain BOOL (no onEdit, same Config field) |
     | diagLevel | diagLevelRowEdit | INT 0..2 → onEdit | `:518` |
     | profilerEnable / profilerGpuTimers | profilerEnableRowEdit / profilerGpuRowEdit | BOOL → onEdit | `:1156`, `:1161` |
   - `FinishRowEdit` fallback preserved: native `__try { FinishRowEdit(row,1) } __except { resetValues() }`
     (`menu_native.cpp:701-707`); note `BridgeSyncAll` runs only after a clean `FinishRowEdit`.
6. **Custom ENUM wrap + snapshot**: MERK_ENUM wrap logic unchanged (`menu_native.cpp:636-641`):
   `idx = (v-base) ± 1`, wraps `<0 → count-1`, `>=count → 0`; `count` includes the trailing
   `Custom` name (rad/water/IV/reflection: 5/5/4/5). Selecting Custom sets `active = customIndex`;
   `onEdit` restores `s_*Choice.custom[]` when `haveCustom`, else captures live values (unchanged
   shared semantics in `menu_presets.cpp:456-481, 670-693, 892-915, 1194-1221`). Sync before edit
   guarantees `*Init`/snapshot state exists for the first edit after a reload.
7. **Receipts** (ch 93 schema, bounded, no heap, no per-frame logs):
   - `[NativeMenu] sync key=<key> active=<n> custom=<0|1>` — emitted in `BridgeSyncOne` only when
     active/custom changed vs the 4-slot last-state table (`menu_native_bridge.cpp:225-237`). First
     observation per choice emits once; subsequent lines only on real state changes.
   - `[NativeMenu] edit key=<key> kind=mask|noise|enum shim=<name|none>` — `menu_native.cpp:720-734`,
     gated by `dbglog_throttle("NativeMenu.edit")` (2 s), bounded key/shim 48-byte buffers.
   - Existing `[NativeMenu] set`, page, flags, stage2b receipts untouched.
8. **Test by inspection** (static; runtime test is orchestrator's game pass):
   - Radiosity bound row edit: write → `RadiosityFieldRowEdited` → `RadiositySyncChoice` →
     `PresetChoiceSync` flips `active=customIndex (4)` & captures values → `BridgeSyncAll` logs
     `sync key=radiosityType active=4 custom=1`. The radiosity field rows are BOOL/INT/FLOAT (no
     `kind=mask|noise|enum` edit receipt per ch 93 schema); stepping the `radiosityType` ENUM emits
     `edit key=radiosityType kind=enum shim=RadiosityTypeRowEdit`. Same rule for the other
     BOOL/INT/FLOAT shim rows.
   - Water rFw/reflection-strength/mix edit: onEdit `WaterPresetSyncChoice` flips Water to Custom and
     emits `[WaterPreset] ... -> Custom` plus `[NativeMenu] sync key=waterPreset active=4 custom=1`.
   - IV grade float edit: onEdit `IvGradePresetSyncChoice` flips to Custom (active=3); mask bit edit:
     generic RMW then `IvGradeMaskRowEdit` flips active=3 and stores `s_ivGradeCustomMask`; sync
     receipt `key=ivGradePreset active=3 custom=1`.
   - Reflection field edit: `FinishRowEdit` → `ReflectionFieldRowEdited` flips `s_reflChoice` to
     Custom (active=4); receipt `key=reflectionStyle active=4 custom=1`.
   - NOISEQ cycle: displayed as `32 px`/`128 px`/`512 px`/`1024 px`; L/R wraps 0↔3; q>=3 shows
     1024 px; edit receipt `kind=noise shim=none`.
   - Every shim row in the table above reaches FinishRowEdit→onEdit→persist via `ApplySettingEdit`.

## Hardening pass

- Null checks: `AsRow`, `r->ptr`, `r->key`, `!config`, `row`, `buf/n<=0` in all new functions.
- No heap; new state is POD statics (`s_syncSlots[4]`, `s_syncKeys[4]`); no row pointers retained
  across rebuild (page still resolves by index + key).
- SEH fences: `BridgeSyncOne` (sync + active read), `NativeBridge_RowSyncChoice` (key compare),
  `NativeBridge_RowEditShimName` (pointer map), NOISEQ format `menuGetNoiseQuality`; native
  FinishRowEdit fence + `resetValues()` fallback unchanged; `BridgeSyncAll` only after clean edit.
- Bounded formats: `snprintf` with size, 48-byte key/shim buffers, `CopyBounded` out-size guard,
  enum scan cap 64 unchanged in bridge, slot/loop bounds 4.
- No writes in draw: sync runs only in page build (input-driven RebuildPage) and edit handlers;
  draw path unchanged except read-only NOISEQ formatting.
- Read-only accessors: NOISEQ format/shim-name lookup only read state; legacyFaithful untouched;
  existing receipts/hooks/action/type values untouched.

## Validation (ch 98)

1. `MSYS2_ARG_CONV_EXCL='*' tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` → `INFO: No tasks are
   running which match the specified criteria.` (exit 0).
2. `df -h /e` → 3.4G available (>500 MB floor).
3. `python tools/fast_build.py --fastest` → exit 0. Output: `0 compiled, 96 up-to-date, 0 failed`;
   MSBuild Release|Win32 incremental in 4.90s; Output `E:\games\gtasa_skygfx_plus\skygfx.asi`
   (2,979,328 bytes); Deploy `ASI already deployed (2,979,328 bytes - post-build)`.
   No transient retry needed. No shader files changed.
4. `stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi` → `2979328 2026-12-25 16:28:57.842773900 +0000`.
5. Deployed binary key strings present: `[NativeMenu] sync key=`, `[NativeMenu] edit key=`,
   `stage2b installed`.
6. Post-deploy `tasklist` → no `gta_sa.exe` running.

## Skipped / notes

- Runtime in-game test not run by this lane (no game launched); test-by-inspection only, per task.
- `menu_presets.cpp` untouched (sync helpers already extern in `menu_internal.h`).
- `menu_internal.h` and `build/skygfx.vcxproj` untouched (no new TUs; both new bridge accessors live
  in existing `menu_native_bridge.cpp` and are declared in `menu_native.h`).

## Rollback

Revert the A10 edits in `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`,
`src/core/menu_native.h` (old mask/no-sync path returns); rebuild `--fastest`.

Fix type: native-menu | Duration: 16:27-16:30 UTC (2026-12-25) | Files: src/core/menu_native.cpp, src/core/menu_native_bridge.cpp, src/core/menu_native.h, docs/reports/native-menu-a10-sync.md
