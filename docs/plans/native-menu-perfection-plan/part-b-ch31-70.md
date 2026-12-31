# Native menu perfection plan — Part B (chapters 31–70)

Scope: `docs/plans/native-menu-perfection-plan/part-b-ch31-70.md` only (docs lane; no code edits, no build).
Derived from: `docs/reports/native-menu-feature-parity.md` (section/row/kinds/gates/onEdit table),
`docs/reports/native-menu-page-map.md` (page splits), `docs/reports/native-menu-art-direction.md`
(geometry, fonts, palette, 12-slot table), `docs/reports/native-menu-vanilla-conventions.md`
(vanilla exe contract), `docs/reports/native-menu-polish.md` (Stage 2b state), plus source re-read of
`src/core/menu_sections.cpp` (`s_menuSections[]:75-171`), `src/core/menu_settings.cpp` (`BuildSettingRows`
`271-1528`) and `src/core/menu_native.cpp` (page builder `305-448`, edit path `495-649`, draw `651-824`).

Legend: **[V]** verified in the cited source/report at this snapshot; **[S]** plan decision specified by this
part (implementation choice, not a claim about existing code). Row kinds are the `RowKind` enum
(`menu_internal.h:37-50`): BOOL/BOOL8/INT/FLOAT/ENUM/MASK/S(STATIC)/N(NONE)/STB/STF/NOISEQ/INIINT.

Global invariants that every section chapter inherits (stated once):
- Pages are built from `GetSettingRows()` filtered by `row.tab == section.id`, in registry order
  (`menu_native.cpp:420-447`) — never a hard-coded key list; page splits below are the arithmetic result of
  that order at this snapshot.
- 12-slot geometry: rows at `X=57`, `Y=100+30*i` (`kRowFirstY=100`, `kRowStepY=30`, `menu_native.cpp:64-66`);
  more than 11 remaining rows ⇒ 10 rows + `More >` (slot 10, Y=400) + `Back` (slot 11, Y=430);
  otherwise N rows + `Back` at slot N (Y=100+30N). Every row is `TI_OPTION(12)` / custom action 102;
  `More >` and nav rows are `MENU_ACTION_MENU(5)` / `TI_ENTER(11)` centred `X=320`; `Back` is
  `MENU_ACTION_BACK(2)` / `TI_ENTER(11)` centred (`menu_native.cpp:880-921`; art-direction §6).
- Value formatting (`FormatRowValue`, `menu_native.cpp:451-485`): BOOL/BOOL8/MASK → `ON`/`OFF`; ENUM → name
  only (wraps, includes virtual `Custom`); INT/FLOAT/NOISEQ/RO → `NativeBridge_RowValueStr` (`%d`, `%g`,
  `"32 px (q=0)"`, `n/a`); read-only rows also get ` [RO]` and `kColTextDisabled (14,30,47)`
  (`menu_native.cpp:487-493,793-796`). Accept on numeric/RO rows opens the ImGui overlay (`1026-1029,1042-1044`).
- Every edit = raw write via bridge, `NativeBridge_FinishRowEdit(row,1)` (`onEdit` → `resetValues()`),
  SEH fence, then auto-persist `IniPathForSlot → saveConfigTo → NativeBridge_MenuWriteMissingIniKeys`
  (`menu_native.cpp:634-640,547-555`).
- Gates: `RowHardOverride` (PBR colour filter) → control disabled; `RowInactiveReason` (24 `RowGate` bits,
  `menu_settings.cpp:13-39,1841-1916`) → dimmed but editable; `RowWarnReason` is always NULL
  (`menu_settings.cpp:1922-1927`); `RowIsGrey` = STATIC/STATICB/STATICF/NONE/INIINT (`2243-2247`).
- Restart-tagged keys (`RowNeedsRestart`, `menu_rows.cpp:268-283`): `disableClouds`, `disableGamma`,
  `fixPcCarLight`, `privateHooks`, `forceWindShader`, `transparentLockon`, `fixShadows`,
  `fixShadowDecalBias`, `fixShadowNearPlane`, `explicitBuildingPipe`, `forwardPlusFallback`,
  `qualityPreset`, `treeWind`.
- Preset-choice rows (`radiosityType`, `waterPreset`, `ivGradePreset`, `reflectionStyle` ×2) are menu-local
  `PresetChoice` state, never saved (`parity §1.2`); each page containing one must call its `*SyncChoice`
  helper before build (§Chapter 69).

---

## Chapter 31 — Navigation & page-tree spec

- **Tree.** ROOT (`PT_ROOT`, title `SkyGFX+`) → category pages (`PT_CATEGORY`) → section pages
  (`PT_SECTION`, paginated) → transient pages added in ch60–66 (Shields section, Presets, Changed, Info,
  Diagnostics, Confirm). Current code has 7 categories, 28 sections, 356 reachable rows
  (`menu_native.cpp:305-322`; parity Headline).
- **Final ROOT layout [S]** (12-slot cap; supersedes `menu_native.cpp:363-370`): 8 category rows
  (`Main`, `General`, `PostFX`, `Water & World`, `Vehicle & Peds`, `Lighting & Shadows`, `Advanced`,
  `Shields`) + `Presets` + `Changed (N)` + `Save INI` (11 content) + `Back` at slot 11 (Y=430).
  `Open overlay (full)` moves to the Diagnostics page (ch65) and stays as the empty-section fallback.
- **Category map [V]** (`kCat_*`, `menu_native.cpp:305-322`): `Main`{section 0} · `General`{1} ·
  `PostFX`{2..17, 16 sections} · `Water & World`{18,19,20,22} · `Vehicle & Peds`{21,25} ·
  `Lighting & Shadows`{23,24,26} · `Advanced`{27} · **[S]** `Shields`{28 virtual}.
- **Category page titles** = category name verbatim (`g_pageTitle = kCats[cat].name`, `menu_native.cpp:391`).
  `PostFX` has 16 sections ⇒ 2 pages: P1 = SMAA, SSAO, Depth of field, Bloom, Motion blur, God rays,
  Sun shafts, Height fog, Tonemap, Film grain (10) + `More >` + `Back`; P2 = Colour filter, GTA IV,
  Screen-space SSS, Radiosity, Pipe chain / SSR, VCS trails (6) + `Back`. All other categories fit 1 page
  (Main 1, General 1, Water & World 4, Vehicle & Peds 2, Lighting & Shadows 3, Advanced 1, Shields 1).
  `More >` on a category page pushes a copy of the page state with `rowOffset = end` and `parentItem = 10`
  (`menu_native.cpp:407,941-952`).
- **Section page titles** = `s_menuSections[i].label` verbatim (`menu_native.cpp:418`; labels table in ch32–59).
  **Continuation-title decision [S]:** the title stays the section label on every page; continuation pages
  are entered only through a `More >` row (no `(2/5)` suffix — the vanilla title slot has no counter
  convention; art-direction §6 allows only the literal title). The `More >` row is the sole "there is more"
  signal and its target page carries the same title.
- **Cursor memory [V]:** each pushed page stores `parentItem` (index of the row that opened it); `PopPageState`
  restores it so popping from a section lands on the category row, and popping from a `More >` page lands on
  the `More >` row (`menu_native.cpp:181,292-303,946,961,976,1116-1122`). Fresh pushes set item 0
  (`949,964,979`). Stack depth bounded 16 (`parity §3` notes `g_pageStack[16]`).
- **Empty / RO handling:** a section with 0 matching rows adds the fallback row `Open overlay (full)`
  (`menu_native.cpp:445-446`); read-only rows stay selectable, draw disabled value + ` [RO]`, Accept opens
  the overlay (ch. 64/66 define the exception for synthetic info rows). A section whose master switch is off
  is not filtered or hidden: rows stay editable, and the off-state is shown per-row by `RowInactiveReason`
  dimming (ch. 67 footer text) plus [S] the section label suffixed ` (off)` in the category list.
- **Title strings (drawn literal, not GXT):** ROOT `SkyGFX+` (`kRootTitle`, `menu_native.cpp:44`); categories
  as above; sections by label; Presets `Presets`; Changed `Changed (N)`; INI Keys `INI Keys`; All Settings
  `All Settings`; Effective `Effective`; Diagnostics `Diagnostics`; Confirm `Confirm`. The `+` glyph in
  FONT_GOTHIC is unverified (art-direction Gaps) — fallback spelling `SKYGFX PLUS` behind a constant.
- **Page arithmetic at this snapshot [V-derived]:** 50 section pages with Shields (49 without): Main 5,
  General 3, Colour filter 2, GTA IV 3, SSS 2, Water 4, Vehicle 3, Vegetation 2, Lighting & Sky 2, Shadows 2,
  Advanced 4, Shields 1, and 1 page each for the other 17 sections. Plus 1 ROOT + 8 category pages.
- **Acceptance:** every category opens; every section title matches `s_menuSections[i].label`; each
  continuation page opens via `More >` and Back returns to the `More >` row; no page exceeds 12 items.
- **Hardening:** title pointers must outlive the draw (`g_pageTitle` points to registry literals or a static
  buffer for dynamic titles); `AddItem` enforces the 12-item cap (`menu_native.cpp:326`); category→section
  maps keep `unsigned char` indices (29 sections still fit).

---

## Chapter 32 — Section — Overview (Main)

- **Section:** id `Main` · label `Overview` · category `Main` (slot 0) · master switch none (`sw=-1`,
  `menu_sections.cpp:79-81`) · pane `DrawMainPane` (`debugmenu_ui.cpp:924-982`; its Presets block moves to ch61).
- **Inventory (49):** BOOL 36 · INT 3 (`pipelineOverride`, `gta5Mode`, `fireFxMaxPuffs`) · ENUM 8
  (`pipeline`, `buildingPipe`, `vehiclePipe`, `waterStyle`, `colorFilter`, `infraredVision`, `nightVision`,
  `fireFxTier`) · STATIC 1 (`gamePreset`) · NONE 1 (`qualityPreset`) ⇒ 47 editable / 2 read-only.
- **Groups (registry order; pages stay flat — no group-header rows [S]):** Unified pipeline (4) ·
  Rendering pipes (5) · Effects (21) · Effects - particles (7) · Rendering features (9) · State integrity (3).
- **Native pages (5):** P1 `Overview` = pipeline, pipelineOverride, qualityPreset, gamePreset, buildingPipe,
  vehiclePipe, waterStyle, colorFilter, gta5Mode, ssaoEnable + `More >` + `Back`; P2 = smaaEnable, fxaaEnable,
  godRaysEnable, heightFogEnable, motionBlurEnable, doRadiosity, radiosityEnable, colorFilterEnable,
  ivGradeEnable, grainEnable + `More >` + `Back`; P3 = sssEnable, sssPostProcessEnable, vcsTrails,
  pipeChainEnable, waterParallaxEnable, sunGlare, infraredVision, nightVision, neoWaterDrops, neoBloodDrops
  + `More >` + `Back`; P4 = effectsEnable, fireFxEnable, smokeFxEnable, emberFxEnable, fireFxTier,
  fireFxMaxPuffs, fireFxHalfRes, normalMapEnable, normalBufferEnable, detailMaps + `More >` + `Back`;
  P5 = buildingPBRWetGGX, noiseDetail, dualPass, ps2Modulate, usePCTimecyc, gpuParticlesEnable,
  texAlphaClassify, stateBaselineEnable, defaultCbShaderHygiene (9) + `Back`.
- **Stepper/format:** `pipeline` wraps `PBR, PS2, Xbox, Mobile, GTAIV, GTA5`; `buildingPipe`
  `PS2, Xbox, GTAIV, PBR, Vanilla`; `vehiclePipe` 12 names (`menu_settings.cpp:181-183`); `waterStyle`
  `Xbox, IV, V`; `colorFilter` `None, PS2, PC, Mobile, III, VC, VCS, GTAIV, Modern`; `infraredVision`/
  `nightVision` `PS2, PC`; `fireFxTier` `Off (0)…Raymarch (3)`; `pipelineOverride` −1..4 step 1;
  `gta5Mode` 0..1 step 1 (INT → `0`/`1`); `fireFxMaxPuffs` 16..1024 step 16 (`kIntKeySteps`,
  `menu_native.cpp:505`); BOOL rows ON/OFF.
- **Gates:** `colorFilter` `RG_COLORFILTER` — inactive while `colorFilterEnable=0`, **hard override** under
  PBR (`Modern (8)`, disabled; `menu_settings.cpp:1823-1831`); `sunGlare` `RG_SUNGLARE` (needs build hook);
  `neoWaterDrops` `RG_NEODROPS`; `fireFxEnable/smokeFxEnable/emberFxEnable/fireFxTier/fireFxMaxPuffs/
  fireFxHalfRes` `RG_EFFECTS_FX`; `normalMapEnable` `RG_NORMMAP_PLG`; `texAlphaClassify` `RG_TEXALPHA`
  unless `buildingPipe=BUILDING_PBR` or `vehiclePipe=CAR_MODERN`. `qualityPreset` carries the RESTART flag.
- **onEdit shims:** `pipeline`→`ApplyPipelineFromMenu`; `pipelineOverride`→`ApplyPipelineOverrideFromMenu`;
  `gta5Mode`→`Gta5ModeRowEdit`; `colorFilterEnable`→`cfEnableRowIntent` (mirror row `menu_settings.cpp:827`).
  `buildingPipe`/`vehiclePipe` have `onEdit=NULL` (raw pipe edit only — footer must say so).
- **Notes/footer:** `pipeline` remap note, `pipelineOverride` `-1 = off…`, `qualityPreset` LOAD-TIME ONLY,
  `gamePreset` "written by the Style combo / presets", `waterParallaxEnable` "rest of the water look lives on
  the Water page", `fireFx*` "inert" notes, `gpuParticlesEnable` wake-foam note.
- **Acceptance:** ROOT slot 0 → `Overview`; 5 pages with the row lists above; last row of P5 at Y=370 with
  Back at Y=400; changing `pipeline` writes the slot INI and logs `[NativeMenu] set key=pipeline value=…`;
  under PBR `colorFilter` is disabled and reads `Modern (8)`; `qualityPreset`/`gamePreset` show `[RO]`.
