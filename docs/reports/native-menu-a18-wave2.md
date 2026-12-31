# Native menu A18 — wave-2 per-section wiring

Lane: Agent A18 (ch 89). Snapshot: 2026-12-25 UTC. Status: **landed, build green**.
Write scope held: `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`,
`src/core/menu_native.h`. No edits to `menu_settings.cpp`, `menu_rows.cpp`,
`menu_presets.cpp`, `debugmenu_ui.cpp`, `menu_core.*`, `menu_sections.cpp`,
`build/skygfx.vcxproj`, or legacyFaithful.

## Summary

- `SectionWaveForId()` extended with the 10 wave-2 section ids; the one-shot
  first-open receipt now prints `[NativeMenu] section check wave=2 id=<id>
  rows=<n> pages=<n>` through the existing `s_sectionChecked` mechanism (once
  per section per session, emitted from page build only, never from draw).
- Verified registry source of truth (`GetSettingRows()` filtered by
  `s_menuSections[].id`): every wave-2 row reachable once per section, in
  source order; A12 `IK_DESC`/`IK_GROUP` entries counted in the 12-slot budget
  and pagination (`CountSectionPages`); final page ≤11 rows + Back, max Y=430;
  zero terminators via `BuildScreenFromItems` memset.
- Edits: all wave-2 kinds (BOOL/BOOL8/INT/FLOAT/ENUM/MASK/NONE/STATIC/
  STATICF) route through `ApplySettingEdit` → `NativeBridge_FinishRowEdit`
  (`FinishRowEdit` runs `reflField`, `r->onEdit`, `resetValues`) →
  `PersistConfigAndExtras` (`saveConfigTo` + `MenuWriteMissingIniKeys`),
  so `WaterPresetSyncChoice`, `WaterPresetRowEdit`, `MsaaLevelRowEdit`,
  `RadiosityTypeRowEdit`, `RadiosityFieldRowEdited`, `IvGradePresetRowEdit`,
  `IvGradePresetSyncChoice`, `IvGradeMaskRowEdit`, `cfEnableRowIntent` all
  fire. `NativeBridge_RowEditShimName` already names every one of them.
- PresetChoice sync before build: `BuildCurrentPageItems` calls
  `NativeBridge_RowSyncChoice` for every MERK_ENUM row on the section, covering
  `waterPreset`, `radiosityType`, `ivGradePreset` (sync + `[NativeMenu] sync`
  change-only receipt); `radiosityType`/`ivGrade`/`water` choices are enum
  rows so the sync runs before the first draw.
- Markers: `[OVR]`, `[RO]`, `[GATED]`, `(restart)` existing; added `[lock]`
  for Water style-profile overrides (`NativeBridge_RowWaterOverride`,
  read-only SEH-fenced probe in draw). Row options already surface
  water/reflection override reset (`RCK_WATER`/`RCK_REFL`).

## Defects fixed (in scope)

1. **Tonemap min/max ordering not enforced on native edits** (ch 42 hardening:
   `tonemapMinExposure > tonemapMaxExposure` could be persisted; ImGui calls
   `ClampMenuRanges()` each frame, native never did). Added
   `NativeBridge_ClampMenuRanges()` (bridge wrapper over `ClampMenuRanges`,
   NULL-config safe, SEH-fenced) and call it in `ApplySettingEdit` after the
   field write and **before** `FinishRowEdit`/persist. Now the INI never holds
   min>max, and curve bounds / SSAO/env/chrome clamps match ImGui.
2. **GTA IV mask bit writes bypassed `IvGradeMaskSet`** (ch 45 hardening).
   `NativeBridge_RowSetInt` RK_MASK now routes `Config::ivGradeMask` through
   `IvGradeMaskSet(bit, on)` (SEH-fenced) instead of raw bit ops; generic
   masks keep the generic read-modify-write path. `IvGradeMaskRowEdit` still
   runs in `FinishRowEdit` to flip the preset to Custom.
3. **Film grain duplicate label** (ch 43 gap): `grainEnable` and `grainFilter`
   were both labelled "Grain filter" on one page. Native-only label override
   `Grain FX pass` for key `grainEnable` (registry/ImGui untouched).
4. **Water override `[lock]` marker absent in native draw** (ch 50): rows
   carrying `waterField` with `waterOverrides.IsOverridden` now append
   `[lock]` to the value (bounded `AppendMarker`, dropped whole if it cannot
   fit).

## Per-section table (runtime registry rows = authoritative)

`pages` = `CountSectionPages(1 desc + rows + distinct consecutive groups)`
(A12 desc + group header rows count against the 12-slot budget, so counts
differ from the pre-A12 chapter page estimates).

