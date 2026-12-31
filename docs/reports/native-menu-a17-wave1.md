# Native menu A17 — Per-section wiring wave 1 (ch 88)

**Status:** landed (static audit + build green; no runtime game launch in this lane).
Date: 2026-12-25 UTC. Single-writer token held for `menu_native.cpp`,
`menu_native_bridge.cpp`, `menu_native.h`, `menu_internal.h`, `menu_sections.cpp`,
`build/skygfx.vcxproj`. Files actually modified: `src/core/menu_native.cpp`,
`docs/reports/native-menu-a17-wave1.md`. No other file touched (`menu_sections.cpp`
already carried A12's title/desc strings; `menu_core.*` not edited).

## Audit method

Static parser over `BuildSettingRows()` in `src/core/menu_settings.cpp` (macro rows in
source order, tab + group + kind + args) + exact simulation of the A12 `PT_SECTION`
entry stream (`[DESC]` + `[GROUP when grp changes]` + row; 10 entries + `More >` while
>11 remain, final page up to 11 + `Back`; 12-slot clamp, Y=100..430). Row counts match
ch 32–41 / `native-menu-feature-parity.md:28-40` exactly.

## Per-section table (rows = registry tab rows; pages = real builder entry pages)

| id | rows | entries (desc+groups+rows) | pages | kinds | defects found / fixed | gaps left |
|---|---:|---:|---:|---|---|---|
| Main | 49 | 56 (1+6+49) | 6 | BOOL 36, ENUM 8, INT 3, STATIC 1, NONE 1 | receipt pages formula off for N≡1 mod 10>11; wave field missing → fixed | `kKeyDefaults` lacks `gta5Mode` (parser default 0) → no reset default / changed-only always true; A12 desc+6 group slots make Main 6 pages (not ch32's flat 5) |
| General | 24 | 31 (1+6+24) | 3 | BOOL 11, BOOL8 1, INT 2, FLOAT 5, ENUM 3, NONE 2 | **pages counted 4, real 3** (31 entries: 10+10+11) → fixed via `CountSectionPages` | `kKeyDefaults` lacks `cutsceneGlareFix`/`pointLightSpriteFix`/`interiorAmbientFix` (parser default 1); `vanillaMode` intentionally default-less (ch33) |
| SMAA | 1 | 3 (1+1+1) | 1 | BOOL 1 | none | none |
| SSAO | 10 | 12 (1+1+10) | 2 | BOOL 2, INT 1, FLOAT 5, STATIC 1, STATICF 1 | none (P1 desc+group+8 rows+More+Back = 11 slots; P2 2 rows+Back) | none |
| DOF | 5 | 7 (1+1+5) | 1 | BOOL 1, FLOAT 4 | none | `dofBokehRadius` effective step 0.1 (ch11 derived range table + parity table) vs ch36 prose 0.05; left on shared step table (override count frozen at 14) |
| Bloom | 4 | 6 (1+1+4) | 1 | BOOL 1, ENUM 1, FLOAT 2 | none | none |
| Motion blur | 6 | 9 (1+2+6) | 1 | BOOL 3, FLOAT 3 | none | none |
| God rays | 6 | 8 (1+1+6) | 1 | BOOL 1, INT 1, FLOAT 4 | none | none |
| Sun shafts | 3 | 5 (1+1+3) | 1 | BOOL 1, FLOAT 2 | none | none |
| Height fog | 8 | 10 (1+1+8) | 1 | BOOL 1, FLOAT 7 | none | `heightFogStartHeight` FLOAT gets auto step 1.0 (ch41 acceptance 600 steps); dead `kIntKeySteps` 5.0 entry never applies to FLOAT (moving it would break frozen `step_overrides=14`) |

Every registry row appears exactly once across its section's pages (row sums: Main
7+9+10+9+9+5=49; General 7+8+9=24; SSAO 8+2=10; single-page sections exact). Pages
always carry explicit `Back`; `More >` offset = entry index (`offset+added`); zero
terminators from `BuildScreenFromItems` memset; max slot 11 → Y=430 (`RowY` clamp).
Group headers and desc render via `IK_GROUP`/`IK_DESC` (action 20 SKIP, type 11,
disabled colour, no arrow/value), cursor skips them (`FirstSelectableItemIndex`).

## Changes by file

### `src/core/menu_native.cpp`
- `SectionWaveForId(id)`: bounded table mapping the ten wave-1 section ids to wave 1
  (wave 2/3 lanes append ids). Unlisted ids return 0 and keep the legacy A11 receipt
  shape.
- `CountSectionPages(totalEntries)`: bounded loop reusing the builder's own pagination
  rule (10 + More while >11 remain, final ≤11). Replaces the A11 one-liner
  `1 + (N-10+9)/10`, which over-counted when N ≡ 1 (mod 10) above 11 (General 31 →
  reported 4, real 3).
- Section check receipt (first open per section per session, `s_sectionChecked[64]`
  bitmap, page 1 only): now emits
  `[NativeMenu] section check wave=1 id=<id> rows=<n> pages=<n>` for wave-1 ids and
  the A11 line for others. Added `rowCount >= 0` guard so a transient registry fault
  does not consume the one-shot slot.

### Verified unchanged (no edit needed)
- `NativeBridge_RowEditKind`, formatting (`MenuCore_FormatNative`: BOOL/BOOL8/MASK
  ON/OFF, ENUM name only, `[RO]`, `0x%X` hex), `FinishRowEdit`→`onEdit`→`resetValues`
  (SEH fallback) + `PersistConfigAndExtras()` (`IniPathForSlot`→`saveConfigTo`→
  `MenuWriteMissingIniKeys`).
- Wave-1 shims all present in `BridgeShimName` and reached via `ApplySettingEdit`:
  `pipeline`→`ApplyPipelineFromMenu`, `pipelineOverride`→`ApplyPipelineOverrideFromMenu`,
  `gta5Mode`→`Gta5ModeRowEdit`, `colorFilterEnable`→`cfEnableRowIntent`;
  `vanillaMode`→`vanillaModeRowEdit`, `treeFx`→`treeFxRowEdit`,
  `reflectionMsaaLevel`→`MsaaLevelRowEdit`, `reflectionStyle`→`ReflectionStyleRowEdit`
  (sync before page build + before edit).
- Master switch row first on every switched wave-1 section; title ` (OFF)` and desc
  ` (OFF) - off: settings remain editable` derive from `EffectSwitchOn` via
  `MenuSectionEffectSwitchOn`; rules identical to ImGui.
- Marker flags: `[OVR]` (colorFilter under PBR, edits swallowed), `[RO]` (qualityPreset,
  gamePreset, ssaoKernelSize, ssaoSampleCount, qolVanillaProfile, hudSpriteFix),
  `[GATED]` (colorFilter, sunGlare, neoWaterDrops, fireFx* under effectsEnable=0,
  normalMapEnable, texAlphaClassify, DOF/Bloom/Motion blur/God rays/Sun shafts/Height fog
  detail rows), `(restart)` (qualityPreset, treeWind, fixPcCarLight, transparentLockon).
- Steps: all wave-1 float/int steps match ch32–41 / ch11 except the two documented
  gaps above (dofBokehRadius prose 0.05, heightFogStartHeight int-table dead entry).
- Pagination: 10+More/final-11+Back, offsets, group merge, slot clamp, Y≤430 confirmed
  by simulation; no row drops/overflows.

## Hardening
Bounded wave table (10 entries) and bounded page loop (64 pages); `sid` NULL-checked;
`s_sectionChecked` index bounds and `rowCount >= 0` guard; no heap, no statics added
beyond `const` table; no draw writes; existing receipts/hooks/action-type values and
`legacyFaithful` untouched.

## Validation (ch 98)

Run from `C:\Dev\shaisse_hub\skygfx_plus`:
1. `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` →
   `INFO: No tasks are running which match the specified criteria.` (exit 0; same after deploy)
2. `df -h /e` → `3.4G` available (>500 MB).
3. `python tools/fast_build.py --fastest` → exit 0; `Compiling 96 shaders with 16 workers... 0 compiled, 96 up-to-date, 0 failed`; `MSBuild Release|Win32 (incremental)` OK; `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,043,840 bytes)`; `ASI already deployed (3,043,840 bytes - post-build)`. No retries; no errors.
4. `stat -c '%s %y' /e/games/gtasa_skygfx_plus/skygfx.asi` →
   `3043840 2026-12-25 16:52:10.925231400 +0000`.
5. Deployed-binary greps: `[NativeMenu] section check wave=%d id=%s rows=%d pages=%d`,
   `[NativeMenu] section check id=%s rows=%d pages=%d`,
   `[NativeMenu] section name=%s sw=%d on=%d desc=%d groups=%d`, `stage2b installed` all hit.

Skips: no runtime launch/screenshot/receipt grep from a live run (game not started); no
`--check-shaders`.

## Rollback
Revert the receipt block to the A11 formula + no wave field and remove
`SectionWaveForId`/`CountSectionPages`; rebuild `--fastest`.

Fix type: native-menu | Duration: 2026-12-25 16:50:11Z – 2026-12-25 16:53:00Z | Files: src/core/menu_native.cpp, docs/reports/native-menu-a17-wave1.md