- **Hardening:** derive page order from the registry on every rebuild; after a `pipeline`/`buildingPipe`
  edit that flips the PBR lock, no cached dim state may survive (recompute per frame); `fireFxMaxPuffs`
  clamped 16..1024 by the stepper.

---

## Chapter 33 — Section — PC Quality-of-Life (General)

- **Section:** id `General` · label `PC Quality-of-Life` · category `General` (slot 1) · switch none ·
  generic pane · desc: PC-parity fixes, vanilla profile (`menu_sections.cpp:82-85`).
- **Inventory (24):** BOOL 11 · BOOL8 1 (`fixPcCarLight`) · INT 2 (`transparentLockon`,
  `reflectionMsaaLevel`, the latter carrying `onEdit`) · FLOAT 5 (sun ×4, `edgeSmoothStrength`) · ENUM 3
  (`treeFx`, `reflectionStyle`, `coronaZtest`) · NONE 2 (`qolVanillaProfile`, `hudSpriteFix`) ⇒ 22 editable /
  2 read-only.
- **Groups:** PC Quality-of-Life (2) · QoL: Sun, glare & sprites (7) · QoL: Vegetation & trees (5) ·
  QoL: Reflections & startup patches (6) · QoL: Building shading (2) · QoL: HUD & interior (2).
- **Native pages (3):** P1 = vanillaMode, qolVanillaProfile, sunGlare, sunCoronaIntensity, sunCoreIntensity,
  sunStreakIntensity, sunStreakSize, cutsceneGlareFix, pointLightSpriteFix, grassFixPlacement + `More >` +
  `Back`; P2 = grassBackfaceCull, grassAddAmbient, treeFx, treeWind, mirrorDistortionFix, reflectionMsaaLevel,
  reflectionStyle, coronaZtest, fixPcCarLight, transparentLockon + `More >` + `Back`; P3 = edgeSmooth,
  edgeSmoothStrength, interiorAmbientFix, hudSpriteFix (4) + `Back`.
- **Stepper/format:** sun floats 0..2 step 0.05; `edgeSmoothStrength` 0..4 step 0.05; `treeFx` ENUM
  `Off (0), PC (1), PC+ (2), Console (3)`; `reflectionStyle` ENUM over `s_reflStyleNames` including `Custom`
  (`PresetChoice`, menu-local); `coronaZtest` ENUM base −1 `- (leave alone), PS2 (disable z-test),
  PC (force z-test)`; `reflectionMsaaLevel` 0..8 step 2 + `MsaaLevelRowEdit` snap 0/2/4/8;
  `transparentLockon` 0..1 step 1; `fixPcCarLight` BOOL8 ON/OFF; `vanillaMode` ON/OFF (menu-local
  `s_vanillaMode`, not saved — `parity §1.2`).
- **Restart flags:** `treeWind`, `fixPcCarLight`, `transparentLockon` (`menu_rows.cpp:272-278`).
- **Gates:** `sunGlare` `RG_SUNGLARE` only. `qolVanillaProfile`, `hudSpriteFix` grey (`[RO]`).
- **onEdit shims:** `vanillaMode`→`vanillaModeRowEdit` (snapshot/apply of the vanilla profile);
  `treeFx`→`treeFxRowEdit`; `reflectionMsaaLevel`→`MsaaLevelRowEdit`; `reflectionStyle`→
  `ReflectionStyleRowEdit` (depends on `ReflectionStyleSyncChoice` — call before page build).
- **Footer:** `vanillaMode` master-switch note; `qolVanillaProfile` "Every fix row OFF and every mode row at
  Default = unmodified PC behaviour"; each `*Fix` row's consumer note.
- **Acceptance:** `vanillaMode` toggles and its dependent rows reflect the profile after one rebuild;
  `reflectionStyle` cycles 5 names incl `Custom` and writes the style constants; restart rows show the
  restart badge/flag in the footer; `qolVanillaProfile`/`hudSpriteFix` non-editable.
- **Hardening:** `vanillaMode` state is not in Config — never include it in save/restore or changed-only
  (its `RowIsChanged` returns true because it has no default; ch62 excludes it by key [S]); `treeFx`
  edit must be re-checked after `treeFxRowEdit` mutates Config (values re-read each frame anyway).

---

## Chapter 34 — Section — SMAA

- **Section:** id `SMAA` · label `SMAA` · category `PostFX` (slot 2) · master switch `EF_SMAA`
  (`smaaEnable`, `menu_sections.cpp:372-395`) · generic pane.
- **Inventory (1):** `smaaEnable` RK_BOOL, editable. Note: "Mirror of the switch on the main pane. SMAA has
  no other settings - quality is fixed by the implementation" (`menu_settings.cpp:779-781`).
- **Pages (1):** P1 `SMAA` = `smaaEnable` (slot 0, Y=100, value `ON`/`OFF`) + `Back` (slot 1, Y=130).
- **Stepper/format:** BOOL — L/R/Accept flips; value `ON`/`OFF`; edit → `FinishRowEdit` → persist.
- **Gates/dimming:** none on the row; the section's OFF state (master switch off) is not a row gate — show
  it only in the footer (`SMAA is off`, [S]) and in the category list suffix (ch31).
- **onEdit shims:** none. **Persistence:** auto-persist after edit.
- **Footer:** the row's `note` (above); Back shows vanilla `FEH_BPO`.
- **Acceptance:** category `PostFX` → `SMAA` shows exactly 2 rows; toggling writes `smaaEnable=` in the
  active slot INI and logs one `[NativeMenu] set key=smaaEnable …`; value colour is normal/selected, never
  disabled.
- **Hardening:** one-row page is the smallest legal page — `AddItem` must still place `Back` at slot 1
  (do not let an empty-rows fallback fire when count==1); no gate bits to cache.

---

## Chapter 35 — Section — SSAO

- **Section:** id `SSAO` · label `SSAO` · category `PostFX` (slot 3) · master switch `EF_SSAO`
  (`ssaoEnable`) · generic pane.
- **Inventory (10):** BOOL 2 (`ssaoEnable`, `ssaoTemporalEnable`) · INT 1 (`ssaoBlurPasses`) · FLOAT 5
  (`ssaoRadius`, `ssaoPower`, `ssaoTemporalBlend`, `ssaoBlurRadius`, `ssaoDepthThreshold`) · STATIC 1
  (`ssaoSampleCount`) · STATICF 1 (`ssaoKernelSize`) ⇒ 8 editable / 2 read-only.
- **Pages (1):** P1 `SSAO` = ssaoEnable, ssaoRadius, ssaoPower, ssaoKernelSize, ssaoSampleCount,
  ssaoTemporalEnable, ssaoTemporalBlend, ssaoBlurPasses, ssaoBlurRadius, ssaoDepthThreshold (10) + `Back`.
- **Stepper/format:** `ssaoRadius` 0..5 step 0.05; `ssaoPower` 0.5..4 step 0.05 (range clamp mirrors
  `ClampMenuRanges` `menu_sections.cpp:414-418`); `ssaoTemporalBlend` 0.01..0.95 step 0.01;
  `ssaoBlurPasses` 0..3 step 1; `ssaoBlurRadius` 1..8 step 0.05; `ssaoDepthThreshold` 0.001..0.1 with key
  override step 0.001 (`menu_native.cpp:499`); read-only rows `Kernel size` / `Sample count` display their
  stored value + ` [RO]`.
- **Gates/dimming:** none (`RowGate` has no SSAO bit). Read-only rows are grey via `RowIsGrey` (STF/S).
- **onEdit shims:** none; mirror key `ssaoEnable` is shared with Main P1 (`menu_settings.cpp:300`).
- **Footer:** `ssaoKernelSize` note ("Not wired to the shader - AO spread is Radius…"), `ssaoSampleCount`
  note ("Fixed at 16 samples in the shader…").
- **Acceptance:** `ssaoPower` cannot step outside 0.5..4 from the menu; `ssaoTemporalBlend` floor 0.01;
  Accept on either RO row opens the overlay; toggling `ssaoEnable` here is visible on Main P1 on return.
- **Hardening:** `ssaoPower` range is also enforced at load/save (`main_config.cpp`, `ClampMenuRanges` gap
  18) — the stepper clamp is the only native guard; `ssaoDepthThreshold` 0.001 steps cross 0.1 in 100 presses
  (accept slow ramp, or ch68 acceleration [S]).

---

## Chapter 36 — Section — Depth of field (DOF)

- **Section:** id `DOF` · label `Depth of field` · category `PostFX` (slot 4) · master switch `EF_DOF`
  (`dofEnable`) · generic pane.
- **Inventory (5):** BOOL 1 (`dofEnable`) · FLOAT 4 (`dofFocusDistance`, `dofFocusRange`, `dofBokehRadius`,
  `dofMaxBlur`) ⇒ all editable.
- **Pages (1):** P1 `Depth of field` = dofEnable, dofFocusDistance, dofFocusRange, dofBokehRadius,
  dofMaxBlur (5) + `Back`.
- **Stepper/format:** `dofFocusDistance` 0..100 step 1.0; `dofFocusRange` 0.1..50 step 1.0;
  `dofBokehRadius` 1..10 step 0.05; `dofMaxBlur` 0..1 step 0.01; `dofEnable` ON/OFF. `dofEnable` is in the
  NEW-pill list (`RowIsNewKey`, `menu_rows.cpp:294-296`) [V].
- **Gates/dimming:** `dofFocusDistance`, `dofFocusRange`, `dofBokehRadius`, `dofMaxBlur` → `RG_DOF` while
  `dofEnable=0` ("Depth of field is off (dofEnable=0)."); values stay editable.
- **onEdit shims:** none.
- **Footer:** inactive reason text for the 4 detail rows when off; else the row `note`; `dofEnable` shows
  default `FET_MIG`.
- **Acceptance:** turning DOF off dims exactly the 4 detail rows (not the master), footer explains why;
  `dofFocusDistance` hits exactly 0 and 100; change persists to `dofFocusDistance=`.
- **Hardening:** step granularity for `dofFocusDistance`/`dofFocusRange` (1.0) matches the auto range table
  (`menu_native.cpp:529-535`); keep floor/ceil clamp so 0.1..50 never yields 50.05.

---

## Chapter 37 — Section — Bloom

- **Section:** id `Bloom` · label `Bloom` · category `PostFX` (slot 5) · master switch `EF_BLOOM`
  (`bloomEnable`) · generic pane.
- **Inventory (4):** BOOL 1 (`bloomEnable`) · FLOAT 2 (`bloomThreshold`, `bloomIntensity`) · ENUM 1
  (`bloomQuality`) ⇒ all editable.
- **Pages (1):** P1 `Bloom` = bloomEnable, bloomQuality, bloomThreshold, bloomIntensity (4) + `Back`.
- **Stepper/format:** `bloomQuality` ENUM `Low (0), Medium (1), High (2), Ultra (3)` (note "0-3 = 2..6 mips");
  `bloomThreshold` 0..2 step 0.05; `bloomIntensity` 0..3 step 0.05; `bloomEnable` ON/OFF; NEW-pill key.
- **Gates/dimming:** `RG_BLOOM` on `bloomQuality`, `bloomThreshold`, `bloomIntensity` while `bloomEnable=0`.
- **onEdit shims:** none.
- **Footer:** inactive text "Bloom is off (bloomEnable=0)." when off; quality note otherwise.
- **Acceptance:** ENUM wraps Low→Ultra→Low; all three detail rows dim when off; INI writes
  `bloomQuality=`/`bloomThreshold=`/`bloomIntensity=`.
- **Hardening:** enum count from `s_bloomQ` (4) — never hard-code; stepper quantises floats by `floorf`
  rounding (`menu_native.cpp:612-615`).

---

## Chapter 38 — Section — Motion blur

- **Section:** id `Motion blur` · label `Motion blur` · category `PostFX` (slot 6) · master switch
  `EF_MOTION_BLUR` (`motionBlurEnable`) · generic pane.
- **Inventory (6):** BOOL 3 (`motionBlurEnable`, `motionBlurCameraAware`, `velocityBufferEnable`) · FLOAT 3
  (`motionBlurStrength`, `motionBlurRadial`, `motionBlurSpeedFactor`) ⇒ all editable.
- **Groups:** Motion blur (5) · Velocity buffer (1).
- **Pages (1):** P1 `Motion blur` = motionBlurEnable, motionBlurStrength, motionBlurRadial,
  motionBlurSpeedFactor, motionBlurCameraAware, velocityBufferEnable (6) + `Back`.
- **Stepper/format:** strength/radial 0..1 step 0.01; speedFactor 0..2 step 0.05; booleans ON/OFF.
- **Gates/dimming:** `RG_MOTIONBLUR` (gate list `menu_settings.cpp:101-104`) on strength, radial,
  speedFactor, cameraAware while `motionBlurEnable=0`; `velocityBufferEnable` is not gated.
- **onEdit shims:** none.
- **Footer:** `motionBlurEnable` master note; inactive text "Motion blur is off (motionBlurEnable=0).";
  `velocityBufferEnable` note (screen-space velocity target).
- **Acceptance:** velocity buffer row stays bright when blur is off; the other 4 dim; 6 rows + Back at
  slot 6 (no `More >`).
- **Hardening:** none beyond standard; `velocityBufferEnable` also mirrors the `normalBufferEnable` family
  wording (keep notes verbatim from registry).

---

## Chapter 39 — Section — God rays

- **Section:** id `God rays` · label `God rays` · category `PostFX` (slot 7) · master switch `EF_GOD_RAYS`
  (`godRaysEnable`) · generic pane.
- **Inventory (6):** BOOL 1 (`godRaysEnable`) · INT 1 (`godRaysNumSamples` 1..64) · FLOAT 4
  (`godRaysExposure`, `godRaysDecay`, `godRaysDensity`, `godRaysWeight`) ⇒ all editable.
- **Pages (1):** P1 `God rays` = godRaysEnable, godRaysExposure, godRaysDecay, godRaysDensity,
  godRaysWeight, godRaysNumSamples (6) + `Back`.