| id | rows | pages | kinds | defects fixed |
|---|---|---|---|---|
| Tonemap | 10 | 2 | BOOL 1, FLOAT 8, ENUM 1 | min/max clamp before persist |
| Film grain | 3 | 1 | BOOL 1, FLOAT 1, ENUM 1 | duplicate label disambiguated (`Grain FX pass`) |
| Colour filter | 16 | 2 | BOOL 1, BOOL8 1, INT 4, FLOAT 10 | none (verified: BOOL8 path, crop step override 10, `cfEnableRowIntent`, `colorFilter` hard-override on Main unaffected) |
| GTA IV | **22** | 3 | BOOL 1, MASK 5, NONE 2 (RO), ENUM 1, FLOAT 7, STATICF 2 (RO), STATIC 4 (RO) | mask writes via `IvGradeMaskSet` |
| SSS | 15 | 2 | BOOL 3, FLOAT 12 | none (gates `RG_SSSPOST`/`RG_SKIN` verified) |
| Radiosity | 10 | 2 | BOOL 3, INT 3, FLOAT 1, ENUM 2, NONE 1 (RO) | none (sync + field shims verified) |
| Pipe chain | 3 | 1 | BOOL 2, FLOAT 1 | none |
| VCS trails | 4 | 1 | BOOL 1, INT 3 | none (step overrides 5/5 on limit/intensity verified) |
| Water | 35 | 4 | BOOL 11 (incl. `waterParallaxEnable` ×2), INT 1, FLOAT 20, ENUM 3 | `[lock]` override marker added |
| Clouds | 6 | 1 | BOOL 6 | none (persist via `MenuWriteMissingIniKeys`) |

**GTA IV runtime-count conflict resolved:** feature-parity says 24, page map
says 15; runtime `GetSettingRows()` filtered `tab="GTA IV"` is **22**
(15 non-rFg rows + 7 `rFg` grade floats: ivDesaturation, ivGamma,
ivVignetteIntensity, ivVignetteRadius, ivVignetteContrast, ivBloomIntensity,
ivExposure). 14 editable / 8 read-only as ch 45 states.

## Verified / not changed (recorded gaps)

- Step sizes come from shared `MenuCore_StepFor` (menu_core.cpp, A1-owned, out
  of lane scope). Differences vs chapter prose that remain, identical in
  ImGui and native: `tonemapMaxExposure` 0.05 (range>1 → 0.05; ch says 0.01),
  `tonemapCurveLows/Highs` 0.01 (range 2 → 0.01; ch says 0.05), `ivGamma`
  0.05 (range 1.5; ch says 0.01). Not a native-wiring defect; core owner can
  add key overrides if exact plan steps are required.
- `waterSpecularPower` 1..1024 step 1.0 still 1023 presses at x1; A14 repeat
  acceleration (x4 after 6 repeats) mitigates; no tier table added (ch 50
  marked `[S]`).
- Water duplicate rows (`waterParallaxEnable` P1/P2, `waterUnderwaterFog`
  P2/P3) share the same Config field via their own registry index; both are
  reachable once and show the same value (verified in registry; runtime
  visual check pending orchestrator screenshot pass).

## Validation (commands + results)

```
tasklist | grep -i gta_sa        -> no output (not running at start)
df -h /e                          -> 112G size, 3.4G avail (98% used), >500 MB floor OK
python tools/fast_build.py --fastest
  -> EXIT=0
  -> 0 compiled, 96 up-to-date, 0 failed (96 unique CSOs)
  -> MSBuild Release|Win32 OK; Deploy: ASI deployed (3,044,864 bytes); INI preserved
stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi
  -> 3044864 2026-12-25 16:53:46.776423700 +0000
grep -a -o 'stage2b installed' .../skygfx.asi    -> stage2b installed
grep -a -o '[NativeMenu] section check wave=%d'  -> present
grep -a -o 'Grain FX pass' .../skygfx.asi         -> present
grep -a -o '[lock]' .../skygfx.asi                -> present
tasklist | grep -i gta_sa after deploy -> no output
```
Note: first `--fastest` run logged "Killed running gta_sa.exe" in its deploy
stage even though `tasklist` showed no game process before/after; second run
was a clean incremental (exit 0). No shader changes (`--check-shaders` not
used).

## Files

- `src/core/menu_native.cpp` — wave-2 `SectionWaveForId` ids; `Grain FX pass`
  native label override; `NativeBridge_ClampMenuRanges()` call before
  FinishRowEdit/persist; `[lock]` water-override marker in draw.
- `src/core/menu_native_bridge.cpp` — RK_MASK `IvGradeMaskSet` path;
  `NativeBridge_ClampMenuRanges()` wrapper.
- `src/core/menu_native.h` — `NativeBridge_ClampMenuRanges()` declaration.
- `docs/reports/native-menu-a18-wave2.md` — this report.

## Rollback

Revert the four edits above (wave-1 `SectionWaveForId` entries, receipt shape
and page builder untouched otherwise; wave 1 receipts unaffected — `wave=1`
still printed for the ten wave-1 ids).

Fix type: native-menu | Duration: 2026-12-25 16:52:32–16:53:55 UTC | Files: src/core/menu_native.cpp, src/core/menu_native_bridge.cpp, src/core/menu_native.h, docs/reports/native-menu-a18-wave2.md
