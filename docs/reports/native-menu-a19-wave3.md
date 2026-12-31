# Native menu A19 — wave-3 per-section wiring (ch 90)

Lane: Agent A19 (ch 90). Snapshot: 2026-12-25 UTC. Status: **landed, build green**.
Write scope held: `src/core/menu_native.cpp`, `src/core/menu_native_bridge.cpp`,
`src/core/menu_native.h`, `src/core/menu_internal.h`, `src/core/menu_sections.cpp`,
`build/skygfx.vcxproj`. Files actually modified: `src/core/menu_native.cpp`,
`docs/reports/native-menu-a19-wave3.md`. No edits to `menu_settings.cpp`,
`menu_rows.cpp`, `menu_presets.cpp`, `debugmenu_ui.cpp`, `menu_core.*`,
`menu_sections.cpp`, `build/skygfx.vcxproj`, hooks/receipts/action-type values, or
`legacyFaithful`.

## Summary

- `SectionWaveForId()` extended with the 9 wave-3 ids (Buildings, Vehicle,
  Vegetation, Lighting, Lighting & Sky, Peds, Shadows, Advanced, Shields). The
  existing one-shot first-open receipt (`s_sectionChecked[64]`, page build only,
  never per frame) now prints `[NativeMenu] section check wave=3 id=<id>
  rows=<n> pages=<n>` for the final 29 sections including Shields.
- Registry source of truth (`BuildSettingRows()` in `menu_settings.cpp`, tab ==
  `s_menuSections[].id`) parsed for all wave-3 tabs: real row counts match ch 52–60
  (Buildings 3, Vehicle 30, Vegetation 12, Lighting 2, Lighting & Sky 13, Peds 5,
  Shadows 17, Advanced 32, Shields 7 = 129 wave-3 rows / 393 entries). No Shields
  duplicate: Shields rows live only under tab `Shields`; `kCat_Advanced[] = {27,28}`
  keeps Shields reachable from the Advanced category; Advanced 32 rows contain no
  Shields row.
- Pages = real `CountSectionPages(1 desc + distinct consecutive group headers +
  rows)` under the A12 `/IK_DESC`/`IK_GROUP` 12-slot budget (10 + `More >` while
  >11 entries remain, final ≤11 + `Back`). Page counts differ from ch 53/58/59
  flat-row estimates where desc/group slots push entries past a page boundary
  (Vehicle 4 not 3; Shadows 3 not 2; Advanced 5 not 4) — this is the designed A12
  pagination, not dropped rows. Every registry row appears exactly once across its
  section's pages, max slot 11 → Y=430, zero terminators via `BuildScreenFromItems`
  memset.
- Verified unchanged: every edit routes `ApplySettingEdit` → `NativeBridge_RowSetInt/Float`
  or `MenuSetNoiseQuality` → `NativeBridge_ClampMenuRanges` → `NativeBridge_FinishRowEdit`
  (`reflField` dispatch, `r->onEdit`, `resetValues`, `BridgeSyncAll`) →
  `PersistConfigAndExtras`; `NativeBridge_RowEditShimName` covers every wave-3 shim;
  markers `[OVR]`/`[RO]`/`[GATED]`/`(restart)`/`[lock]`; steps from shared
  `MenuCore_StepFor` + `MenuCore_RowIsHexKey` (keySwitch/keyReload `0x%X` step 1).

## Defects fixed (in scope)

1. **Wave field missing for wave-3 sections** (ch 90 step 8): `SectionWaveForId()`
   returned 0 for the 9 wave-3 ids, so their one-shot receipt fell back to the
   legacy A11 shape without `wave=3`. Added the 9 ids (including Shields) to the
   bounded static table. Table is literal/const, indexed by `sizeof` bound.