- **Stepper/format:** `godRaysExposure` 0..0.05 with key override step 0.001 (`menu_native.cpp:498`);
  decay/density 0..2 step 0.05; weight 0..5 step 0.05; samples 1..64 step 1.
- **Gates/dimming:** `RG_GODRAYS` on the 5 detail rows while `godRaysEnable=0`.
- **onEdit shims:** none.
- **Footer:** "God rays are off (godRaysEnable=0)." when off; master note otherwise.
- **Acceptance:** exposure takes 50 presses to cross 0..0.05 at 0.001 (expected); samples clamps at 64;
  detail rows dim when off.
- **Hardening:** exposure range is tiny — a coarse auto step (0.001 via override) is mandatory; keep the
  override key table entry in sync.

---

## Chapter 40 — Section — Sun shafts

- **Section:** id `Sun shafts` · label `Sun shafts` · category `PostFX` (slot 8) · master switch
  `EF_SUN_SHAFTS` (`sunShaftsEnable`) · generic pane.
- **Inventory (3):** BOOL 1 (`sunShaftsEnable`) · FLOAT 2 (`sunShaftsDensity`, `sunShaftsDecay`) ⇒ all
  editable.
- **Pages (1):** P1 `Sun shafts` = sunShaftsEnable, sunShaftsDensity, sunShaftsDecay (3) + `Back`.
- **Stepper/format:** density/decay 0..1 step 0.01; switch ON/OFF. `sunShaftsEnable` is NEW-pill.
- **Gates/dimming:** `RG_SUNSHAFTS` on density, decay while `sunShaftsEnable=0`.
- **onEdit shims:** none.
- **Footer:** inactive text "Sun shafts are off (sunShaftsEnable=0)."; otherwise row note.
- **Acceptance:** 3 rows + Back at slot 3; toggling updates Main P3 mirror.
- **Hardening:** none; keep desc "Volumetric sun shafts: density and decay." (`menu_sections.cpp:105-107`)
  as the footer fallback line.

---

## Chapter 41 — Section — Height fog

- **Section:** id `Height fog` · label `Height fog` · category `PostFX` (slot 9) · master switch
  `EF_HEIGHT_FOG` (`heightFogEnable`) · generic pane.
- **Inventory (8):** BOOL 1 (`heightFogEnable`) · FLOAT 7 (`heightFogDensity`, `heightFogHeightFalloff`,
  `heightFogStartHeight`, `heightFogR`, `heightFogG`, `heightFogB`, `heightFogTimecycleScale`) ⇒ all editable.
- **Pages (1):** P1 `Height fog` = heightFogEnable, heightFogDensity, heightFogHeightFalloff,
  heightFogStartHeight, heightFogR, heightFogG, heightFogB, heightFogTimecycleScale (8) + `Back`.
- **Stepper/format:** density 0..0.01 with key override 0.0005; falloff 0..5 step 0.05; start height
  −100..500 step **1.0** (auto table; the 5.0 entry in `kIntKeySteps` (`menu_native.cpp:512`) never applies
  to a FLOAT row — gap noted); R/G/B 0..1 step 0.01; timecycle scale 0..5 step 0.05.
- **Gates/dimming:** `RG_HEIGHTFOG` on the 7 detail rows while `heightFogEnable=0`.
- **onEdit shims:** none.
- **Footer:** "Height fog is off (heightFogEnable=0)."; density/falloff notes ("0 = default 0.0015…",
  "exp(-falloff * height)…"); "All-zero R/G/B = use the timecycle horizon colour".
- **Acceptance:** RGB rows 0..1 with 0.01 steps; start height reaches −100 and 500 exactly in 600 steps;
  detail dim when off.
- **Hardening:** [S] move `heightFogStartHeight` 5.0 into `kFloatKeySteps` (fixes 600-press traversal);
  clamp quantisation at range ends.

---

## Chapter 42 — Section — Tonemap

- **Section:** id `Tonemap` · label `Tonemap` · category `PostFX` (slot 10) · **no master switch**
  (`sw=-1`, always active — `menu_sections.cpp:111-113`) · generic pane.
- **Inventory (10):** BOOL 1 (`tonemapAutoExposure`) · FLOAT 8 (`tonemapAdaptSpeed`, `tonemapKeyStrength`,
  `tonemapMinExposure`, `tonemapMaxExposure`, `tonemapCurveLows`, `tonemapCurveHighs`, `tonemapCurveMid`,
  `tonemapBlackLift`) · ENUM 1 (`tonemapOperator`) ⇒ all editable.
- **Pages (1):** P1 `Tonemap` = tonemapAutoExposure, tonemapAdaptSpeed, tonemapKeyStrength,
  tonemapMinExposure, tonemapMaxExposure, tonemapCurveLows, tonemapCurveHighs, tonemapCurveMid,
  tonemapBlackLift, tonemapOperator (10) + `Back`.
- **Stepper/format:** adapt speed 0.01..1 step 0.01; key strength 0..1 step 0.01; min exposure −0.5..0.5
  step 0.01; max exposure −0.5..1.0 step 0.01; curve lows/highs −1..1 step 0.05; curve mid 0..1 step 0.01;
  black lift 0..0.1 with key override 0.005 (`menu_native.cpp:500`); operator ENUM
  `Filmic, ACES 1.3, ACES 2.0, AgX, Frostbite, GT7` (base 0).
- **Gates/dimming:** `RG_TONEMAP` on adapt speed, key strength, min/max exposure while
  `tonemapAutoExposure=0` ("Frame-adaptive exposure is off…: timecyc exposure wins.").
- **onEdit shims:** none. **Clamp:** menu-side `ClampMenuRanges` pins `min ≤ max` and curve bounds
  (`menu_sections.cpp:495-525`) but native pages skip it (parity gap 18) — [S] after a min/max edit apply
  the same `min = min(max)` rule inside the stepper.
- **Footer:** inactive text; min/max exposure notes; operator note.
- **Acceptance:** min/max remain ordered after any edit; curve lows/highs clamp ±1; operator cycles 6 names;
  section never shows an OFF state.
- **Hardening:** the min/max pin must run before `FinishRowEdit`/persist so the INI never holds min>max.

---

## Chapter 43 — Section — Film grain

- **Section:** id `Film grain` · label `Film grain` · category `PostFX` (slot 11) · master switch `EF_GRAIN`
  (`grainEnable`) · generic pane.
- **Inventory (3):** BOOL 1 (`grainEnable`) · FLOAT 1 (`grainIntensity`) · ENUM 1 (`grainFilter`) ⇒ all
  editable.
- **Pages (1):** P1 `Film grain` = grainEnable (`Grain filter`, ON/OFF), grainIntensity, grainFilter
  (`Grain filter`, `PS2`/`PC`) (3) + `Back`.
