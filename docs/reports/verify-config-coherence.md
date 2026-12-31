# Config coherence audit — live INI ↔ mirror ↔ code defaults ↔ preset 14 ↔ reports

Date: 2026-12-26 · Lane: READ-ONLY audit (no code/INI edits, no build/taskkill, no `E:\games` writes; only read live `skygfx.ini`/`skygfx_dbg.log`). Output: this report only.

## 0. Result in one screen

- **Live INI and mirror are byte-identical**: `E:\games\gtasa_skygfx_plus\skygfx.ini` and `E:\games\gtasa_skygfx_plus\configs\LA 1992.ini` are both **8,150 B @ 22:36**, `cmp` = identical, md5 `013322602e317ee9a233ea414de3d503`. (Mirror is the in-game `configs\` folder, not a repo `configs/` dir — repo has none.)
- **All 44 expected values in the brief are present and exact** in the live INI (see table §1). No INI edit required.
- **No GTA-game-settings touches**: zero writes to `gta_sa.set` / `CMenuManager` prefs anywhere in `src/`; the only game-menu read is `CMenuManager__m_PrefsBrightness` (`src/rw/gta.cpp:36` read reference, `src/render/postfx_colourfilter_modern.cpp:262` `baseExposure` read-only). `@748@` intact.
- **One real INI↔preset divergence that matters**: `vcsTrails=1` in INI vs row 14's `0`. Under the new explicit-INI-override contract (`skipPresetOwned`, `main_config.cpp:1539-1557`) the explicit modern-INI `1` **wins** (`[PresetOverride]`), so effective `vcsTrails=1` → `RadiosityBody` returns at the VCS branch (`postfx_radiosity_body.cpp:88-93`) and **shader radiosity (`radiosity=Shader`, `doRadiosity=1`) does not run**. This is the accepted night-look trade-off per the brief (kept 1), not drift — but it contradicts row 14's own comment ("VCS trails OFF … Shader radiosity"). Flagged §2; no value change recommended without user sign-off.
- **Receipts are stale vs current state**: `skygfx_dbg.log` last run ended 22:33:57; INI was edited 22:36 and deployed `skygfx.asi` is 2,787,328 B @ 22:48. The 22:32 run's `DrawIVGrade` line shows `bloom=0.08` and no `[PresetOverride] vcsTrails` because the file then still had `ivBloomIntensity=0.08`, `vcsTrails=0` (cf. `skygfx.ini.bak_settings2_20261226`). **Next launch will emit the definitive `[PresetOverride] vcsTrails`, `[IVGrade] mask=0x7A`, `[AA] effective`, `[Tonemap] bl=0.0200` receipts.**
- Remaining differences from the two reports are **deliberate** (`vcsTrails=1`, `envMapSize=256`, `envMapFarClipMult=1.0`, `ssaoTemporalEnable=0`, dead `ivSaturation/ivCurves`) — see §4. No mismatches require action beyond the vcsTrails trade-off acknowledgement.

---

## 1. Key → live INI → code default → preset row 14 → verdict

"Default" = the read fallback/default path in `src/core/main_config.cpp` (modern INI, legacyIni=false since `legacyCompat=0` is explicit; lines `1201-1218`). "Preset 14" = `src/core/presets_table.cpp` row 14 (`Maximum (Default)`). Row 14 only owns the 23 columns listed in `presets.cpp:6-13`; everything else is INI-owned and its explicit value always wins.

### 1a. Tonemap / bloom

| Key | Live INI | Code default | Preset 14 | Verdict |
|---|---|---|---|---|
| `bloomIntensity` | `0.120000` | `0.8f` (`main_config.cpp:2715`) | not owned | **OK — explicit INI wins** (tuned below report's 0.22) |
| `bloomThreshold` | `1.800000` | `1.0f` (`:2713`) | not owned | **OK — explicit INI wins** (tuned above report's 1.5) |
| `ivBloomIntensity` | `0.040000` | `0.05` (fresh/menu default `:3104`, `menu_core.cpp:71`) | not owned | **OK — explicit INI wins** (report suggested 0.08; live tuned lower) |
| `tonemapOperator` | `0` | `0` (`:2708`) | not owned | **OK — all agree** (Hable/Uncharted2) |
| `tonemapAutoExposure` | `0` | `legacyIni ? 0 : 1` (`:1710`) | not owned | **OK — explicit INI wins**; note modern default is 1 (absent-key fresh look differs; see §3) |
| `tonemapAdaptSpeed` | `0.120000` | `0.12f` (`:1711`) | not owned | **OK — all agree** (inert with auto=0) |
| `tonemapKeyStrength` | `1.000000` | `1.0f` (`:1712`) | not owned | **OK — all agree** |
| `tonemapMinExposure` | `0.150000` | `0.5f` (`:1713`) | not owned | **OK — explicit INI wins**; runtime floor is 0.15 anyway (`postfx_colourfilter_modern.cpp:350-351`) |
| `tonemapMaxExposure` | `1.000000` | `1.0f` (`:1716`) | not owned | **OK — all agree** |
| `tonemapCurveLows` | `0.000000` | `0.0f` (`:1718`) | not owned | **OK — all agree** (identity) |
| `tonemapCurveHighs` | `0.000000` | `0.0f` (`:1719`) | not owned | **OK — all agree** (identity) |
| `tonemapCurveMid` | `0.500000` | `0.5f` (`:1720`) | not owned | **OK — all agree** (identity pivot) |
| `tonemapBlackLift` | `0.020000` | `0.0f` (`:2243`) | not owned | **OK — explicit INI wins** (fresh default stays 0; report proposed 0.015-0.02) |

### 1b. Colour filter / IV grade / AA

| Key | Live INI | Code default | Preset 14 | Verdict |
|---|---|---|---|---|
| `ivGradeMask` | `122` | `0x7F` (127) (`:2228`) | not owned | **OK — explicit INI wins** (matches report; log 22:32 `[IVGrade] mask=0x7A`) |
| `ivGamma` | `1.000000` | `1.0` (fresh `:3098`, menu `menu_core.cpp:69`; read fallback is `c->ivGamma` `:2112`) | not owned | **OK — neutral, matches report** |
| `ivGradeEnable` | `1` | preset-seeded then family default (`:2076-2109`) | `1` | **OK — agree**; explicit INI emits `[PresetOverride]` (log 22:32 `key=ivGradeEnable raw=1`) |
| `gamePreset` | `14` | absent → `PRESET_SKYGFXPLUSULTRAMAXDELUXE` (14) (`:1508-1520`) | — | **OK — agree** |
| `smaaEnable` | `1` | preset-seeded (`c->smaaEnable`, `:2010-2011`) | `1` (SMAA ULTRA, `smaaPreset=3`) | **OK — agree** (log `[AA] effective: smaaEnable=1 fxaaEnable=0 reflectionMsaaLevel=0`) |
| `fxaaEnable` | `0` | `0` (`:2722`) | not owned | **OK — all agree** |
| `reflectionMsaaLevel` | `0` | `0` (`:2644`, only 2/4/8 accepted) | not owned | **OK — all agree** |

### 1c. PBR / vehicle env / env map

| Key | Live INI | Code default | Preset 14 | Verdict |
|---|---|---|---|---|
| `pbrIblAmbientWeight` | `0.500000` | `0.5f` (`:2237`) | not owned | **OK — all agree** (log `[IniOverride] key=pbrIblAmbientWeight explicit=0.5000`) |
| `vehEnvGlint` | `0.150000` | `0.0f` (`:2257`) | not owned | **OK — explicit INI wins** (matches report) |
| `vehEnvIntensity` | `0.400000` | `0.4f` (`:1679`) | not owned | **OK — all agree** (clamp ceiling 0.4) |
| `vehEnvFallback` | `1` | `1` (`:2253`) | not owned | **OK — all agree** |
| `vehEnvMask` | `1` | `1` (`:2255`) | not owned | **OK — all agree** |
| `vehEnvStrengthMode` | `1` | `1` (`:2254`) | not owned | **OK — all agree** |
| `vehPrelightFallback` | `0.150000` | `0.15f` (`:2247`) | not owned | **OK — all agree** |
| `envMapSize` | `256` | preset-seeded (`c->envMapSize`, `:1724-1725`) | `256` | **OK — agree** (kept 256 deliberately; report proposed 512) |
| `envMapFarClipMult` | `1.000000` | preset-seeded (`:1733-1734`) | `1.0f` | **OK — agree** (kept 1.0 deliberately; report proposed 2.0) |

### 1d. Radiosity / water / clouds / fixes / fog

| Key | Live INI | Code default | Preset 14 | Verdict |
|---|---|---|---|---|
| `vcsTrails` | `1` | preset-seeded (`c->vcsTrails`, `:1915-1916`; fallback 0) | **`0`** | **CONFLICT — explicit INI `1` wins** over row 14 under `skipPresetOwned` (modern INI). Walks `[PresetOverride]`. Bypasses shader radiosity (`postfx_radiosity_body.cpp:88-93`). **Deliberate per brief ("kept 1 for accepted night look"); do not change without sign-off** — see §2 |
| `radiosity` / `doRadiosity` | `Shader` / `1` | preset-seeded | `1` / `1` | **Agree with preset**, but **ineffective while `vcsTrails=1`** (short-circuit) — see §2 |
| `ssaoTemporalEnable` | `0` | `legacyIni ? 0 : 1` (`:2284`) | not owned | **OK — explicit INI wins**; deliberate divergence from default 1 and from merge-inventory P0 (kept 0) |
| `neoWaterDrops` | `0` | preset-seeded (`:1944-1945`) | `0` | **OK — agree** (reverted from 1 at 21:35 → 0 at 21:56) |
| `disableClouds` | `0` | `0` (`:1812`) | not owned | **OK — all agree** |
| `cloudAlphaFix` | `1` | `1` (`:2636`) | not owned | **OK — all agree** |
| `cloudFilterFix` | `1` | `1` (`:2635`) | not owned | **OK — all agree** |
| `cloudFogFix` | `1` | `1` (`:2637`) | not owned | **OK — all agree** |
| `cloudNoiseFix` | `1` | `1` (`:2634`) | not owned | **OK — all agree** |
| `cloudRenderFix` | `1` | `legacyIni ? 0 : 1` (`:1816`) | not owned | **OK — all agree (modern)** |
| `cloudStage0Fix` | `1` | `1` (`:2638`) | not owned | **OK — all agree** |
| `cloudZFix` | `1` | `1` (`:2639`) | not owned | **OK — all agree** |
| `spriteFlushShield` | `1` | `1` (`:2535`) | not owned | **OK — all agree** |
| `spriteStateShield` | `1` | `1` (`:2531`) | not owned | **OK — all agree** |
| `heightFogEnable` | `1` | `legacyIni ? 0 : c->heightFogEnable` (`:2262`; zero-init seed 0 unless set) | not owned | **OK — explicit INI wins**; fresh absent key would be 0 (see §3) |
| `depthPrepassEnable` | `0` | `c->depthPrepassEnable` (0; `skygfx.h:449-451` "0 until verified") | not owned | **OK — all agree** |
| `bldSplatTerrainOnly` | `0` | `0` (`:2682`) | not owned | **OK — all agree** (optional mitigation from report not adopted; kept 0) |

### 1e. Other keys changed by the tonemap report (cross-check)

| Key | Live INI | Code default | Report recommended | Verdict |
|---|---|---|---|---|
| `ivVignetteIntensity` | `0.08` | `0.15` | `0.08` | **Adopted** |
| `ivVignetteRadius` | `0.72` | `0.70` seed | keep `0.72` | **Adopted** (log `[IniOverride]`) |
| `ivVignetteContrast` | `1.25` | `1.5` seed | keep `1.25` | **Adopted** |
| `ivDesaturation` | `0.0` | `0.15` seed | keep `0.0` | **Adopted** |
| `ivExposure` | `1.0` | `2.5` seed | keep `1.0` | **Adopted** |
| `heightFogDensity` | `0.0018` | `0.0032`/menu `0.002` | `0.0018` | **Adopted** |
| `heightFogTimecycleScale` | `0.5` | `1.0` seed | `0.5` | **Adopted** |
| `heightFogR/G/B` | `0/0/0` | `0` (calibrated) | `0/0/0` | **Adopted** |
| `grainIntensity` | `0.008` | — | `0.008` | **Adopted** |
| `caIntensity` | `0.01` | `0.0` | `0.01` | **Adopted** |
| `godRaysExposure` | `0.0015` | — | `0.0015` | **Adopted** |
| `ivSaturation` | `0.02` | menu `0.3` | `0.3` (cleanup) | **Not adopted — dead key**, no shader consumer; cosmetic only |
| `ivCurves` | `1.58` | menu `1.0` | `1.0` (cleanup) | **Not adopted — dead key**, no shader consumer; cosmetic only |
| `ivMode` | `0` | — | — | Legacy alias; ignored while `ivGradeEnable` present (`[IVMigrate] ivMode ignored`) — harmless |
| `[Ped] ambientMult` / `[SkyGfx] ambientMult` | `1.000000` / `0.965000` | — | align `[SkyGfx]` to 1.0 (hygiene) | **Shadowed duplicate not cleaned**; effective = `[Ped]` 1.0; no visual effect |

---

## 2. Ownership contract & the one conflict that matters

- Contract (`main_config.cpp:1484-1557`): row 14 seeds the load; **absent** preset-owned keys keep the preset value (no receipt); **explicit modern-INI** preset-owned keys win (`[PresetOverride]` receipt, once per preset+key); legacy INIs keep old ignore behaviour (`[PresetOwn]`). Live INI has explicit `legacyCompat=0` and `gamePreset=14` → `legacyIni=false`, `presetOwned=true`. `saveConfigTo()` records `gamePreset=CUSTOM` via `PresetDivergentField()` once a field diverges.
- **Live INI is modern and fully explicit**, so every explicit key in §1 wins; the preset only supplies absent keys. That is why the `[PresetOverride]` receipts in the 22:32 log list `buildingPipe, vehiclePipe, dualPass, ps2Modulate, ps2ModulateBuilding, dualPassBuilding, dualPassVehicle, detailMaps (implicit), stochasticTexturing, envMapSize, envMapFarClipMult, sunGlare, ps2ModulateGrass, dualPassGrass, dualPassDefault, dualPassPed, pedShadows, stencilShadows, colorFilter, nightVision, grainFilter, doRadiosity, radiosity, tagsBuildingPipe, ssaoEnable, smaaEnable, ivGradeEnable`.
- **`vcsTrails=1` vs row 14 `0`** (`presets_table.cpp:106-116`, `main_config.cpp:1915-1916`, `postfx_radiosity_body.cpp:88-93`): explicit INI wins → effective `vcsTrails=1` (plus `trailsLimit=80`, `trailsIntensity=38`). Consequence: the `Radiosity_VCS` 256×128 additive composite runs and returns before the shader radiosity path, so `radiosity=Shader` and `doRadiosity=1` are inert. (With the old ignore contract this same INI resolved to effective 0 — see `config-audit-02h14.md` §0.2. Behaviour flipped when the override contract landed.) The brief records `vcsTrails=1` as **intentional** for the accepted night look, so this is an accepted trade-off, not drift; nevertheless:
  - Verify on next launch that `[PostFX] Radiosity: ... vcs=1 ...` appears and decide whether shader radiosity is still wanted (they are mutually exclusive).
  - Row 14's own comment still claims VCS trails off / shader radiosity on; under the override contract the preset comment is stale for any modern INI that sets `vcsTrails=1`. Documentation-only inconsistency, not a functional bug.
- Receipt `[AA] effective` (`main_config.cpp:2723-2734`) confirms live: `smaaEnable=1 fxaaEnable=0 reflectionMsaaLevel=0 gamePreset=Maximum (Default)(14)` — matches INI.
- `[PresetOwn]` receipts now apply only to legacy INIs; live modern file produces none.

---

## 3. Code-default vs live-INIm drift (absent-key risk only; no action on current file)

These keys have a code default that differs from the current explicit INI value. Because the live file is explicit and modern, the INI wins; the table is only a warning that a **fresh/missing-key** INI would not reproduce this look (also noted in `config-audit-02h14.md` §0.6):

- `tonemapAutoExposure` modern default `1` vs live `0` (would re-enable auto exposure + risk cutscene exposure drift).
- `tonemapMinExposure` default `0.5` vs `0.15` (runtime floor 0.15 still clamps).
- `tonemapBlackLift` default `0.0` vs `0.02`.
- `vehEnvGlint` default `0.0` vs `0.15`.
- `bloomIntensity` default `0.8` / `bloomThreshold` default `1.0` vs `0.12` / `1.8`.
- `ivBloomIntensity` default `0.05` vs `0.04`; `ivVignetteIntensity` default `0.15` vs `0.08`.
- `ivGradeMask` default `127` vs `122`.
- `ssaoTemporalEnable` modern default `1` vs `0`.
- `heightFogEnable` modern absent-key fallback is the zero-initialised field (`0`) vs explicit `1`.
- `pbrIblAmbientWeight` default `0.5` = live (fine).

No code changes recommended for this audit (would change fresh-install heuristics; report proposals remain open).

---

## 4. Reports vs live: remaining deliberate divergences (intentional, not drift)

| Item | Report recommendation | Live | Assessment |
|---|---|---|---|
| `vcsTrails` | `tonemap-config-ref-match.md` §3.1 / `legacy-modern-merge-inventory.md` P3: keep **0** (wash risk) | `1` | **Deliberate** — accepted night look per brief; note radiosity path trade-off (§2) |
| `envMapSize` / `envMapFarClipMult` | Both reports: 512 / 2.0 (old-ref / ULTRA) | `256` / `1.0` | **Deliberate** — kept at 256/1.0 (matches row 14; perf/scope choice) |
| `ssaoTemporalEnable` | merge-inventory P0: restore `1` | `0` | **Deliberate** — brief expects 0 (avoids temporal cost/ghosting) |
| `bldSplatTerrainOnly` | tonemap report optional bug mitigation `1` | `0` | **Deliberate** — kept off; separate foliage-splat defect left open |
| `ivSaturation` / `ivCurves` | cleanup to 0.3 / 1.0 (dead keys, no visual effect) | `0.02` / `1.58` | **Deliberate/no-op** — dead keys, no shader consumer; cosmetic |
| `bloomIntensity` / `bloomThreshold` / `ivBloomIntensity` | 0.22 / 1.5 / 0.08 | 0.12 / 1.8 / 0.04 | **Further tuning in same direction** (less bloom veil than report target) — intentional |
| `vehEnvFallback/Mask/StrengthMode` | restore 1/1/1 | 1/1/1 | **Adopted** |
| Tonemap operator/curves/blackLift, `ivGradeMask`, `ivGamma`, height fog, grain/CA/godRays, vignette | per tonemap report | applied | **Adopted** |
| `sunGlare`, `sunShaftsEnable`, `reflectionMsaaLevel` | keep 0 / optional 1 / off | 0 / 0 / 0 | **Accepted unchanged** (sun glare 0 per preset speckle rationale; sun shafts proposal not adopted) |

---

## 5. GTA game-settings check (`@748@`)

- `grep` over `src/` for `gta_sa.set`, `PrefsBrightness`, `0xBA6784`, `CMenuManager__m_Prefs*`, `SaveSettings`, `m_Settings`: **no writes**. Only reads:
  - `src/rw/gta.cpp:35-36` — `CMenuManager__m_bMenuActive` (`0xBA67A4`) and `CMenuManager__m_PrefsBrightness` (`0xBA6784`) references.
  - `src/render/postfx_colourfilter_modern.cpp:262` — `baseExposure = max(0.3, m_PrefsBrightness/256)` read-only brightness slider input.
  - `m_bMenuActive` read in HUD/cutscene gates (`postfx_state.cpp:153`, `main_scene.cpp:822`, `race_hud.cpp`, `crashhandler.cpp`) — reads only.
- `reflectionMsaaLevel` is the mod-side reflection supersample, not D3D MSAA; `smaaEnable`/`fxaaEnable` are mod-side postFX (`main_config.cpp:2723-2727` comment). GTA's own MSAA/widescreen/resolution options are untouched. Confirmed clean.

---

## 6. Caveats / follow-ups (non-blocking)

1. **Stale receipts**: last log run 22:33:57 vs INI 22:36:20 vs ASI 22:48 — next game launch should confirm `[PresetOverride] key=vcsTrails raw=1`, `[IVGrade] mask=0x7A`, `[AA] effective`, `[Tonemap] ... bl=0.0200`, `[PostFX] Radiosity: ... vcs=1 ...`.
2. **Dead-key cleanup not done** (`ivSaturation`, `ivCurves`, `ivMode` alias, shadowed `[SkyGfx] ambientMult`) — harmless; listed in §1e.
3. **Docs drift**: row-14 comment in `presets_table.cpp` and `docs/reports/default-maxed-preset.md:19` still state `vcsTrails=0` while live explicit INI is `1` (effective 1 under override contract). Note only; no edit in this lane.
4. No INI/code edits made; mirror `configs/LA 1992.ini` equals live file so a restore from mirror reproduces this exact state.

Fix type: verification | Duration: 2026-12-26 (read-only cmp/grep/code+INI+log inspection, ~10m) | Files: docs/reports/verify-config-coherence.md