2. **Vehicle reflection `[lock]` marker missing in native draw** (ch 53): the 6
   `reflField` rows (`vehEnvIntensity`, `vehEnvStrengthMode`, `envPower`,
   `envFresnel`, `pbrIblAmbientWeight`, `vehChromeEnvThreshold`) were marked with
   `[lock]` in ImGui (`ReflectionOverrideLock` → `ReflectionFieldOverridden`) but
   native draw only probed `NativeBridge_RowWaterOverride`. Added the
   `NativeBridge_RowReflectionOverride` probe inside the existing SEH-fenced draw
   block (appends one `[lock]` when either probe is set; read-only, no write in
   draw). Row-options reset (`RCK_REFL` → `NativeBridge_RowReflectionReset`) was
   already wired (verified at `menu_native.cpp:1249,3441,3474,3861`).

## Per-section table (runtime registry rows = authoritative)

| id | rows | pages | kinds | defects fixed |
|---|---:|---:|---|---|
| Buildings | 3 | 1 | ENUM 1, BOOL 1, FLOAT 1 | none (buildingPipe raw edit no derivePipelineFromPipes; `[OVR]` on Main colorFilter recomputed from cfg->buildingPipe; 6 entries → 1 page) |
| Vehicle | 30 | **4** | ENUM 2, FLOAT 19, BOOL 6, INT 3 | `[lock]` reflection-override marker added |
| Vegetation | 12 | 2 | BOOL 9, ENUM 1, NONE 1 (RO), INT 1 | none (duplicate grass rows are distinct registry rows under "Grass"/"Grass shading" on different pages, single field each; `treeWind` `(restart)`; `treeFx` shim; `grassIntensityVar` `[RO]`) |
| Lighting | 2 | 1 | BOOL 1, INT 1 | none (`RG_FP_DEBUG` gate on `forwardPlusDebug`; Forward+ stats stay on A8 Diagnostics `NativeBridge_DiagForwardPlusText`; no custom pane omission) |
| Lighting & Sky | 13 | 2 | FLOAT 8, BOOL 3, ENUM 2 | none (sun rows mirror General fields; `coronaZtest` base −1 wrap; `ambientFloor` 0..0.2 saturates) |
| Peds | 5 | 1 | BOOL 4, ENUM 1 | none (`pedCullMode` base −1 5-name wrap verified; no gate) |
| Shadows | 17 | **3** | ENUM 8, INT 4, BOOL 3, NONE 2 (RO) | none (3 startup ints `(restart)` via shared list; 9 `RG_SHADOW_OFF` rows `[GATED]` and `pedShadows`/`stencilShadows`/fix* excluded; `shadowStateProbe`/`interiorShadowBracket` `[RO]` + notes on row options) |
| Advanced | 32 | **5** | BOOL 13, BOOL8 2, INT 6, FLOAT 1, NOISEQ 1, STATIC 4 (RO), STATICB 3 (RO), NONE 1 (RO), INIINT 1 (RO) | none (NOISEQ cycles 0..3 via accessors; `keySwitch`/`keyReload` `0x%X` step 1 + Accept opens overlay editor; 8 RO startup rows `(restart)`; diagLevel/profiler shims; `forwardPlusFallback` `[RO]`+restart; 4+3+1 RO; no Shields duplicate) |
| Shields | 7 | 1 | BOOL 7 | wave=3 receipt now printed (was legacy A11 line); rows verified reachable once |

Entries (desc + groups + rows): Buildings 1+2+3=6; Vehicle 1+6+30=37 (10+10+10+7);
Vegetation 1+4+12=17 (10+7); Lighting 1+1+2=4; Lighting & Sky 1+3+13=17 (10+7);
Peds 1+2+5=8; Shadows 1+5+17=23 (10+10+3); Advanced 1+10+32=43 (10+10+10+10+3);
Shields 1+1+7=9. Row sums equal registry counts; no page drops a row or exceeds
12 slots.

## Verified / not changed (recorded gaps)

- Page-count differences vs ch 53 (Vehicle 3→4), ch 58 (Shadows 2→3), ch 59
  (Advanced 4→5) are A12 desc+group-header slot accounting (ch 52–60 page counts
  assumed flat rows). No pagination defect; receipt reports real pages.