- **Stepper/format:** intensity 0..1 step 0.01; `grainFilter` ENUM `PS2, PC`; both switch rows ON/OFF.
- **Gates/dimming:** `RG_GRAIN` on `grainIntensity` while `grainEnable=0` (not on `grainFilter`).
- **onEdit shims:** none.
- **Footer:** `grainIntensity` note ("0 = off. The new FX grain pass (postfx_newfx.cpp) - separate from the
  legacy kernel…"); when `grainEnable=0` the inactive text replaces it.
- **Acceptance:** three rows + Back; intensity dims when the FX pass is off; `grainFilter` stays editable.
- **Hardening / gap:** **both** rows are labelled `Grain filter` in the registry (`menu_settings.cpp:1146`
  and `1154`) and land side-by-side on one page — [S] disambiguate in the native label only (`Grain FX`
  for `grainEnable`, or prefix the legacy row) without editing the ImGui registry, or accept the duplicate
  (must be decided before ch70 screenshots).

---

## Chapter 44 — Section — Colour filter

- **Section:** id `Colour filter` · label `Colour filter` · category `PostFX` (slot 12) · master switch
  `EF_COLOUR_FILTER` (`colorFilterEnable`) · generic pane.
- **Inventory (16):** BOOL 1 (`colorFilterEnable`) · BOOL8 1 (`YCbCrCorrection`) · INT 4 (`blurLeft`,
  `blurTop`, `blurRight`, `blurBottom` 0..255-range style −1000..1000) · FLOAT 10 (luma/Cb/Cr scale+offset
  ×6, `rgb1Mult`, `rgb2Mult`, `caIntensity`, `vignetteIntensity`) ⇒ all editable.
- **Groups:** Colour filter / YCbCr (10) · crop offsets (4) · Lens group (2).
- **Pages (2):** P1 = colorFilterEnable, YCbCrCorrection, lumaScale, lumaOffset, CbScale, CbOffset,
  CrScale, CrOffset, rgb1Mult, rgb2Mult + `More >` + `Back`; P2 = blurLeft, blurTop, blurRight, blurBottom,
  caIntensity, vignetteIntensity (6) + `Back`.
- **Stepper/format:** Y scale 0..10 step 0.1; Y/Cb/Cr offsets −1..1 step 0.05; RGB mults 0..2 step 0.05;
  crop offsets −1000..1000 with key override 10 (`menu_native.cpp:508-511`); ca/vignette 0..1 step 0.01;
  `YCbCrCorrection` BOOL8 ON/OFF.
- **Gates/dimming:** `colorFilter` is not on this tab; `colorFilterEnable` here and on Main are the same
  field and both run `cfEnableRowIntent`. (The `colorFilter` enum row lives on Main and is hard-overridden
  under PBR.)
- **onEdit shims:** `colorFilterEnable`→`cfEnableRowIntent` (`menu_settings.cpp:827-828`).
- **Footer:** lens notes ("0 = off. Radius/contrast are hard-coded 0.85/0.45…"); `caIntensity` is NEW-pill.
- **Acceptance:** `More >` opens P2 titled `Colour filter`; crop offsets move in 10s and stop at ±1000;
  toggling `colorFilterEnable` reflects on Main P2.
- **Hardening:** `YCbCrCorrection` is a `bool` field — bridge must use the BOOL8 path, not int; 4 crop offsets
  share one step override each (keep the 4 keys in the table).

---

## Chapter 45 — Section — GTA IV

- **Section:** id `GTA IV` · label `GTA IV` · category `PostFX` (slot 13) · master switch `EF_IV_GRADE`
  (`ivGradeEnable`) · generic pane.
- **Inventory (22 in source; parity table says 24 — gap):** BOOL 1 (`ivGradeEnable`) · MASK 5
  (`ivGradeMaskExposure/Desaturation/Gamma/Vignette/Bloom`) · NONE 2 (`ivGradeMaskSaturation`,
  `ivGradeMaskCurves` reserved) · ENUM 1 (`ivGradePreset`) · FLOAT 7 (`ivDesaturation`, `ivGamma`,
  `ivVignetteIntensity`, `ivVignetteRadius`, `ivVignetteContrast`, `ivBloomIntensity`, `ivExposure`) ·
  STATICF 2 (`ivSaturation [dead]`, `ivCurves [dead]`) · STATIC 4 (`ivWater/ivShadows/ivPeds/ivWeather
  [dead]`) ⇒ 14 editable / 8 read-only.
- **Pages (3):** P1 = ivGradeEnable, 5 masks, Saturation stage [reserved], Curves stage [reserved],
  ivGradePreset, ivDesaturation + `More >` + `Back`; P2 = ivGamma, ivSaturation, ivCurves,
  ivVignetteIntensity, ivVignetteRadius, ivVignetteContrast, ivBloomIntensity, ivExposure, ivWater, ivShadows
  + `More >` + `Back`; P3 = ivPeds, ivWeather (2) + `Back`.
- **Stepper/format:** masks = MASK toggle via `IvGradeMaskSet` (bridge `menu_native.cpp:566-571`);
  desaturation 0..2 step 0.05; gamma 0.5..2 step 0.01; vignette intensity/radius 0..2 step 0.05; contrast
  0..5 step 0.05; bloom 0..2 step 0.05; exposure 0..3 step 0.05; preset ENUM over
  `s_ivGradePresetNames` incl `Custom`.
- **Gates/dimming:** `RG_IVGRADE` on the 5 masks + 7 live floats (plus dead rows) while `ivGradeEnable=0`.
- **onEdit shims:** masks→`IvGradeMaskRowEdit` (also flips preset to Custom); preset→`IvGradePresetRowEdit`;
  7 `rFg` floats→`IvGradePresetSyncChoice`. **Sync before build:** `IvGradePresetSyncChoice` (gap 8).
- **Footer:** mask bit notes (neutral values when off); preset note (IV Full / IV Grade-only / IV Off, mask
  values); dead rows `[dead] …` notes.
- **Acceptance:** toggling a stage bit flips `ivGradePreset` to `Custom`; selecting `IV Full` re-enables 5
  bits; P1 first row is the master; dead/reserved rows show `[RO]` and are never editable.
- **Hardening:** mask writes go through `IvGradeMaskSet`, never raw int; 3 pages means `rowOffset` must be
  clamped when the registry changes; [S] reconcile the 22-vs-24 parity count (no hidden 23rd/24th row in
  `BuildSettingRows` at this snapshot).

---

## Chapter 46 — Section — Screen-space SSS

- **Section:** id `SSS` · label `Screen-space SSS` · category `PostFX` (slot 14) · master switch `EF_SSS`
  (`sssEnable`) · generic pane.
- **Inventory (15):** BOOL 3 (`sssEnable`, `sssPostProcessEnable`, `skinEnhanceEnable`) · FLOAT 12
  (`sssIntensity`, `sssVegIntensity`, `sssSkinIntensity`, `sssClothIntensity`, `sssPostProcessStrength`,
  `sssPostProcessRadius`, `sssPostProcessThreshold`, `sssAmbientBoost`, `skinWrapFactor`,
  `skinSpecularPower`, `skinSpecularStrength`, `skinSSSStrength`) ⇒ all editable.
- **Groups:** Screen-space SSS (10) · Material enhancement (skin) (5).
- **Pages (2):** P1 = sssEnable, sssIntensity, sssVegIntensity, sssSkinIntensity, sssClothIntensity,
  sssPostProcessEnable, sssPostProcessStrength, sssPostProcessRadius, sssPostProcessThreshold,
  sssAmbientBoost + `More >` + `Back`; P2 = skinEnhanceEnable, skinWrapFactor, skinSpecularPower,
  skinSpecularStrength, skinSSSStrength (5) + `Back`.
- **Stepper/format:** intensities/strengths/wrap/SSS 0..1 step 0.01; post radius 0..20 step 0.1; ambient
  boost 0..2 step 0.05; skin specular power 0..100 step 1.0; skin specular strength 0..2 step 0.05.
- **Gates/dimming:** `RG_SSSPOST` on post-process strength/radius/threshold/ambient boost while
  `sssPostProcessEnable=0`; `RG_SKIN` on the 4 skin floats while `skinEnhanceEnable=0`.
- **onEdit shims:** none. Mirrors: `sssEnable`, `sssPostProcessEnable` shared with Main.
- **Footer:** inactive text ("SSS post-process blur is off…", "Skin enhancement is off…") else row note.
- **Acceptance:** `skinSpecularPower` reaches 0 and 100 in 100 presses; both subgroups' dim rules fire
  independently; P2 titled `Screen-space SSS` despite the skin group (title rule ch31).
- **Hardening:** `skinSpecularPower` 0..100 at step 1.0 is 100 presses — candidate for ch68 acceleration.

---

## Chapter 47 — Section — Radiosity

- **Section:** id `Radiosity` · label `Radiosity` · category `PostFX` (slot 15) · master switch
  `EF_RADIOSITY` (`doRadiosity`) · generic pane.
- **Inventory (10):** BOOL 3 (`doRadiosity`, `radiosityEnable`, `radiosityAO`) · INT 3
  (`radiosityFilterPasses`, `radiosityRenderPasses`, `radiosityIntensity`) · FLOAT 1 (`radiosityAOStrength`)
  · ENUM 2 (`radiosityType` menu-local, `radiosity` config) · NONE 1 (`rageRadiosity`) ⇒ 9 editable /
  1 read-only.
- **Pages (1):** P1 `Radiosity` = radiosityType, doRadiosity, radiosityEnable, radiosity, radiosityFilterPasses,
  radiosityRenderPasses, radiosityIntensity, radiosityAO, radiosityAOStrength, rageRadiosity (10) + `Back`.
- **Stepper/format:** `radiosityType` ENUM over `s_radTypeNames` (`PS2, Shader` + Custom per PresetChoice);
  `radiosity` ENUM `PS2, Shader`; passes 0..8 step 1; intensity 0..255 step 5 (auto; [S] step 1 or keep);
  AO strength 0..1 step 0.01; switches ON/OFF.
- **Gates/dimming:** none on rows.
- **onEdit shims:** `radiosityType`→`RadiosityTypeRowEdit`; every other field row (`doRadiosity`,
  `radiosityEnable`, `radiosity`, passes ×2, intensity, `radiosityAO`, `radiosityAOStrength`)→
  `RadiosityFieldRowEdited`. **Sync before build:** `RadiositySyncChoice` (gap 8).
- **Footer:** `radiosityType` preset note; `rageRadiosity` note (RAGE-SS description); field rows default.
- **Acceptance:** editing any field flips `radiosityType` to `Custom`; selecting a style restages the fields;
  `rageRadiosity` shows `[RO]`; `doRadiosity` also updates Main P2 mirror.
- **Hardening:** `s_radChoiceInit` must be set by the sync call before the first draw or the Custom snapshot
  is empty (parity gap 8).

---

## Chapter 48 — Section — Pipe chain / SSR

- **Section:** id `Pipe chain` · label `Pipe chain / SSR` · category `PostFX` (slot 16) · master switch
  `EF_PIPE_CHAIN` (`pipeChainEnable`) · generic pane.
- **Inventory (3):** BOOL 2 (`pipeChainEnable`, `pipeChainReflEnable`) · FLOAT 1 (`pipeChainIntensity`) ⇒ all
  editable.
- **Pages (1):** P1 `Pipe chain / SSR` = pipeChainEnable, pipeChainIntensity, pipeChainReflEnable (3) + `Back`.
- **Stepper/format:** intensity 0..1 step 0.01; booleans ON/OFF.
- **Gates/dimming:** `RG_PIPECHAIN` on intensity + reflection pass while `pipeChainEnable=0`
  ("Pipe chain is off (pipeChainEnable=0).").
- **onEdit shims:** none.
- **Footer:** master note ("Intensity and the reflection kill-switch…"); inactive text when off.
- **Acceptance:** 3 rows + Back; turning `pipeChainEnable` off dims the other two but keeps them editable.
- **Hardening:** none; `pipeChainReflEnable` is the postfx reflection kill-switch (note text).

---

## Chapter 49 — Section — VCS trails

- **Section:** id `VCS trails` · label `VCS trails` · category `PostFX` (slot 17) · master switch
  `EF_VCS_TRAILS` (`vcsTrails`) · generic pane.
- **Inventory (4):** BOOL 1 (`vcsTrails`) · INT 3 (`trailsLimit`, `trailsIntensity` 0..255, `trailsResolution`
  1..4) ⇒ all editable.
- **Pages (1):** P1 `VCS trails` = vcsTrails, trailsLimit, trailsIntensity, trailsResolution (4) + `Back`.
- **Stepper/format:** limit/intensity 0..255 step 5 (key override, `menu_native.cpp:506-507`);
  resolution 1..4 step 1; switch ON/OFF.
- **Gates/dimming:** `RG_TRAILS` on the 3 detail ints while `vcsTrails=0`.
- **onEdit shims:** none.
- **Footer:** "VCS trails are off (vcsTrails=0)." when off; master note otherwise.
- **Acceptance:** 4 rows + Back; ints stop at 0/255 and 1/4; detail rows dim when off.
- **Hardening:** 0..255 at step 5 is 51 presses — acceptable; keep overrides for both wide ints.

---

## Chapter 50 — Section — Water

- **Section:** id `Water` · label `Water` · category `Water & World` (slot 18) · **no master switch**
  (`sw=-1`, always drawn — `menu_sections.cpp:135-137`) · generic pane.
- **Inventory (35):** BOOL 11 (incl. `waterParallaxEnable` ×2) · INT 1 (`reflectionMsaaLevel`) · FLOAT 20 ·
  ENUM 3 (`waterStyle`, `waterPreset`, `waterQuality`) ⇒ all editable (no grey rows).
- **Groups:** Water style & quality (4) · Water appearance (15) · Water feature switches (16).
- **Pages (4):** P1 = waterStyle, waterPreset, waterQuality, waterUseTimecycle, waterParallaxEnable,
  waterParallaxScale, waterNormalStrength, waterFresnelPower, waterSpecularPower, waterSpecularIntensity +
  `More >` + `Back`; P2 = waterUnderwaterFog, waterFoamThreshold, waterFoamSoftness, waterShallowR/G/B,
  waterDeepR/G/B, waterParallaxEnable (second row) + `More >` + `Back`; P3 = mirrorDistortionFix,
  reflectionMsaaLevel, waterUnderwaterFog (second row), waterShoreFoam, waterBodyClassify, waterFresnelSplit,
  waterRefractionValid, waterCaustics, waterSss, waterVolume + `More >` + `Back`; P4 =
  waterReflectionStrength, waterReflectionMix, waterTileScale, waterShoreFade, waterTranslucency (5) + `Back`.
- **Stepper/format:** `waterStyle` `Xbox, IV, V`; `waterQuality` `Low, Medium, High, Ultra`; `waterPreset`
  ENUM over `s_waterPresetNames` incl `Custom`; parallax scale 0..4 step 0.05; normal strength 0..4 step
  0.05; fresnel power 0..12 step 0.1; spec power 1..1024 step 1.0; spec intensity 0..4 step 0.05;
  underwater fog 0..4 step 0.05; foam threshold/softness 0..1 step 0.01; shallow/deep RGB 0..1 step 0.01;
  reflection MSAA 0..8 step 2 + `MsaaLevelRowEdit`; reflection strength/mix 0..1 step 0.01; tile scale
  0.1..8 step 0.05; shore fade 0..20 step 0.1; translucency 0..2 step 0.05.
- **Gates/dimming:** `RG_WATER_TC` on the 6 shallow/deep colour rows when `waterUseTimecycle=1`;
  `RG_WATER_PLX` on the 23-key custom-water list (`menu_settings.cpp:119-126`) when `waterParallaxEnable=0`
  (includes `waterStyle`, `waterQuality`, `waterUseTimecycle`, `waterFresnelSplit`). Order in the chain:
  `RG_WATER_TC` before `RG_WATER_PLX`.
- **onEdit shims:** `waterPreset`→`WaterPresetRowEdit`; `rFw` rows (`waterFresnelPower`, `waterSpecularPower`,
  `waterSpecularIntensity`, `waterFoamThreshold`, `waterTileScale`) and `waterNormalStrength`,
  `waterReflectionStrength`, `waterReflectionMix`→`WaterPresetSyncChoice`; `reflectionMsaaLevel`→
  `MsaaLevelRowEdit`. **Sync before build:** `WaterPresetSyncChoice`. `waterFresnelSplit` writes the global
  `g_waterFresnelSplit` (persisted only by `MenuWriteMissingIniKeys`, `menu_sections.cpp:625-626`).
- **Lock markers:** the 5 `rFw` rows carry `waterField` — show `[lock]` when
  `config->waterOverrides.IsOverridden(f)` (`menu_rows.cpp:332-357`); Accept on the marker clears the
  override (ch66).
- **Footer:** `waterPreset` staging note; `waterFresnelSplit` composite note; `waterUnderwaterFog` depth wash
  note; "The custom water pipe is off (waterParallaxEnable=0)…" when off.
- **Acceptance:** duplicate `waterParallaxEnable` (P1/P2) and `waterUnderwaterFog` (P2/P3) both editable and
  consistent; 4 pages with 3 `More >` hops; `[lock]` appears only on overridden fields; `waterUseTimecycle=1`
  dims shallow/deep rows.
- **Hardening:** 4-page offset arithmetic; the `rFw` lock state must be read live per frame (not cached);
  `specularPower` 1..1024 at step 1.0 is 1023 presses — add acceleration or a 16-step tier [S].

---

## Chapter 51 — Section — Clouds

- **Section:** id `Clouds` · label `Clouds` · category `Water & World` (slot 19) · no master switch
  (`menu_sections.cpp:138-140`) · generic pane.
- **Inventory (6):** BOOL 6 (`cloudNoiseFix`, `cloudFilterFix`, `cloudAlphaFix`, `cloudFogFix`,
  `cloudStage0Fix`, `cloudZFix`), all `rWn` with notes, all editable, each default ON.
- **Pages (1):** P1 `Clouds` = cloudNoiseFix, cloudFilterFix, cloudAlphaFix, cloudFogFix, cloudStage0Fix,
  cloudZFix (6) + `Back` (labels: Noise field (s9), Linear filtering, Alpha-test fringe, Fog off,
  Stage-0 + shader hygiene, Depth guard).
- **Stepper/format:** ON/OFF toggles.
- **Gates/dimming:** none.
- **onEdit shims:** none. Persistence: `saveConfigTo` omits these fields; `MenuWriteMissingIniKeys` writes
  all six (`menu_sections.cpp:627-638`) — auto-persist already calls it.
- **Footer:** each row's sub-fix note ("0 = disable ONLY this sub-fix.").
- **Acceptance:** toggling one sub-fix leaves the other five unchanged in the INI; six writes visible in the
  active slot INI after one edit.
- **Hardening:** these keys are outside the normal save path — a failed `MenuWriteMissingIniKeys` must be
  logged (it already has a throttle receipt `menu_sections.cpp:657-658`).

---

## Chapter 52 — Section — Buildings

- **Section:** id `Buildings` · label `Buildings` · category `Water & World` (slot 20) · no master switch ·
  generic pane.
- **Inventory (3):** ENUM 1 (`buildingPipe`, mirror of Main), BOOL 1 (`bldEnvReflect`), FLOAT 1
  (`bldSkyReflect` 0..1) ⇒ all editable.
- **Pages (1):** P1 `Buildings` = buildingPipe, bldEnvReflect, bldSkyReflect (3) + `Back`.
- **Stepper/format:** `buildingPipe` ENUM `PS2, Xbox, GTAIV, PBR, Vanilla` (base 0); `bldSkyReflect` 0..1
  step 0.01; `bldEnvReflect` ON/OFF.
- **Gates/dimming:** none on rows; note that changing `buildingPipe` to PBR triggers the Main `colorFilter`
  hard override (recompute per frame).
- **onEdit shims:** `buildingPipe` `onEdit=NULL` (raw pipe edit only; note says so — `menu_settings.cpp:1207-1208`).
- **Footer:** `buildingPipe` mirror note; `bldEnvReflect` "restores the additive Envcolor … reflection";
  `bldSkyReflect` superset note.
- **Acceptance:** 3 rows + Back; switching to PBR makes Main's `colorFilter` show `Modern (8)` disabled when
  revisited.
- **Hardening:** shared enum with Main — both rows write the same field; no drift possible. `buildingPipe`
  edit does not call `derivePipelineFromPipes` (same as ImGui) — do not add it.

---

## Chapter 53 — Section — Vehicle

- **Section:** id `Vehicle` · label `Vehicle` · category `Vehicle & Peds` (slot 21) · no master switch ·
  generic pane.
- **Inventory (30):** BOOL 6 (`vehAutoChrome`, `vehEnvStrengthMode`, `vehEnvFallback`, `vehEnvMask`,
  `vehWetEnv`, `envMapUseLODs`) · INT 3 (`envMapSize`, `reflectionMsaaLevel`, `vehPBRLayers`) · FLOAT 19 ·
  ENUM 2 (`vehiclePipe`, `reflectionStyle`) ⇒ all editable (19 floats: 6 chrome, 6 reflection fields,
  `vehEnvGlint`, `envMapFarClipMult`, 2 env mults, 3 PBR/legacy floats).
- **Groups:** Vehicle pipe (1) · Chrome BRDF (6) · Reflections (11) · Env map target (6) · PBR vehicle (3) ·
  Legacy car-pipe shading (3).
- **Pages (3):** P1 = vehiclePipe, chromeF0, chromeGloss, chromeMetallic, chromeEnvBoost, chromeClearcoat,
  vehAutoChrome, reflectionStyle, vehEnvIntensity, vehEnvStrengthMode + `More >` + `Back`; P2 = envPower,
  envFresnel, pbrIblAmbientWeight, vehChromeEnvThreshold, vehEnvFallback, vehEnvMask, vehWetEnv,
  vehEnvGlint, envMapSize, envMapUseLODs + `More >` + `Back`; P3 = envMapFarClipMult, reflectionMsaaLevel,
  envShininessMult, envSpecularityMult, vehPBRLayers, pbrAmbientFloor, vehPrelightFallback,
  leedsShininessMult, neoShininessMult, neoSpecularityMult (10) + `Back`.
- **Stepper/format:** `vehiclePipe` 12 names (`menu_settings.cpp:183`); `reflectionStyle` ENUM over
  `s_reflStyleNames` incl `Custom`; chrome F0/gloss/metallic/clearcoat 0..1 step 0.01; env boost 0..4 step
  0.05; `vehEnvIntensity` 0..0.4 step 0.01; `envPower` 1..128 step 1.0; `envFresnel` 0..0.4 step 0.01;
  `pbrIblAmbientWeight` 0..2 step 0.05; threshold 0..10 step 0.1; glint 0..1 step 0.01; `envMapSize` 4..2048
  step 128 (`kIntKeySteps`, snaps power-of-two in `EnvMapSizeRowEdit`); `envMapFarClipMult` 0.1..10 step 0.1;
  `reflectionMsaaLevel` 0..8 step 2; env mults 0..10 step 0.1; `vehPBRLayers` 0..255 step 5 (auto — [S]
  step 1); PBR/legacy floats 0..1 step 0.01.
- **Gates/dimming:** none on rows. Lock markers: 6 `reflField` rows (`vehEnvIntensity`, `vehEnvStrengthMode`,
  `envPower`, `envFresnel`, `pbrIblAmbientWeight`, `vehChromeEnvThreshold`) show `[lock]` while
  `ReflectionFieldOverridden(f)` (`menu_rows.cpp:364-392`).
- **onEdit shims:** `reflectionStyle`→`ReflectionStyleRowEdit`; the 6 `reflField` rows dispatch
  `ReflectionFieldRowEdited` inside `FinishRowEdit` (`menu_rows.cpp:176-182`); `envMapSize`→
  `EnvMapSizeRowEdit`; `reflectionMsaaLevel`→`MsaaLevelRowEdit`. **Sync before build:**
  `ReflectionStyleSyncChoice`.
- **Footer:** reflection style note; env-map size note ("power of two"); lock tooltip text when overridden.
- **Acceptance:** 3 pages; `envMapSize` snaps to a power of two and stays ≥4; `reflectionStyle` edit stages
  the reflection constants; `[lock]` only on overridden fields; `vehPBRLayers` never exceeds 255.
- **Hardening:** `vehPBRLayers` is a bitmask — step 5 skips bit combinations (parity gap 15); [S] step 1
  plus ch68 acceleration. `envMapSize` stepping by 128 can miss 4/8 edge values — rely on the onEdit snap.

---

## Chapter 54 — Section — Vegetation

- **Section:** id `Vegetation` · label `Vegetation` · category `Water & World` (slot 22) · no master switch ·
  generic pane.
- **Inventory (12):** BOOL 9 (incl. `grassAddAmbient` ×2, `grassBackfaceCull` ×2, `grassFixPlacement` ×2) ·
  INT 1 (`zwriteThresholdGrass` 0..255) · ENUM 1 (`treeFx`) · NONE 1 (`grassIntensityVar`) ⇒ 11 editable /
  1 read-only.
- **Groups:** Grass (3) · Vegetation features (2) · Grass intensity variance (1) · Grass shading (6).
- **Pages (2):** P1 = grassAddAmbient, grassBackfaceCull, grassFixPlacement, treeWind, treeFx,
  grassIntensityVar, grassAddAmbient (2nd), grassBackfaceCull (2nd), grassFixPlacement (2nd), dualPassGrass
  + `More >` + `Back`; P2 = ps2ModulateGrass, zwriteThresholdGrass (2) + `Back`.
- **Stepper/format:** `treeFx` ENUM `Off (0), PC (1), PC+ (2), Console (3)`; `zwriteThresholdGrass` 0..255
  step 5 (auto — [S] step 1); booleans ON/OFF; `grassIntensityVar` `[RO]`.
- **Gates/dimming:** none. Restart flag: `treeWind` (`menu_rows.cpp:276`).
- **onEdit shims:** `treeFx`→`treeFxRowEdit`. **Persistence:** `treeWind` restart-only.
- **Footer:** `treeWind` note (hook 0x534E90); `treeFx` consumer note; `grassIntensityVar` "STAGED - no live
  variable yet…".
- **Acceptance:** P1 shows the 3 duplicated grass toggles twice in registry order (rows 0..2 and 6..8);
  `treeWind` flagged restart in footer; `grassIntensityVar` never editable.
- **Hardening / gap:** duplicates are intentional mirrors (parity §1.2 "duplicate keys across sections") —
  do not dedupe inside a section page; [S] consider deduping only if ch62 shows confusing changed counts.

---

## Chapter 55 — Section — Lighting

- **Section:** id `Lighting` · label `Lighting` · category `Lighting & Shadows` (slot 23) · no master switch ·
  pane `DrawLightingPane` (`menu_sections.cpp:261-280`) — custom header + Forward+ stats text.
- **Inventory (2):** BOOL 1 (`forwardPlusEnable`) · INT 1 (`forwardPlusDebug` 0..2) ⇒ all editable.
- **Pages (1):** P1 `Lighting` = forwardPlusEnable, forwardPlusDebug (2) + `Back` (slot 2, Y=160).
- **Stepper/format:** `forwardPlusDebug` 0..2 step 1; labels per note "0 = off, 1 = tile overlay,
  2 = tiles + legend".
- **Gates/dimming:** `RG_FP_DEBUG` on `forwardPlusDebug` while `forwardPlusEnable=0` ("Forward+ is off…
  the debug overlay is a no-op.").
- **onEdit shims:** none.
- **Footer:** `forwardPlusDebug` note; `ForwardPlus_StatsText` output is surfaced on the Diagnostics page
  (ch65) [S] — the 12-slot page shows the 2 registry rows only.
- **Acceptance:** 2 rows + Back; `forwardPlusDebug` cycles 0→1→2→0; dims when Forward+ is off.
- **Hardening:** the custom ImGui pane's lamp-path placeholder (`menu_sections.cpp:275-277`) is not
  replicated natively ("probe counters not exported yet").

---

## Chapter 56 — Section — Lighting & Sky

- **Section:** id `Lighting & Sky` · label `Lighting & Sky` · category `Lighting & Shadows` (slot 24) · no
  master switch · generic pane.
- **Inventory (13):** BOOL 3 (`ambientClampEnable`, `transparencyEnable`, `altTimecycEnable`) · FLOAT 8
  (`ambientMult`, `ambientFloor`, `pbrAmbientFloor`, `pbrIblAmbientWeight`, sun ×4) · ENUM 2
  (`lightningIlluminatesWorld`, `coronaZtest`) ⇒ all editable.
- **Groups:** Lighting & ambient (6) · Sun & lens (4) · Weather & timecycle (3).
- **Pages (2):** P1 = ambientMult, ambientFloor, ambientClampEnable, transparencyEnable, pbrAmbientFloor,
  pbrIblAmbientWeight, sunCoronaIntensity, sunCoreIntensity, sunStreakIntensity, sunStreakSize + `More >` +
  `Back`; P2 = lightningIlluminatesWorld, coronaZtest, altTimecycEnable (3) + `Back`.
- **Stepper/format:** `ambientMult` 0..2 step 0.05; `ambientFloor` 0..0.2 step 0.01; `pbrAmbientFloor`
  0..1 step 0.01; `pbrIblAmbientWeight` 0..2 step 0.05; sun ×4 0..2 step 0.05; `lightningIlluminatesWorld`
  ENUM `Sky only, Sky and objects`; `coronaZtest` ENUM base −1 `- (leave alone), PS2 (disable z-test),
  PC (force z-test)`.
- **Gates/dimming:** none on rows (`RowGatesFor` has no gate for these keys).
- **onEdit shims:** none.
- **Footer:** sun intensity notes ("documented range 0.0-2.0, default …"); `coronaZtest` note (no code patch
  written; SilentPatchSA owns the bytes); `altTimecycEnable` note.
- **Acceptance:** 2 pages; `ambientFloor` saturates at 0.2; `coronaZtest` cycles 3 values incl base −1;
  sun rows mirror the General section values.
- **Hardening:** duplicate keys exist in General (`sunCoronaIntensity` etc.) — single field, both rows
  show the same value when re-entered.

---

## Chapter 57 — Section — Peds

- **Section:** id `Peds` · label `Peds` · category `Vehicle & Peds` (slot 25) · no master switch · generic
  pane.
- **Inventory (5):** BOOL 4 (`pedOpaqueContract`, `pedAlphaTestEnable`, `pedTexResync`, `ragdollEnable`) ·
  ENUM 1 (`pedCullMode`) ⇒ all editable.
- **Groups:** Ped render-state contracts (4) · Ped features (1).
- **Pages (1):** P1 `Peds` = pedOpaqueContract, pedAlphaTestEnable, pedCullMode, pedTexResync, ragdollEnable
  (5) + `Back`.
- **Stepper/format:** `pedCullMode` ENUM base −1, 5 names `Default (leave game), 0 (same as Default),
  CULLNONE, CULLBACK, CULLFRONT`; booleans ON/OFF.
- **Gates/dimming:** none.
- **onEdit shims:** none.
- **Footer:** `pedCullMode` note (forces CULLMODE through all three layers…); `ragdollEnable` physics note.
- **Acceptance:** 5 rows + Back; `pedCullMode` wraps through 5 labels incl the `Default (leave game)` entry.
- **Hardening:** base −1 enum arithmetic (idx = v − base) must handle −1 correctly (`menu_native.cpp:578-582`).

---

## Chapter 58 — Section — Shadows

- **Section:** id `Shadows` · label `Shadows` · category `Lighting & Shadows` (slot 26) · no master switch ·
  generic pane (desc points at `docs/reports/shadow-receipts-runbook.md`).
- **Inventory (17):** BOOL 3 (`shadowStencilVolumes`, `shadowDecalPass`, `shadowContractEnable`) · INT 4
  (`fixShadows`, `fixShadowDecalBias`, `fixShadowNearPlane`, `shadowDarkness`) · ENUM 8 (`shadowMode`,
  `pedShadows`, `stencilShadows`, `shadowFilterQuality`, `shadowBlendMode`, `shadowPed`, `shadowVehicle`,
  `shadowStatic`) · NONE 2 (`shadowStateProbe`, `interiorShadowBracket`) ⇒ 15 editable / 2 read-only.
- **Pages (2):** P1 = shadowMode, pedShadows, stencilShadows, shadowFilterQuality, fixShadows,
  fixShadowDecalBias, fixShadowNearPlane, shadowDarkness, shadowBlendMode, shadowStencilVolumes + `More >` +
  `Back`; P2 = shadowDecalPass, shadowPed, shadowVehicle, shadowStatic, shadowContractEnable, shadowStateProbe,
  interiorShadowBracket (7) + `Back`.
- **Stepper/format:** `shadowMode` base 0 `Off (0), Legacy (1), Contract (2), Map (3)`; `pedShadows` /
  `stencilShadows` base −1 `Default (key absent), 0 / PS2, 1 / PC`; `shadowFilterQuality` base 0 3 names;
  `shadowBlendMode` base 0 3 names; `shadowPed/Vehicle/Static` base −1 `Follow (default -1), Force off (0),
  Force on (1)`; `fixShadows` 0..1 step 1; `fixShadowDecalBias` −1..2 step 1; `fixShadowNearPlane` −1..1
  step 1; `shadowDarkness` 0..100 step 1.
- **Restart flags:** `fixShadows`, `fixShadowDecalBias`, `fixShadowNearPlane` (RESTART badge).
- **Gates/dimming:** `RG_SHADOW_OFF` (9 keys, `menu_settings.cpp:129-135`) while `shadowMode=0` — text "Shadow
  mode is Off (shadowMode=0): this shadow setting is stored but not applied…". `pedShadows`/`stencilShadows`
  and the 3 startup ints are **not** in that list.
- **onEdit shims:** none.
- **Footer:** mode notes ([Shadows] surface inert), `fixShadows` startup master note, diagnostics notes
  (`shadowStateProbe`, `interiorShadowBracket`).
- **Acceptance:** `shadowMode=Off` dims exactly the 9 gated rows (not `pedShadows`/`stencilShadows`);
  startup ints show RESTART; the 2 NONE rows show `[RO]`.
- **Hardening:** most `[Shadows]` surface rows are documented inert (`menu_settings.cpp:529-583` notes) —
  footer must carry that wording so the user is not misled; no native gate beyond `RG_SHADOW_OFF`.

---

## Chapter 59 — Section — Advanced

- **Section:** id `Advanced` · label `Advanced` · category `Advanced` (slot 27) · no master switch · pane
  `DrawAdvancedPane` (`menu_sections.cpp:282-305`: Shields header, Advanced rows, noise tile readout +
  Regenerate button, INI Keys, All Settings).
- **Inventory (32):** BOOL 13 · BOOL8 2 (`debugOverlay`, `cloudRenderFix`) · INT 6 (`zwriteThreshold`,
  `zwriteThresholdGrass`, `zwriteThresholdPed`, `diagLevel`, `keySwitch`, `keyReload`) · FLOAT 1
  (`normalMapIntensity`) · NOISEQ 1 (`NoiseQuality`) · STATIC 4 (`privateHooks`, `forceWindShader`,
  `transparentLockon`, `explicitBuildingPipe`) · STATICB 3 (`disableClouds`, `disableGamma`, `fixPcCarLight`)
  · NONE 1 (`ps2grassFiles`) · INIINT 1 (`forwardPlusFallback`) ⇒ 23 editable (incl. NOISEQ) / 9 read-only.
- **Groups:** Dual-pass detail (8) · PS2 modulate detail (2) · Normal mapping detail (1) · Debug switches
  (3) · Profiler switches (2) · Utility noise texture (1) · Hotkeys (2) · Startup-only keys (restart
  required) (7) · Read by readIniFile but absent from skygfx.ini (1: `ps2grassFiles`) · Backported (ours-only)
  (5).
- **Pages (4):** P1 = dualPassDefault, dualPassBuilding, dualPassVehicle, dualPassPed, dualPassGrass,
  zwriteThreshold, zwriteThresholdGrass, zwriteThresholdPed, ps2ModulateBuilding, ps2ModulateGrass + `More >`
  + `Back`; P2 = normalMapIntensity, postfxDumpDebug, diagLevel, debugOverlay, profilerEnable,
  profilerGpuTimers, NoiseQuality, keySwitch, keyReload, disableClouds + `More >` + `Back`; P3 = disableGamma,
  fixPcCarLight, privateHooks, forceWindShader, transparentLockon, explicitBuildingPipe, forwardPlusFallback,
  ps2grassFiles, ambientNightClamp, legacyCompat + `More >` + `Back`; P4 = cloudRenderFix, stochasticTexturing
  (2) + `Back`.
- **Stepper/format:** alpha thresholds 0..255 step 5 (auto; [S] step 1); `normalMapIntensity` 0..2 step 0.05;
  `diagLevel` 0..2 step 1; `keySwitch`/`keyReload` 0..512 step 5 today — **[S] hex policy in ch68**: display
  `0x%X`, step 1, INI already written hex (`menu_sections.cpp:639-643`); `NoiseQuality` cycles 4 labels
  `32 px, 128 px, 512 px, 1024 px` through `menuGet/SetNoiseQuality`; booleans ON/OFF.
- **Restart flags (8 RO rows):** `disableClouds`, `disableGamma`, `fixPcCarLight`, `privateHooks`,
  `forceWindShader`, `transparentLockon`, `explicitBuildingPipe`, `forwardPlusFallback`.
- **Gates/dimming:** `normalMapIntensity` `RG_NORMMAP_PLG | RG_NORMMAP_ON`; read-only rows grey.
- **onEdit shims:** `diagLevel`→`diagLevelRowEdit`; `profilerEnable`→`profilerEnableRowEdit`;
  `profilerGpuTimers`→`profilerGpuRowEdit`; `NoiseQuality` special path (no `ptr`, no `onEdit`).
- **Footer:** long notes for startup keys, `NoiseQuality` tile mapping, `forwardPlusFallback` "Read ONCE at
  startup…", `ps2grassFiles` "PARSER DISABLED…". Noise tile regen stays in the overlay (no slot on P2) [S];
  the Diagnostics page (ch65) shows the tile readout.
- **Acceptance:** 4 pages; the 9 read-only rows never open the editor on Accept; `profilerEnable` toggles
  live; `NoiseQuality` changes the label readout only after `menuSetNoiseQuality`; `keySwitch` accepts 0..512
  and persists as `0x…`.
- **Hardening:** RK_NOISEQ has no `ptr` — bridge `RowGetInt` must branch to `menuGetNoiseQuality`; after
  `NoiseQuality` change the tile is not regenerated natively (parity gap 11) — footer should say "applies on
  next reload/F11".

---

## Chapter 60 — Shields tab — native section design

- **Problem [V]:** `tab="Shields"` has 7 rows (`menu_settings.cpp:436-464`: `spriteStateShield`,
  `coronaBlendShield`, `spriteFlushShield`, `effectsAlphaBlock`, `camRasterRepair`, `moonMaskAlpha`,
  `skidmarkAlphaFix`; all `rWn` RK_BOOL with notes); there is no `MenuSection` id `"Shields"`; ImGui reaches
  them only through `DrawAdvancedPane` (`menu_sections.cpp:286-287` `DrawRowsFrom(rows, "Shields", …)`);
  native sections filter `row.tab == section.id` so the 7 rows are unreachable (parity gap 9; 356/363 → this
  closes the last 7 → 363/363 by parity count, 361/361 by source re-count).
- **Design [S]:** add a **native-only virtual section** — do **not** append to `s_menuSections[]`
  (`menu_sections.cpp:75-171`), which would change `kSectionCount`/the ImGui sidebar and the Reset-section
  modal's section list (`debugmenu_ui.cpp:1195` reads `s_menuSections[s_activeSection]`).
- **Bridge shape [S]:** `NativeBridge_SectionCount()` returns `kSectionCount + 1` (29); index 28 returns id
  `"Shields"`, label `"Shields"`, and a native-only desc; all other indices unchanged. Row filtering stays
  `row.tab == "Shields"` → 7 rows, no new row code.
- **Tree placement [S]:** 8th ROOT category `Shields` with `kCat_Shields[] = { 28 }`; ROOT items become
  8 categories + `Save INI` + `Open overlay (full)` + `Back` = 11 items (slot 10 = Back, Y=400).
  Alternative (category `Advanced` = {27, 28}) rejected: it changes the ROOT row count less but nests a
  second header-less section under a category that is already one section.
- **Native page (1):** P1 `Shields` = spriteStateShield, coronaBlendShield, spriteFlushShield,
  effectsAlphaBlock, camRasterRepair, moonMaskAlpha, skidmarkAlphaFix (7) + `Back` (slot 7, Y=310).
- **Stepper/format:** all BOOL ON/OFF; no gates; no onEdit; auto-persist via `PersistConfigAndExtras`
  (Config fields, so `saveConfigTo` covers them; `spriteStateShield` is also range-clamped 0..1 in
  `ClampMenuRanges` `menu_sections.cpp:450-457`).
- **Footer:** each row's note ("Gates the per-draw ALPHAFUNC/ALPHAREF/…", "Gates effectsForceAlphaBlock…",
  etc.); desc line: "Render-state bisect levers".
- **Reset-section:** works with the virtual section because the ImGui modal matches `r.tab == sec.id`; the
  native confirm (ch66) uses the same `tab == "Shields"` filter.
- **Acceptance:** ROOT row `Shields` → 7 rows; toggling `spriteStateShield` writes `spriteStateShield=`;
  ImGui sidebar still shows 28 sections and `Advanced → Shields & State integrity` still lists the 7 rows
  (no duplicate registry rows created).
- **Hardening:** keep the virtual section index as a named constant (`kVirtualShieldsSection = 28`);
  `kCat_*` arrays stay `unsigned char`; native desc must not be passed to `DrawSectionPane` (ImGui only).

---

## Chapter 61 — Presets page (native preset browser)

- **Data [V]:** 17 presets — `III PS2, III Xbox, III PC, VC PS2, VC Xbox, VC PC, SA PS2, SA Xbox, SA PC,
  LCS PS2, VCS PS2, IV Xbox 360, IV PC, Best PC (Default), skygfxplusultramaxdeluxe, Vanilla, Vanilla+QoL`
  (`presets_table.cpp:4-22`, `NUM_PRESETS = 17`); `ApplyPreset` (`presets.cpp:20-82`); `ApplyVanillaBaseline`
  for the two Vanilla entries; `PresetDivergentField` (`presets.cpp:90+`) flips saved `gamePreset` to
  `CUSTOM` when a live edit diverges. ImGui entry points: Style combo + PS2/Xbox/PC/IV/Modern + Reload INI
  (`debugmenu_ui.cpp:932-980`); native currently has none (parity gap 1).
- **Access [S]:** ROOT row `Presets` (slot 8 per the ch31 ROOT layout; `PT_PRESETS` page, title `Presets`).
- **Page model [S]:** P0 status row `Game preset` (RO, IK_INFO): value = `presetNames[config->preset]`, or
  `Custom` when `preset < 0 || preset >= NUM_PRESETS` or `PresetDivergentField(config) != NULL`. P1 title
  `Presets` = status + 9 presets (III PS2 … SA PC) + `More >` + `Back`; P2 title `Presets` = LCS PS2 …
  Vanilla+QoL (8) + `Back`.
- **Apply flow [S]:** Accept on a preset row opens a confirm page (ch66) titled `Confirm`: row 0
  `Apply <name>` → `ApplyPreset(config, idx); resetValues(); derivePipelineFromPipes(config); PersistConfigAndExtras();`
  then pop to Presets; row 1 `Cancel`. Log `[NativeMenu] set preset=…` + the built-in `[Preset] applied=…`
  receipt (`presets.cpp:79-81`). No restart required: `ApplyPreset` writes only live fields
  (`presets.cpp:46-74`) — footer states that; `qualityPreset` (restart, RO) lives on Main and is untouched.
- **Details pane via helper footer [S]:** selected preset row's footer = `building=<name> vehicle=<name>
  filter=<name> grade=<0/1> ssao=<0/1> trails=<0/1>` derived from `presetConfigs[idx]` column names with
  sentinel columns (`-1`) shown as `(keep)`. Requires a bridge accessor over `presetConfigs[]` (not exported
  today — gap in `menu_native.h:23-47`).
- **Preset-owned INI note [S]:** P0 status footer: "Presets own the keys they list; a manual edit moves
  gamePreset to Custom on save (PresetDivergentField)." Mirrors `DrawEffectiveSummary` wording
  (`menu_sections.cpp:587-589`).
- **'Custom' handling [S]:** `Best PC (Default)` and `skygfxplusultramaxdeluxe` are ordinary rows; `Custom`
  is **not** a selectable row — it only appears as the P0 status value. Selecting a preset always clears
  Custom.
- **Acceptance:** ROOT shows `Presets`; 2 pages; applying `SA PS2` logs the receipt, sets `gamePreset=6` on
  save, and returning to Main shows `gamePreset (index)` updated; editing any preset-owned row later makes
  P0 read `Custom` after save.
- **Hardening:** preset index bounds-checked before `ApplyPreset`; confirm page re-validates the index from
  `NativeBridge_RowKey`-style identity (store index + name, compare name at accept); apply is SEH-fenced;
  do not apply on Left/Right.

---

## Chapter 62 — Search / Changed-only page (native UX decision)

- **Data [V]:** `RowIsChanged` (exact ints/bools/enums; float epsilon 1e-4; rows without `kKeyDefaults`
  always "changed") and `RowMatches` (`menu_rows.cpp:582-634`; `s_filterChanged`); ImGui search + Changed
  checkbox `debugmenu_ui.cpp:1073-1090`; native has none (parity gap 3).
- **Decision [S]:** no text search natively (page model has no `IK_INPUT` kind — parity gap 14); ship a
  **Changed page** reached from ROOT row `Changed (N)` (slot 9 per ch31; `PT_CHANGED`, title `Changed (N)`).
  N is recomputed on every ROOT build; `(0)` keeps the row enabled and opens the empty-state page.
- **Listing [S]:** source = `GetSettingRows()` in registry order, deduped by key using `GetCoverageRows`
  identity (keeps first occurrence; same rule as `DrawReferenceTab` `menu_sections.cpp:26-41`), filtered by
  `RowIsChanged`; exclude menu-local rows with no parser default (`vanillaMode`, `reflectionStyle`,
  `ivGradePreset`, `waterPreset`, `radiosityType` — they have no `kKeyDefaults` entry so `RowIsChanged`
  returns true; exclude by key list [S]).
- **Pages:** title `Changed (N)`; N changed rows → same 10/11 rule; empty state: one RO info row
  `All settings are at their parser defaults` + `Back`.
- **Row display:** label = row label; value = current formatted value; footer = `section › key  default X`
  ([S] uses `RowSection`/`RowDefaultStr` — bridge accessors needed). Accept on a row edits as usual
  (same `ApplySettingEdit`); RO rows keep `[RO]` + overlay-on-accept. Editing a changed row to its default
  removes it on the next rebuild — [S] rebuild only on page pop, not mid-page, to keep cursor stable.
- **Reset-all confirm:** last content row on the final page = `Reset all N to defaults…` nav row → confirm
  page (ch66) listing `Reset N row(s)` / `Cancel`; applies `ResetRowToDefault` over the same filtered list
  and logs `[NativeMenu] reset changed N rows`.
- **Optional filter presets [S]:** a leading RO status row `Filter` cycling with Left/Right:
  `Changed only` → `All rows` (drops the changed filter, shows the whole deduped registry — effectively the
  INI Keys list with editing) → back; default `Changed only`; state is session-only.
- **Acceptance:** after changing 3 settings the ROOT row reads `Changed (3)`; page lists exactly those 3;
  Reset-all restores Default and drops them; N=0 shows the empty info row.
- **Hardening:** N computed on page build, not per frame; dedupe vector bounded; no allocations inside the
  draw hook (build list into a bounded static array of row indices, cap 512 with truncation receipt).

---

## Chapter 63 — Info pages — INI Keys reference

- **Data [V]:** every registry row, deduped by key, greyed included (`DrawReferenceTab`,
  `menu_sections.cpp:16-55`; `DrawReferencePane` `774-779`); INI section = `RowSection(r)` → `"SkyGfx"`
  except `NoiseQuality` → `"General"` (`menu_settings.cpp:2253-2257`); default = `RowDefaultStr`
  (`1794-1809`, from `kKeyDefaults`); current = `RowValueStr` (`2259+`). 318 unique keys (parity §5).
- **Native shape [S]:** RO page titled `INI Keys`; rows are synthetic IK_SETTING-like entries pointing at the
  deduped registry rows (reuse `IK_SETTING` + a `readOnlyView` flag so `FormatRowValue` works), label = key,
  value = current value + ` [RO]`; Accept opens the overlay as today (RO rule) or is a no-op [S: no-op, since
  the overlay is reachable from ROOT/Diagnostics; choose no-op to keep the page calm].
- **Pages:** 32 pages at the 10/11 rule (31 × 10 + final 8; `More >` on pages 1..31) — title `INI Keys`
  on every page; footer = `[<SkyGfx|General>] <key>  default <d>  range <lo>..<hi>`.
- **Format:** default via `RowDefaultStr` (`%g` for floats, ints exact; `n/a` when no default);
  enum default shown as the numeric default (matches `RowDefaultStr` [V]).
- **Footer/empty:** if `kKeyDefaults` lacks a key, footer shows `no parser default`.
- **Acceptance:** first row `pipeline` → value = current pipeline name + ` [RO]`, footer `[SkyGfx] pipeline
  default 0`; `NoiseQuality` footer shows `[General]`; 32 pages, last page 8 rows + Back; no row editable.
- **Hardening:** rebuild list only on open/registry change (318 entries × 10/11 rule is cheap but keep it
  timing-safe: build indices in `BuildCurrentPageItems`, SEH-fenced); avoid per-frame `std::string`
  (`DrawReferenceTab` uses `std::vector<std::string>` — native must not copy that pattern inside hooks).

---

## Chapter 64 — Info pages — All Settings coverage + Effective summary

- **Data [V]:** `GetCoverageRows` (deduped, retabbed `"All Settings"`, grouped by `CoverageGroupIndex`,
  `menu_settings.cpp:2208-2240`); `DrawAllSettingsTab` coverage header lines `menu_sections.cpp:732-760`;
  `DrawEffectiveSummary` `571-598` (pipeline/building/vehicle/filter/water; PBR→Modern note; stored preset
  note; colour-filter pass / pipe chain / grade; `pipelineOverride` note). Counts in the coverage comment:
  Config fields 436, live 235 (`menu_settings.cpp:1578-1590`); registry 363 rows / 318 unique keys /
  40 duplicated keys / 85 rows (parity §5); editable 329/363 = 90.6% overall, 329/356 = 92.4% of reachable
  (before ch60).
- **Native pages [S]:**
  - `All Settings` (RO) — P1: `Rows` = 361 (source re-count; parity says 363 — gap), `Unique keys` = 318,
    `Editable` = `329 (90.6%)` (headline figure [V] parity), `Read-only` = 27, `Duplicates` = 40 keys,
    `Subsystem groups` = N (counted like `DrawAllSettingsTab`), `Shields rows` = 7, `Unreachable` = 0 (after
    ch60); then `More >`; P2.. = the deduped coverage rows as RO key/value pairs (same 10/11 rule, 32 pages).
  - `Effective` (RO) — P1: `Pipeline`, `Building pipe`, `Vehicle pipe`, `Filter` (effective; `Modern` under
    PBR), `Water style`, `Colour filter pass` (on/bypass), `Pipe chain` (on/off), `Reflection` (on/off),
    `IV grade`, `Stored preset` (`name (idx)` or `Custom`), `pipelineOverride` (`-1` or value) = 11 rows +
    `Back` (title `Effective`).
- **Format:** values from `PipeName/BuildName/VehName/FilterName/WaterName/PresetName` equivalents
  (`menu_sections.cpp:535-569`); no editable rows; footer carries the long explanations ("PBR forces Modern…",
  "Presets are applied at load / by the Style combo; they do not continuously override…",
  "pipelineOverride=N is active…").
- **Acceptance:** `All Settings` P1 shows the counts; `Filter` row reads `Modern` when pipeline=PBR and the
  stored `colorFilter` differs while the footer explains the override; `Stored preset` shows `Custom (11)`
  for `best pc` after divergence; no row accepts an edit.
- **Hardening:** counts recomputed on page build (registry may rebuild on config switch); do not call
  `GetCoverageRows()` every frame (it allocates on rebuild only — safe, but read from a cached pointer
  validated by size/config, as the function itself does).

---

## Chapter 65 — Diagnostics page (read-only live readouts)

- **Data [V]:** `DrawLiveDiagnostics` (`menu_sections.cpp:661-730`): subsystem state (`pipeline`,
  `buildingPipe`, `vehiclePipe`, `colorFilter` + effective, `colorFilterEnable`), `modeManager`, grade,
  preset, configs, state bits (`texAlphaClassify`, `stateBaselineEnable`, `defaultCbShaderHygiene`, cloud
  six-pack), `coronaZtest`/`sunGlare`/`neoDrops` capability, pipe chain, normal map, normal buffer/velocity,
  water, forwardPlus (`g_fpNumLights`, `g_fpGpuLightCount`), `ForwardPlus_StatsText` line, profiler globals,
  `INI:` path, `d3d9device`/`g_iblTex`/`g_intzSurf`, frame stats via `PfFrameInfo` (ms/min/avg/max, draws,
  verts, tris, psBinds, vsBinds), `PfNotesSnapshot`; noise tile readout `g_CurrentNoiseSize` /
  `g_pUtilityNoise` (`menu_sections.cpp:292-293`).
- **Native shape [S]:** RO page `Diagnostics` built from synthetic IK_INFO rows (label → value), one metric
  per row; pages: P1 `Forward+` (forwardPlus enable/debug/fallback INI, lights, gpu lights, stats line
  split into up to 4 short rows), P2 `Frame` (ms, min, avg, max, draws, verts, tris, psBinds, vsBinds,
  profiler notes head), P3 `State` (pipeline/building/vehicle/filter/effective, mode, grade, preset,
  configs, state bits, corona/sunGlare/neo, pipeChain, normalMap, normalBuffer, water, INI path, pointers),
  P4 `Tools` = `Noise tile: 512x512 (resident)`, `Regenerate noise now` (action → `GenerateUtilityTexture`
  like `menu_sections.cpp:295-298`), `Open overlay (full)` (relocated ROOT item), `Back`.
- **Refresh cadence [S]:** values re-read every frame (cheap getters) but text formatting throttled to
  250 ms for frame counters and 1000 ms for the Forward+ stats string; rebuild page structure never (fixed
  rows); no dynamic allocation; store previous frame's formatted strings in a static buffer to avoid
  flicker. Forward+ stats readout hidden (row value `(forward+ off)`) while `forwardPlusEnable=0`, matching
  the ImGui pane's conditional (`menu_sections.cpp:268-274`).
- **Footer:** `PfNotes` tooltip text ("PfNote ring from src/render/profiler.cpp…"); pointer rows note
  "read-only snapshot".
- **Acceptance:** opening Diagnostics never changes any Config value; frame ms changes over time without
  cursor jumps; `Regenerate noise now` shows a receipt log line (`menu_sections.cpp:295-298` path) and the
  tile row updates; `Open overlay (full)` still opens the overlay.
- **Hardening:** all pointer formatting `%p`; SEH-fence `ForwardPlus_StatsText`, `PfFrameInfo`,
  `PfNotesSnapshot`; `PfFrameInfo` cost measured (throttle guards against per-frame spam); never call these
  from the input hook.

---

## Chapter 66 — Confirmation & unlock flows

- **Section reset confirm [V reference]:** ImGui modal `ResetSectionConfirm` (`debugmenu_ui.cpp:1185-1254`)
  counts rows where `!RowIsGrey && ptr/default exist && RowIsChanged` and resets via `ResetRowToDefault`,
  logging `reset section <label>: N row(s) -> parser defaults`. **Native [S]:** confirm page type
  `PT_CONFIRM` with `PT_CONFIRM_RESET_SECTION`: title `Confirm`; row 0 `Reset N changed row(s) in
  "<label>"` → loop `ResetRowToDefault` over the collected `p.section` rows (same filter), log
  `[NativeMenu] reset section=<label> rows=N`, pop back to the section page (rebuild); row 1 `Cancel` →
  pop. Reached from a `Reset section…` nav row appended to the last page of every section page when space
  allows; for full pages, make it the target of `Back`? No — [S] place `Reset section…` as the last content
  row of the **first** page's footer? Decision: add it behind the section's first page `More >` chain end
  is wrong; simplest: bind Accept-with-Right on the section title? No input on titles. **Chosen [S]:**
  append a synthetic nav row `Reset section…` after the last registry row on the section's final page; if
  that page has 11 rows already, the last row spills to a new 11-row page containing the remaining row(s) +
  `Reset section…` + `Back`. This keeps 12 slots and gives every section a reset entry.
- **Apply-preset confirm [S]:** `PT_CONFIRM_PRESET`: row 0 `Apply <name>` (calls
  `ApplyPreset(resetValues, derive, persist)`), row 1 `Cancel`. Preset index+name captured at push and
  re-checked at accept (`ch61`).
- **Reset-all (Changed page) confirm [S]:** `PT_CONFIRM_RESET_CHANGED`: `Reset N row(s) to defaults` /
  `Cancel`; logs `[NativeMenu] reset changed rows=N`.
- **Override/unlock flows [V]:** water profile lock (`[lock]` when `waterOverrides.IsOverridden(f)`,
  click clears — `menu_rows.cpp:332-357`; clearing helper not exported yet) and reflection lock
  (`[lock]` when `ReflectionFieldOverridden(f)`, click calls `ReflectionFieldReset(f)` — `menu_rows.cpp:364-392`,
  `ReflectionFieldOverridden/Reset` in `menu_presets.cpp:412-436`). **Native [S]:** on a row that carries
  `waterField`/`reflField` and is overridden, Accept (not L/R) opens a mini confirm: `Reset <label> to
  profile constant` → `ReflectionFieldReset(f)` / clear water override bit + `FinishRowEdit` + persist / or
  `Cancel`. The PBR hard override of `colorFilter` is **not** unlockable: Accept on that row shows footer
  "PBR forces the colour filter to Modern every frame" with no action.
- **RO/restart gate:** restart rows (ch31 list) are grey; Accept opens the overlay (existing) and the
  footer adds `RESTART required` — no unlock path [S].
- **Acceptance:** resetting SSAO after changing 3 rows resets exactly 3 and re-reads all values; cancel
  leaves the INI untouched; water/reflection lock rows are only offered when the override predicate is
  true; receipts appear in `skygfx_dbg.log`.
- **Hardening:** collect targets into a bounded pointer/index array before writing (no mutation while
  iterating the registry); SEH fence around each `ResetRowToDefault`; persist once after the batch.

---

## Chapter 67 — Helper footer text catalogue

- **Sources [V]:** `r.note` strings (4th/10th macro args, `menu_settings.cpp:271-1505`); `RowInactiveReason`
  texts (`menu_settings.cpp:1841-1916`, one per gate); `RowHardOverride` reason (`1816-1832`);
  `RowWarnReason` (always NULL today, `1922-1927`); vanilla action-driven helper keys — action 2→`FEH_BPO`,
  action 5→`FEH_JMP`, default→`FET_MIG` (`MenuManager.cpp:978-1001`, art-direction §3); `DisplayHelperText`
  style: FONT_MENU 0.4/0.6, RIGHT, edge 0, white, x=`StretchX(610)`, `y=H−StretchY(10)`, `PrintStringFromBottom`
  with alpha fade 300 → −2 per >10 ms tick → reset <1 (art-direction §3/§5; conventions §2).
- **Priority order [S] (first non-empty wins):** (1) hard override reason; (2) inactive reason (gate);
  (3) `RowWarnReason` (reserved hook); (4) row `note` first sentence/line (fit to one footer line); (5) for
  RO rows: the grey reason = the row's own note (catalogue below); (6) default action text via
  `DisplayHelperText` (`FEH_JMP` on nav rows, `FEH_BPO` on Back, `FET_MIG` on setting rows).
- **Rendering [S]:** for (1)–(4) draw our own footer string in the vanilla helper style at the vanilla
  position with a mirrored alpha state (300 start on selection change, −2 per >10 ms, reset below 1; never
  fade the active row's text while it is selected — reselect resets to 300); call `DisplayHelperText(self,
  NULL)` only when falling through to (6) so vanilla picks its key. No second line: text must be truncated
  with a trailing `...` to fit from x≈300 to x=610 at scale 0.4/0.6 (measure with `GetStringWidth` once per
  selection [S]).
- **Grey/RO reason catalogue:** GTA IV dead/reserved (`ivGradeMaskSaturation/Curves` "Reserved: …",
  `ivSaturation/ivCurves` "[dead] postfx.cpp does not read…", `ivWater/ivShadows/ivPeds/ivWeather`
  "[dead] … no consumer"); SSAO `ssaoKernelSize` "Not wired to the shader…", `ssaoSampleCount` "Fixed at 16
  samples in the shader…"; Radiosity `rageRadiosity` RAGE-SS description; Vegetation `grassIntensityVar`
  "STAGED - no live variable yet…"; Shadows `shadowStateProbe` / `interiorShadowBracket`; General
  `qolVanillaProfile` / `hudSpriteFix`; Main `qualityPreset` "LOAD-TIME ONLY…" and `gamePreset`; Advanced
  startup keys (`privateHooks`, `forceWindShader`, `explicitBuildingPipe`, `forwardPlusFallback` "Read ONCE
  at startup…", `ps2grassFiles` "PARSER DISABLED…").
- **Inactive reason catalogue:** the 24 strings at `menu_settings.cpp:1852-1914` verbatim (PBR/dim/off
  phrasing). Do not paraphrase — the footer is the only place they appear natively (parity gap 7/21).
- **Footer must not collide:** last row is always centred `Back` at Y≤430; footer band is y>427, x>520
  (art-direction §6) — our custom footer uses the same right-aligned origin, so no extra guard is needed
  beyond not drawing a right-column value on the Back row.
- **Acceptance:** selecting a gated row shows the exact `RowInactiveReason` string; selecting `gamePreset`
  shows the LOAD-TIME text in non-faded white then fades per vanilla; selecting `Back` shows `FEH_BPO`;
  selecting a `More >` row shows `FEH_JMP`.
- **Hardening:** footer buffer 160 chars, bounded copy; no allocation; re-evaluate priority every draw from
  the live row so gate changes appear immediately.

---

## Chapter 68 — Input polish catalogue

- **L/R routing [V]:** L/R on setting rows = edit (`ApplySettingEdit(dir)`); accept = toggle/enum advance
  for BOOL/BOOL8/MASK/ENUM/NOISEQ and overlay-open for INT/FLOAT/RO/NOISEQ? (NOISEQ accept advances +1,
  `menu_native.cpp:1039-1041`); L/R on nav rows swallowed (`1053`). Debounce 200 ms applies to L/R only
  (`kEditDebounceMs = 200`, `menu_native.cpp:85,1031-1036`; accept is not debounced — polish §1).
- **L/R source:** vanilla `CheckFrontEndLeftInput/Right` includes key, analog and D-pad edges (conventions
  §3); the hook receives `pressedLR` from `ProcessMenuOptions` (`menu_native.cpp:1002`). Held repeats are
  emitted by vanilla through the 200 ms slider gate; our debounce matches it.
- **Step tables [V]:** floats — key overrides `heightFogDensity 0.0005`, `godRaysExposure 0.001`,
  `ssaoDepthThreshold 0.001`, `tonemapBlackLift 0.005`; else range-based (≤0.1→0.001, ≤1→0.01, ≤5→0.05,
  ≤20→0.1, else 1.0) (`menu_native.cpp:496-536`). Ints — key overrides `envMapSize 128`,
  `reflectionMsaaLevel 2`, `fireFxMaxPuffs 16`, `trailsLimit 5`, `trailsIntensity 5`, `blurLeft/Top/Right/
  Bottom 10`, `heightFogStartHeight 5` (float row — inert); else range ≤200→1, >200→5 (`502-545`).
- **Planned table corrections [S]:** move `heightFogStartHeight` to the float table (5.0); add int overrides
  `zwriteThreshold* = 1`, `radiosityIntensity = 1`, `vehPBRLayers = 1`, `keySwitch/keyReload = 1`;
  add float tier for `waterSpecularPower` (1..1024 → 16), `skinSpecularPower` (0..100 → 5), `envPower`
  (1..128 → 4).
- **Acceleration [S]:** once a row has received ≥8 consecutive L/R edits within 2 s (no accept/nav in
  between), multiply the step by 4 (cap at 8×); reset on selection change or 500 ms idle. Vanilla has no
  acceleration (only the 200 ms repeat), so this is an explicit SkyGFX+ extension kept behind the same
  200 ms gate.
- **Hex hotkey policy [S]:** `keySwitch`/`keyReload` display `0x%X` (upper-case, `0` for unbound), step 1
  with acceleration ×16 in the fast tier; INI stays hex (`menu_sections.cpp:639-643`); footer:
  "scan code; 0 = unbound; INI is hex". No capture mode natively (would need raw-input UI) — overlay does
  editing if needed.
- **Discrete step contract:** ENUM wraps at both ends incl `Custom` (after sync hook, gap 8); BOOL/BOOL8/
  MASK flip on L, R or Accept; NOISEQ cycles 0..3; INT/FLOAT clamp at lo/hi and quantise floats with
  `floorf(nv/step + 0.5f)*step` (`menu_native.cpp:612-615`).
- **Sounds [V]:** ids START 0, SELECT 1, BACK 2, HIGHLIGHT 3, ERROR 4, NOISE_TEST 5 via
  `ReportFrontendAudioEvent 0x506EA0` (conventions §3); vanilla `UserInput` emits HIGHLIGHT on move,
  SELECT on accept, BACK on back, because our rows use types 12/11 and actions 5/2; no extra calls were
  added (polish §1). **Policy [S]:** do not add custom sound calls for edits (vanilla slider actions do not
  emit SELECT per step except on special screens — conventions §3).
- **Controller notes [S]:** analog stick edges behave like L/R; hold-repeat only through the 200 ms gate;
  no new button bindings; Accept on a confirm row follows the same accept path.
- **Acceptance:** one L/R press = one step (never two within 200 ms); accept toggles immediately regardless
  of the debounce timer; holding L across a 0..255 int advances in 5s worth of steps then accelerates;
  `keySwitch` shows `0x41`, not `65`.
- **Hardening:** `g_lastEditTick` reset on page change; ticks via `GetTickCount` wrap-safe subtraction
  (`now - last` unsigned); clamp and quantise before any write.

---

## Chapter 69 — Page staleness & rebuild triggers

- **Registry rebuild [V]:** `GetSettingRows()` rebuilds when the vector is empty or `rowsCfg != config`
  (config slot switch / `setConfig`), re-resolving all pointers (`menu_settings.cpp:1538-1545`); native
  pages store row **indices + key strings** and re-validate by key (`ResolvePageRow`,
  `menu_native.cpp:350-361`), returning `?` and swallowing edits on mismatch (parity gap 17: no rebuild on
  size change). `GetCoverageRows` additionally rebuilds when `src.size()` changes (`menu_settings.cpp:2219`).
- **Trigger table [S]:**

| Event | What becomes stale | Action |
|---|---|---|
| Config slot change (`setConfig`/named Config combo `debugmenu_ui.cpp:1258-1313`) | row indices, page row lists, Ref pointers | close native page (`ClosePageToAdvanced`) or `RebuildPage` + clamp `rowOffset`; safest: close [S] |
| `reloadAllInis()` / `refreshIni` (F11) | `config` fields, `config` pointer possibly same, `rowsCfg` same → **same indices** | values refresh by draw; re-run `RebuildPage` only if row count changed |
| `ApplyPreset` (ch61) | values only; registry count unchanged; preset-row `PresetChoice` states stay whatever they were | no rebuild; re-sync `*SyncChoice` next build |
| `onEdit` shims (`pipeline`, `pipelineOverride`, `gta5Mode`, `cfEnableRowIntent`, `vanillaMode`) | dim/gate state and preset-choice state | no structural rebuild; values/gates re-read per frame. `vanillaMode` flips many Config fields → next draw shows them |
| `NoiseQuality` / `GenerateUtilityTexture` | tile readout only | none |
| Section list changes (`kCats`, virtual Shields from ch60) | ROOT/category page item counts | compile-time tables; rebuild ROOT once at `OpenNativeRoot` (already) |
| Config slot switch **while page open** (from overlay) | everything | stale-state guard: if screen != 4 restore slot-4 backup and deactivate (`menu_native.cpp:1009-1014`); extend [S] to also deactivate when `NativeBridge_RowCount()` differs from `g_pageRowCountAtBuild` |
| Row-count change (future registry edits) | page item lists, `More >` thresholds | `RebuildPage` at the top of the draw/input hook before dispatch when count differs; clamp `rowOffset` (`menu_native.cpp:426-428` already clamps to 0) |
| Page pop from a confirm after batch reset | values + changed flags | `RebuildPage` on pop |

- **Safe rebuild points [V/S]:** only (a) `HandleAcceptOnItem` after push (`menu_native.cpp:948,963,978`),
  (b) `OpenNativeRoot`, (c) top of `NativeMenu_DrawPage`/`NativeMenu_HandleProcessMenuOptions` **before**
  reading `g_items` (never between building items and `BuildScreenFromItems`), (d) after a batch reset.
  `RebuildPage` invalidates the option-count cache (`menu_native.cpp:921`, polish §1). Never rebuild inside
  a row edit or during `FinishRowEdit` (onEdit may read registry state).
- **Preset sync trigger:** call `ReflectionStyleSyncChoice`, `RadiositySyncChoice`, `WaterPresetSyncChoice`,
  `IvGradePresetSyncChoice` at the start of `BuildCurrentPageItems` for the section being built (page-map
  §4.3; parity gap 8) — not per row per frame.
- **Acceptance:** switching config slot then returning to the native menu shows consistent values (never
  crashed rows); a page left open across `reloadAllInis` (F11) still edits the live row; deleting/adding
  registry rows (dev build) rebuilds pages at the next hook tick with cursor clamped.
- **Hardening:** keep `g_pageRowCountAtBuild`; SEH-fence `RebuildPage` (already `924-935`); no pointer
  caching across frames; all sync helpers wrapped by bridge under SEH.

---

## Chapter 70 — Per-page visual acceptance script

Reference: vanilla screens 4/27 conventions (`native-menu-vanilla-conventions.md` §2/§3, art-direction §6).
Check on screen for **every** page:

| # | Look at | Expected |
|---|---|---|
| 1 | Backdrop | black frame + back7 256×256 top-right panel intact (`m_BackgroundSprite` untouched; art-direction §1) |
| 2 | Title | FONT_GOTHIC 1.3/2.1, edge 1, `(172,203,241)`, drop black, LEFT at `(40,28)`; ROOT `SkyGFX+`, category name, section label on ALL pages incl continuation pages; `+` glyph renders (fallback `SKYGFX PLUS`) |
| 3 | Row grid | labels at `X=57`, Y = 100,130,…,430; glyph height 18 px; hover band 26 px matches row (row mouse hover selects the row) |
| 4 | Row style | FONT_MENU 0.7/1.0 edge 2, drop black; selected row light blue **only** when `m_bMapLoaded`; others `(74,90,107)` |
| 5 | Arrow | sprite 0 white at left of the selected label (`x−40`, rect `{xOff, y−5, xOff+32, y+47}`), hidden on screens 13/14/18/MAP/BRIEF |
| 6 | Values | right-aligned at `StretchX(600)`, edge 1, inherits row colour; ON/OFF for BOOL/BOOL8/MASK; enum name only; bare numbers; RO rows show ` [RO]` in `(14,30,47)` |
| 7 | Nav rows | `More >` / `Back` centred at X=320 at Y=400/430 (or slot N), no right value; selection colour + arrow apply |
| 8 | Footer | right-bottom **one line** (white, fading) with the row note/reason or vanilla `FET_MIG`/`FEH_JMP`/`FEH_BPO`; never overlaps Back (y>427, x>520) |
| 9 | No forbidden art | no checkboxes, `<`/`>`, per-row sliders, filled highlight bars, new textures, panels, dividers, fades/slides |

**Page-type script (one screenshot each):**
1. ROOT — 8 category rows + `Presets` + `Changed (N)` + `Save INI` + `Back` (12 slots, Back at Y=430);
   `Open overlay (full)` reachable from Diagnostics.
2. Category `PostFX` P1 (10 + More > + Back) and P2 (6 + Back, title still `PostFX`).
3. Section `SMAA` (1 row + Back) — smallest page.
4. Section `Overview` P1 (10 + More + Back) and P5 (9 + Back).
5. Section `Water` P2 — duplicate `Parallax` row appears both here and P1; lock marker visible only when
   overridden (`test: set an override, reopen`).
6. Section `GTA IV` P1 — mask bits ON/OFF, two `[RO]` reserved rows.
7. Section `Film grain` — double `Grain filter` label decision (ch43) visible.
8. Section `Shields` (ch60) — 7 rows + Back.
9. `Presets` P1/P2 + confirm page; status row `Game preset` `Custom` after a divergent edit.
10. `Changed (N)` page with 3 changed rows and the Reset-all confirm.
11. `INI Keys` P1 + last page; `All Settings` P1 counts; `Effective` P1 PBR lock line.
12. `Diagnostics` P1–P4, frame counters ticking; `Regenerate noise now` updates tile row.
13. Screen 27 `SkyGFX+` row at `(320,360)` selected colour/arrow, Back at `(320,390)`; exiting returns to it.

**Receipts to grep in `skygfx_dbg.log` per pass:** `[NativeMenu] page open name=ROOT …`, `page open
category=…`, `page open section=…`, `page open name=… (more)`, `page pop name=…`, `set key=… value=…`,
`save INI requested`, `[Preset] applied=…`, `[Menu] reset section …`, `[NativeMenu] page close -> screen=27
item=7`.

**Acceptance sign-off:** all 9 universal checks pass on every page type; no row exceeds 12 slots; no page
title deviates from the ch31 table; the helper footer never truncates mid-glyph (truncate with `...`).

---

## Gaps noticed while deriving this part

- GTA IV row count: parity §1.1 says 24 rows; source re-count at this snapshot is **22**
  (`ivGradeEnable`, 5 masks, 2 reserved NONE, preset, 7 live floats, 2 STATICF dead, 4 STATIC dead). Total
  source rows = **361**, not 363; reachable becomes 361/361 after ch60 (parity framing 356/363 → 363/363).
- Film grain: `grainEnable` and `grainFilter` share the label `Grain filter` (`menu_settings.cpp:1146,1154`)
  and render on the same page.
- Height fog: `heightFogStartHeight` is a FLOAT row whose step override sits in `kIntKeySteps` only
  (`menu_native.cpp:512`) → effective step 1.0 instead of 5.0.
- Wide ints at auto step 5: `vehPBRLayers`, `zwriteThreshold*`, `radiosityIntensity`; and hex keys
  `keySwitch/keyReload` at 0..512 step 5 (parity gaps 15–16) — ch68 corrections.
- Shields 7 rows unreachable (parity gap 9) — closed by ch60's virtual section.
- Preset-choice sync helpers (`*SyncChoice`) are not bridged yet (`menu_native.h:23-47`); ch61/63/64/65/66
  also need bridge accessors for `RowDefaultValue/RowDefaultStr/RowIsChanged/RowHardOverride/
  RowInactiveReason/ReflectionFieldOverridden/ReflectionFieldReset/waterOverrides` and `presetConfigs[]`.
- `RowWarnReason` is always NULL — the warn tier in ch67 is reserved plumbing.
- `ClampMenuRanges` is not run natively (parity gap 18) — tonemap min/max pin and chrome/ambient clamps rely
  on the stepper and on load/save clamps; ch42 pins min≤max before persist.
- ROOT item budget: adding Shields (ch60), Presets (ch61) and Changed (ch62) forces `Open overlay (full)` off
  ROOT; it moves to Diagnostics (ch65) and stays on empty-section fallbacks (`menu_native.cpp:445-446`).
- '`+`' glyph in FONT_GOTHIC unverified (art-direction Gaps) — title fallback constant required.

Fix type: docs | Duration: 16:09–16:13 UTC (2026-12-25) | Files: docs/plans/native-menu-perfection-plan/part-b-ch31-70.md