- `RowNeedsRestart` list (mirrored in `BridgeRowNeedsRestart`) does not include the
  ch 10 design additions `shadowMode` (only when Off), `shadowContractEnable`,
  `legacyFaithful`; `menu_rows.cpp` is frozen for this lane — deferred to its
  owner (ch 58 acceptance only requires the 3 startup ints, which are marked).
- `s_menuSections["Vegetation"].desc` still says "instancing" although the
  instancing row was removed from the registry (cosmetic shared desc text, not a
  wiring defect; left untouched to avoid ImGui text drift).
- `vehPBRLayers` and `zwriteThreshold*` alpha thresholds step 5 at x1
  (range >200 auto rule; ch parity gap 15 `[S]` step 1 not applied in frozen
  `menu_core.cpp`); A14 repeat acceleration x4 after 6 repeats mitigates.
- Step sizes come from shared `MenuCore_StepFor`; all wave-3 ranges match ch 52–59
  (Vehicle envPower 1.0, envMapSize 128 + snap shim, reflectionMsaaLevel 2 + snap
  shim, shadows 1, normalMapIntensity 0.05, diagLevel 1, hex hotkeys 1).
- Runtime visual/screenshot checks not run in this lane (no game launch); evidence
  is static parse + build + deployed-binary string checks.

## Hardening pass

- Bounded wave table (`sizeof` bound, literal ids); no heap, no new statics except
  const table entries; `sid` NULL/empty guarded before lookup.
- Reflection lock probe inside the existing `__try/__except` draw block; bridge
  probe is NULL/config/`reflField` bounds checked and SEH-fenced, read-only.
- Receipt remains once per section per session (`s_sectionChecked[64]`, index
  bounds checked, `rowCount >= 0` guard, page 1 only, page build only); no
  per-frame/per-row logs.
- Existing receipts, hooks, action-type values, `legacyFaithful`, vanilla
  navigation, `menu_core.*` untouched.

## Validation (ch 98)

```
tasklist | grep -i gta_sa    -> no output (grep exit 1; game not running at start)
df -h /e                     -> E: 112G size, 3.4G avail (98% used) >500 MB OK
python tools/fast_build.py --fastest
  -> BUILD_EXIT=0
  -> Compiling 96 shaders with 16 workers... 0 compiled, 96 up-to-date, 0 failed
  -> MSBuild Release|Win32 (incremental) OK; Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,044,864 bytes)
  -> Deploy: ASI already deployed (3,044,864 bytes - post-build)
  -> no retries; no errors
stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi
  -> 3044864 2026-12-25 16:55:21.217918600 +0000
build/obj/Release/menu_native.obj mtime 2026-12-25 16:55:19 (recompiled)
grep -a -o 'section check wave=%d id=%s rows=%d pages=%d' .../skygfx.asi -> present
grep -a -o '[NativeMenu]' .../skygfx.asi -> present
grep -a -o '[lock]' .../skygfx.asi -> present
grep -a -o 'stage2b installed' .../skygfx.asi -> stage2b installed
tasklist | grep -i gta_sa (after deploy) -> no output (grep exit 1)
```
Skips: no runtime game launch / live receipt grep from a live run (game not
started); no `--check-shaders` (no shader changes).
Note: deployed ASI size is unchanged from A18 (3,044,864 bytes) because the added
wave table entries landed in section alignment padding; mtime and recompiled
`menu_native.obj` confirm the new binary was linked and deployed.

## Rollback

Revert the two edits in `src/core/menu_native.cpp` (remove the 9 wave-3 entries
from `SectionWaveForId`; remove the `NativeBridge_RowReflectionOverride` probe in
the draw lock block) and rebuild `python tools/fast_build.py --fastest`. Waves 1–2
and Shields remain; receipts revert to legacy shape for wave-3 ids.

Fix type: native-menu | Duration: 2026-12-25 16:54:15Z – 2026-12-25 16:55:40Z | Files: src/core/menu_native.cpp, docs/reports/native-menu-a19-wave3.md
