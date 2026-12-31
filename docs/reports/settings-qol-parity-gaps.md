# Settings & QoL tick-box parity gap map — skygfx_plus_expIV

Lane: docs (write scope: this file only). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Date: 2026-12-25. Read-only audit: no source/INI edits, no build, no game run.
Goal: map the QoL/settings conventions modern Rockstar titles expose (GTA V / GTA V Enhanced /
RDR2 / GTA VI-era) against what skygfx_plus exposes today, and rank the missing tick boxes.

Labels: **[INF]** = external baseline from general knowledge of those titles (not source-proven);
all skygfx_plus claims are static source counts with `file:line`. Runtime is UNVERIFIED (no
post-fix run; `native-menu-execution-report.md:10-19`).

## 0. Verdict

- **Rows audited: 46** conventions (9 of them N/A because the host game / gameplay owns them).
- **Status counts: HAVE 16 · PARTIAL 10 · MISSING 11 · N/A 9.**
- The mod already reads like a Rockstar settings page for *rendering effects*: one ON/OFF master
  per effect (`menu_settings.cpp:130-162`), strength sliders beside each toggle, value formatting
  `ON`/`OFF` (`menu_core.cpp:550`), section descriptions, per-row notes, per-row reset, Modified
  settings, named configs, diagnostics, presets. **The missing QoL is not in the effect switches;
  it is in the "modern display/camera/accessibility/tier" layer** and in ~124 `Config` fields that
  exist in code but have no tick box.
- **Top-5 missing QoL (in-scope, ranked):**
  1. **`legacyFaithful` is not a row** — a fully-wired master switch (`skygfx.h:1037`,
     `main_config.cpp:2336`, `:903-964`) with no tick box anywhere (`menu_settings.cpp` grep: 0).
  2. **No live Overall Quality tier** — `qualityPreset` is a read-only load-time NONE row
     (`menu_settings.cpp:106`); tiers exist only per-subsystem (`waterQuality`, `bloomQuality`,
     `shadowFilterQuality`, `treeFx`, `fireFxTier`).
  3. **No FOV slider** — FOV is read from the camera only (`postfx_temporal.cpp:1232`,
     `postfx_smaa_pass.cpp:755-756`, `fp_cull.cpp:65`); 0 registry keys.
  4. **No brightness/gamma calibration** (and no colourblind/accessibility mode) — 0 brightness
     keys; only artist knobs (`tonemap*`, `ivGamma`, `caIntensity`).
  5. **Shadow depth is unexposed** — `sunShadowEnable` (`skygfx.h:1031`, `main_config.cpp:2332`),
     `depthPrepassEnable` (`skygfx.h:444`, `main_config.cpp:2045`), `shadowBiasModel/Lift/Slope`
     (`skygfx.h:1045-1047`) all exist in Config, none has a registry row.

## 1. Inventory summary — what skygfx_plus already exposes

Source: static parse of `BuildSettingRows()` (`menu_settings.cpp:51-1357`) — reproduces the A20
counts (`native-menu-execution-report.md:114,124-132`): **29 sections, 361 rows, 316 unique keys**
(40 duplicated keys, 85 rows in dup groups; 57 native section pages).

**By the 7 ImGui tabs** (`kImGuiTabMap`, `menu_sections.cpp:193-220`; native menu uses a different
8-category map, `menu_native.cpp:1281-1299` — Main, General, Post-processing, Water & World,
Vehicle & Peds, Lighting & Shadows, Advanced, System):

| Tab | Sections (rows) | Rows |
|---|---|---:|
| DISPLAY | Main 49, SMAA 1, SSAO 10, DOF 5, Bloom 4, Motion blur 6, Tonemap 10, Film grain 3, Colour filter 16 | 104 |
| GRAPHICS | God rays 6, Sun shafts 3, Height fog 8, Radiosity 10, Pipe chain 3, VCS trails 4, GTA IV 22 | 56 |
| LIGHTING | Lighting 2, Lighting & Sky 13, Shadows 17 | 32 |
| WORLD | Water 35, Clouds 6, Buildings 3, Vegetation 12 | 56 |
| VEHICLES | Vehicle 30 | 30 |
| CHARACTERS | Peds 5, SSS 15 | 20 |
| SYSTEM | General 24, Advanced 32, Shields 7 (+ 7 ImGui tool panes `menu_sections.cpp:222-243`) | 63 |
| **Total** | **29 sections** | **361** |

**Row kinds across 361 rows** (macro map `menu_settings.cpp:56-98`):
BOOL 134 (incl. 11 raw `RK_BOOL`) · FLOAT 121 · ENUM 35 · INT 33 · STATIC 10 · NONE 10 ·
MASK 5 (`ivGradeMask` bits) · BOOL8 4 · STATICF 3 · STATICB 3 · NOISEQ 1 · INIINT 1.

**Notable features already present**

| Feature | Evidence |
|---|---|
| 17 named presets (III/VC/SA/LCS/VCS/IV ×2/Best PC/1 branded/Vanilla/Vanilla+QoL) | `presets_table.cpp:5-21` |
| Preset browser with details, press-twice confirm, restart warning | `native-menu-execution-report.md:55` (A4) |
| Per-row options: Key/Current/Default/Status/Restart/Range/Note + Reset to default | `menu_native.cpp:1723-1842`, `:4080`; `native-menu-execution-report.md:56` (A5) |
| Per-row reset targets (`kKeyDefaults`) | `menu_core.cpp:27-170` |
| Section/group descriptions, `(OFF)` title suffix, `[RO]/[GATED]/[lock]/[OVR]/(restart)` markers | `menu_sections.cpp:79-183`; `native-menu-execution-report.md:52,54,63` |
| Modified settings / Changed only list + search | `menu_native.cpp:2838`; `native-menu-execution-report.md:57` (A6) |
| Info hub, Diagnostics hub, profiler / GPU timers | `native-menu-execution-report.md:58-59`; `menu_settings.cpp:1156-1161` |
| Named configs (`configs\*.ini`), Save/Reload settings | `native-menu-execution-report.md:60` (A13) |
| Restart-required flags on 13 keys | `menu_rows.cpp:268-282` |
| 2 hotkey rows (`keySwitch`, `keyReload`, scan codes) | `menu_settings.cpp:1173-1175` |
| Vanilla master toggle + Vanilla / Vanilla+QoL presets | `menu_settings.cpp:1226-1235`; `presets_table.cpp:118-158` |
| Quality tiers per subsystem (water Low–Ultra, bloom Low–Ultra, shadow filter Raw/PCF/Soft, treeFx Off/PC/PC+/Console, fireFxTier Off/Billboard/Flipbook/Raymarch) | `menu_settings.cpp:28,33,861,956,359,1001,180` |
| ~124 `Config` fields with **no** registry row (e.g. `legacyFaithful`, `sunShadowEnable`, `depthPrepassEnable`, `shadowBias*`, `hairEnhanceEnable`, `weatherTransition`, `lensDistortionCoeff`) | Config struct `skygfx.h:325-1100` vs registry parse; e.g. `skygfx.h:1031,1037,1045-1047,444,484-486` |
| `vanillaMode` master; `legacyFaithful` Config exists but has **no row** | `menu_settings.cpp:1226`; `skygfx.h:1037`; `menu_settings.cpp` grep `legacyFaithful` = 0 |

## 2. Parity checklist — modern Rockstar settings conventions vs skygfx_plus

Baseline column: GTA V / Enhanced / RDR2 / GTA VI-era menu conventions **[INF]** (GTA VI Settings
categories per `gta6-menu-visual-research.md:36`: Control Scheme, Controller, Gameplay, Display, UI,
Camera, Audio, Account; accessibility baseline `:40`). Status is grep-backed; evidence is
`file:line` or "—".

### 2a. Graphics / display

| Convention | GTA V baseline [INF] | skygfx_plus status | Evidence |
|---|---|---|---|
| Graphics presets & quality tiers | Overall Quality Low→Very High + per-setting tiers | **PARTIAL** — 17 presets + per-subsystem tiers; no single live "Overall Quality" row | `presets_table.cpp:5-21`; `menu_settings.cpp:106` (qualityPreset = read-only, load-time only), `:861,956,359,1001,180` |
| Per-effect ON/OFF tick boxes | every effect has a toggle | **HAVE** — 134 BOOL rows; Main "Effects" switchboard; values formatted `ON`/`OFF` | `menu_settings.cpp:130-162`; `menu_core.cpp:550` |
| Effect strength slider beside toggle | slider per effect | **HAVE** — 121 FLOAT rows | `menu_settings.cpp:565-604,955-984` |
| Motion blur toggle + strength | Motion Blur On/Off + strength | **HAVE** — enable, strength, radial, speed factor, camera-aware, velocity buffer | `menu_settings.cpp:561-578` |
| Depth of field | DOF toggle + strength | **HAVE** — enable, focus distance/range, bokeh radius, max blur | `menu_settings.cpp:967-971` |
| Bloom | toggle + quality/intensity | **HAVE** — enable, quality (4 tiers), threshold, intensity | `menu_settings.cpp:955-959` |
| Film grain | toggle + intensity | **HAVE** — grainEnable, grainIntensity, legacy grainFilter | `menu_settings.cpp:976-984` |
| Chromatic aberration | toggle/strength | **HAVE** (no master tick on Main; under Colour filter › Lens group) | `menu_settings.cpp:675` |
| Vignette | strength | **HAVE** — `vignetteIntensity` + IV vignette trio | `menu_settings.cpp:677,785-789` |
| Lens distortion | toggle/strength | **MISSING** — Config `lensDistortionCoeff` unexposed | Config-only (`skygfx.h:325-1100` field scan); 0 keys |
| Camera shake | Camera Shake On/Off/scale | **MISSING** — 0 keys, 0 hits `cameraShake` | — |
| FOV slider | FOV slider | **MISSING** — camera FOV read only, never writable | `postfx_temporal.cpp:1232`; `postfx_smaa_pass.cpp:755-756`; `fp_cull.cpp:65` |
| Resolution / window mode | Fullscreen/resolution/refresh | **N/A** — host SA Display Setup owns; native menu sits at screen-27 row 7 inside it | `menu_native.cpp:53-55`; 0 keys |
| AA modes (MSAA/FXAA/SMAA/TAA) | MSAA/FXAA/TAA options | **PARTIAL** — smaaEnable single toggle (preset/temporal internal constants), fxaaEnable, reflectionMsaaLevel (env-map supersample only); no main-scene MSAA/TAA | `menu_settings.cpp:609,132,893`; `skygfx.h:446-450` |
| VSync / frame limiter | VSync On/Off | **N/A** — host game owns (0 vsync/fps keys) | keyword scan: 0 |
| Brightness / gamma calibration | brightness + calibration screen | **MISSING** as calibration — only artist knobs: tonemap exposure/curve, `ivGamma`, `disableGamma` | `menu_settings.cpp:693-707,775,1180`; 0 `brightness` keys |
| HDR output (hardware-gated) | HDR On/Off + calibration where supported | **MISSING / out of DX9 scope** — SDR only; only `cloudHDR` (sky brightness) exists | `skygfx.h:540`; `rockstar-parity-gap-scorecard.md:156-171` |
| Screen-space reflections (SSR) | SSR quality/toggle | **PARTIAL** — `pipeChainEnable`, `pipeChainIntensity`, `pipeChainReflEnable` ("Pipe chain / SSR") | `menu_settings.cpp:614-618` |
| Ray-traced-style toggles (hardware+spec gated) | RT toggles gated by GPU | **MISSING** — DX9.0c/SM3.0 ceiling, no compute/RT; admitted only via D3DCAPS9+spec gate | `rockstar-parity-gap-scorecard.md:156-171`; 0 keys |
| Shadow quality | shadow quality tier | **HAVE** — shadowMode (Off/Legacy/Contract/Map), filter quality (Raw/PCF/Soft), darkness, blend, per-type overrides | `menu_settings.cpp:337-413` |
| Shadow distance | shadow distance | **MISSING** — `sunShadowEnable` exists in Config, no row; no distance key | `skygfx.h:1031`; `main_config.cpp:2332` |
| Texture quality | texture quality tier | **MISSING** — 0 keys (SA D3D9 assets fixed) | — |
| Anisotropic filtering | Aniso 1×–16× | **MISSING** — 0 keys; only unexposed `hairAnisotropic*` | `skygfx.h:485-486` |
| Ambient occlusion | SSAO On/Off + quality | **HAVE** — `ssaoEnable` + 9 tuning rows (temporal, blur, radius…), radiosity AO gate | `menu_settings.cpp:538-552,647-649` |
| Population / vehicle density | density sliders | **N/A** — gameplay, host owns | 0 keys; `gta6-mode-program` non-goals (`rockstar-parity-gap-scorecard.md:176-179`) |

### 2b. QoL / UX / system

| Convention | GTA V baseline [INF] | skygfx_plus status | Evidence |
|---|---|---|---|
| Subtitles | Subtitles On/Off + size/bg | **N/A** — host game owns | 0 keys |
| HUD / radar options | radar/HUD toggles | **N/A** — host; only a read-only `hudSpriteFix` note (always-on shields) | `menu_settings.cpp:1328-1332` |
| Safe-zone / UI scale | Safe Zone size, UI text size | **MISSING** — 0 keys; menu grid fixed 640×448, 12 slots, 30 px pitch | `gta6-menu-visual-research.md:125-143,40` |
| Control hold-vs-toggle | hold/toggle for sprint etc. | **N/A** — gameplay, host owns | 0 keys |
| Sensitivity / invert axis | look sensitivity, invert Y/X | **N/A** — gameplay, host owns | 0 keys |
| Vibration | vibration On/Off | **N/A** — gameplay, host owns | 0 keys |
| Audio volume sliders | master/SFX/music | **N/A** — host owns | 0 keys |
| Language | language selector | **MISSING / N-A** — registry strings English-only; localization deferred | `gta6-menu-visual-research.md:427`; 0 keys |
| Colourblind / accessibility | colourblind modes, subtitle bg, speaker names, HUD vis, larger text | **MISSING** — no colourblind/text-size setting; markers are bracketed text (never colour-only) | `gta6-menu-visual-research.md:40,116`; 0 `colourblind` keys |
| Pause on focus loss | "Pause Game On Focus Loss" toggle | **MISSING** — alt-tab only suppresses crash dumps, does not pause or offer a switch | `crashhandler.cpp:691-700`; 0 keys |
| Key rebinding | full keyboard/controller remap | **PARTIAL** — 2 scan-code hotkeys (`keySwitch`, `keyReload`) via advanced editor only | `menu_settings.cpp:1173-1175`; `native-menu-execution-report.md:60,320` |
| Reset to default (per row) | Restore Default per row | **HAVE** — Setting options › Reset to default (+ mode/water/refl resets) | `menu_native.cpp:1723-1842`, `:4080`; `menu_core.cpp:27-170` |
| Reset all settings | single Restore All | **PARTIAL** — "Reset all settings" is a 29-section list, no global one-press all-sections reset | `menu_native.cpp:1848-1880` |
| "Restart required" flags | restart note on relevant rows | **PARTIAL** — 13 keys flagged; `shadowMode`(Off)/`shadowContractEnable`/`legacyFaithful` missing | `menu_rows.cpp:268-282`; `native-menu-execution-report.md:310` §9.3 |
| Description / help per row | help line per setting | **HAVE** — per-row `note`, section desc row, Setting options › Note/Status/Range | `menu_settings.cpp:56-98` note arg; `menu_native.cpp:1726,1803-1842` |
| Changed / modified markers | "Modified" indicator + filter | **PARTIAL** — native "Modified settings" list, Row options `modified`, NEW/MODE pills; ImGui still says "Changed only" | `menu_native.cpp:1803,2838`; `menu_rows.cpp:286-309,441-473`; `debugmenu_ui.cpp:1158`; `native-menu-debrand.md:91` |
| Search settings | search/filter | **HAVE** — Tools › Search settings (opens overlay) | `native-menu-execution-report.md:57` (A6) |
| Named custom configs / profiles | save slots | **HAVE** — `configs\*.ini` load/overwrite/new, cap 32 listed | `native-menu-execution-report.md:60` (A13) |
| Diagnostics / performance | stats/telemetry page | **HAVE** — System status hub + profiler/GPU timer rows | `native-menu-execution-report.md:59`; `menu_settings.cpp:1156-1161` |
| One-click vanilla / authentic switch | "Classic" look toggle | **PARTIAL** — `vanillaMode` + Vanilla/Vanilla+QoL presets; `legacyFaithful` Config has no row | `menu_settings.cpp:1226-1235`; `skygfx.h:1037`; `main_config.cpp:2336` |
| Preset confirmation + restart warning | confirm dialogs | **HAVE** — press-twice confirm, data-driven restart row | `native-menu-execution-report.md:55` (A4) |

## 3. Proposed new tick boxes / rows (ranked, 22 in-scope)

Contract note: the registry is frozen at **361 rows / 316 keys** (`native-menu-execution-report.md:126-132`);
any addition changes those counts and needs a plan update. Additions go through
`menu_settings.cpp` (registry row) + `skygfx.h` (`Config`) + `main_config.cpp` (INI parse + save);
native and ImGui pick them up automatically via the registry; also add to `kKeyDefaults`
(`menu_core.cpp:27`), `RowNeedsRestart` (`menu_rows.cpp:272`) and step tables if numeric
(`menu_core.cpp` step overrides frozen at 14 → `core init` receipt counts change). Default-off or
preset-driven per current convention; no default-on without receipt+gate (`rockstar-parity-gap-scorecard.md:167-171`).

| # | Field (camelCase) | Section / tab | Kind | Range / options | Default | Live / restart | Shim needs | Scope |
|---:|---|---|---|---|---|---|---|---|
| 1 | `legacyFaithful` | General / SYSTEM | BOOL | 0/1 | 0 (preset-driven) | restart (add to restart list) | none — Config + parser already exist (`skygfx.h:1037`, `main_config.cpp:2336,903-964`) | in-scope |
| 2 | `qualityTier` (make `qualityPreset` live) | Main / DISPLAY | ENUM | Low / Medium / High / Very High / Custom | preset-driven | live | apply preset column set (reuse `ApplyPreset`); row currently NONE/RO (`menu_settings.cpp:106`) | in-scope |
| 3 | `fovScale` | General / DISPLAY (or Camera) | FLOAT | 0.7 .. 1.3, step 0.05 | 1.0 | live | hook camera view-window FOV (consumers read it read-only: `postfx_temporal.cpp:1232`, `fp_cull.cpp:65`) | in-scope (camera) |
| 4 | `depthPrepassEnable` | Shadows / LIGHTING | BOOL | 0/1 | 0 | restart (load-time read `main_config.cpp:2045`) | none — Config exists (`skygfx.h:444`) | in-scope |
| 5 | `sunShadowEnable` | Shadows / LIGHTING | BOOL | 0/1 | 0 | restart (load-time read `main_config.cpp:2332`) | none — Config exists (`skygfx.h:1031`); M1 proof still owed | in-scope |
| 6 | `shadowBiasModel` | Shadows / LIGHTING | ENUM | 0 legacy / 1 elevation-scaled | 0 | restart | none — Config exists (`skygfx.h:1045`) | in-scope |
| 7 | `shadowBiasSlope` + `shadowBiasLift` | Shadows / LIGHTING | FLOAT ×2 | slope 0..4; lift 0.5..2.0 | 0.0 / 1.0 | restart | none — Config exists (`skygfx.h:1046-1047`) | in-scope |
| 8 | `sunShadowDistance` (cascade range) | Shadows / LIGHTING | FLOAT | 50 .. 500 m | preset-driven | restart | new uniform + shadow-map work (same lane as #5) | in-scope |
| 9 | `anisotropicFiltering` | Advanced / SYSTEM (renderer) | ENUM | App default / 2× / 4× / 8× / 16× | App default | live | D3D9 sampler state on texture stages (new shim in pipeline upload) | in-scope |
| 10 | `gammaLevel` | Display section / DISPLAY | FLOAT | 0.5 .. 2.0, step 0.05 | 1.0 | live | postfx output gamma gain (reuse colour-filter/tonemap stage) + calibration swatch page | in-scope |
| 11 | `brightnessLevel` | Display section / DISPLAY | FLOAT | 0.5 .. 1.5, step 0.05 | 1.0 | live | tonemap exposure compensation (new uniform multiplies `tonemapMin/MaxExposure`) | in-scope |
| 12 | `colourblindMode` | Display section / DISPLAY | ENUM | Off / Protanopia / Deuteranopia / Tritanopia | Off | live | colour-filter matrix LUT (YCbCr path `menu_settings.cpp:659-667`) | in-scope (accessibility) |
| 13 | `menuTextScale` | System / SYSTEM | ENUM | 100% / 125% / 150% | 100% | live (rebuild page) | native CFont scale + 12-slot clamp (risk: descenders/12-slot budget); ref `gta6-menu-visual-research.md:40` | in-scope (menu) |
| 14 | `reducedMotion` | System / SYSTEM | BOOL | 0/1 | 0 | live | none yet — motion clocks are per-spec optional (`gta6-menu-visual-research.md:157,166`) | in-scope (future art pass) |
| 15 | `hairEnhanceEnable` (+ `hairAnisotropicPower/Strength`, `hairSSSStrength`) | SSS / CHARACTERS | BOOL + FLOAT×3 | 0/1; power 0..64, strength 0..2 | 0 | live | none — Config exists (`skygfx.h:484-486`); parser `main_config.cpp:2081` | in-scope |
| 16 | `weatherTransition` + `weatherCycleEnabled` | Lighting & Sky / LIGHTING | BOOL ×2 | 0/1 | preset-driven | live/restart | none — Config exists (field scan) | in-scope |
| 17 | `timecycleOverrideEnabled` + `timecycleOverrideHour` | Lighting & Sky / LIGHTING | BOOL + INT | 0/1; 0..23 | 0 / 12 | live | none — Config exists (field scan) | in-scope |
| 18 | `cloudShadowStrength` | Lighting & Sky / LIGHTING | FLOAT | 0.0 .. 1.0 | 0.5 | live | none — Config exists (field scan) | in-scope |
| 19 | `waterWaveScale/Speed/Height/Length/Rate` | Water / WORLD | FLOAT ×5 | 0.1 .. 4.0 | 1.0 | live | none — Config exists (field scan; `waterWave*`) | in-scope |
| 20 | `lensDistortion` | Colour filter › Lens / DISPLAY | FLOAT | 0.0 .. 1.0 | 0.0 | live | none/small — Config `lensDistortionCoeff` exists (field scan); needs shader uniform bind | in-scope |
| 21 | `smaaQuality` | SMAA / DISPLAY | ENUM | Low / Medium / High / Ultra | High | live | expose internal SMAA constants (`skygfx.h:446-450`; `_reserved_smaaPreset`); presets still set `smaaPreset` | in-scope |
| 22 | `resetAllSettings` (action row) | System (Tools) | action | confirm page | — | n/a | Tools page is full (11+Back, `native-menu-execution-report.md:149`); needs pagination or reuse reset list "All" | in-scope |

**Explicitly out of scope (engine / physics / gameplay / host game — do NOT add to the graphics registry)**

| Convention | Why out of scope |
|---|---|
| Population / vehicle density, control hold-vs-toggle, sensitivity/invert, vibration, subtitles, HUD/radar, audio volume, language | gameplay / host SA options own them (`rockstar-parity-gap-scorecard.md:176-179`; 0 keys) |
| Resolution / window mode, VSync / frame limiter | host SA Display Setup; the native menu replaces only Display Setup screen 27 row 7 (`menu_native.cpp:53-55`) |
| Pause on focus loss | engine main-loop semantics (`crashhandler.cpp:691-700` only suppresses dumps) |
| Camera shake | engine camera, gameplay feel |
| HDR output, ray-traced-style toggles, main-scene MSAA/TAA, texture quality | DX9.0c/SM3.0 ceiling; admitted only via hardware+spec gate (`rockstar-parity-gap-scorecard.md:158-171`) |
| Restart-flag metadata for 3 keys (`shadowMode` off, `shadowContractEnable`, `legacyFaithful`) | not a new row — fix `RowNeedsRestart` (`menu_rows.cpp:272-276`) + `kKeyDefaults` gaps (`native-menu-execution-report.md:309-310`) |

## 4. Alignment notes — reading like a Rockstar settings page

State vocabulary (already in the native menu, `native-menu-debrand.md:10-81`; research spec §6
`gta6-menu-visual-research.md:170-186`):

- ON/OFF: `ON`/`OFF` (`menu_core.cpp:550`); tiers uppercase: `OFF / LOW / MEDIUM / HIGH / VERY HIGH / ULTRA`
  (current labels are `Low (0)` … `Ultra (3)`, `menu_settings.cpp:24,36` — drop the numeric suffixes).
- Markers: `[LOCKED]`, `[RESTART]`, `[GATED]`, `[RO]`, `[MODIFIED]`, `[OFF]` (normalise from current
  `[OVR]/[GATED]/[lock]/[RO]/(restart)`).
- Prefer player phrases: "Pause Game On Focus Loss", "Motion Blur", "Depth of Field", "Post-processing",
  "Graphics", "Modified settings", "Reset all settings", "Custom configs", "Restore Default".
- No mod branding in drawn strings: root title `Graphics` (`menu_native.cpp:53`), `ADVANCED SETTINGS`
  (`:54`); remove preset name `skygfxplusultramaxdeluxe` (`presets_table.cpp:19`, scorecard R09);
  replace `Forward+` with `Forward PLUS` (the `+` glyph is a hook mark, `native-menu-execution-report.md:311`).

Jargon labels found in the registry → suggested player-facing label (keep the technical term as note/subtitle):

| Current label (file:line) | Suggested player label |
|---|---|
| `Pipeline override` / `Unified pipeline` (`menu_settings.cpp:102-104`) | Graphics Mode / Auto (Advanced override) |
| `GTA IV grade` / `IV grade on` (`:144,723`) | Legacy Colour Grade |
| `VCS trails` / `Trails` (`:841-845`) | Motion Trails |
| `Radiosity` / `Radiosity (post-processing)` (`:136-137,637-642`) | Ambient Bounce Light |
| `Pipe chain / SSR` (`:614`) | Screen-Space Reflections |
| `Screen-space SSS` / `SSS` (`:150,818`) | Skin & Foliage Translucency |
| `SMAA` / `FXAA3` (`:131-132,609`) | Anti-Aliasing: SMAA / FXAA |
| `Grain filter` / `Film grain` (`:976,984`) | Film Grain (legacy kernel: `grainFilter`) |
| `Fresnel power`, `Bokeh radius`, `YCbCr correction` (`:660,869,970`) | keep as sub-rows; describe in note |
| `W7-A`, `classifyGate`, `M4/M5/M7/M8`, `s9`, `4-state`, `R6 fallback`, `hook 0x534E90` (`:893-903,267-292,1046,995`) | strip internal codes from labels; move to note |
| `Edge smoothing` / `Ambient clamp (night ceiling)` (`:1312,446`) | Edge Smoothing / Night Ambient Limit |
| `Shield` / `bisect levers` section desc (`menu_sections.cpp:177-182`) | keep as expert section; desc "Render-state safeguards (advanced)" |
| `PostFX dump debug`, `Diagnostic verbosity`, `Debug overlay` (`:512-525`) | move under Advanced › Diagnostics wording |

## 5. Evidence anchors

- **Registry/rows**: `src/core/menu_settings.cpp:51-1357` (361 rows, 316 keys, parse reproduced);
  kinds macro block `:56-98`; enum label tables `:22-48`; `G("Tab","Group")` sections at `:99,121,190,246,266,301,336,439,458,484,537,560,583,593,608,613,628,656,692,722,817,840,848,954,961,966,975,994,1036,1055,1155,1225`.
- **Sections/tabs**: `src/core/menu_sections.cpp:79-183` (29 `MenuSection` entries), `:193-220` (7-tab ImGui map), `:222-243` (7 tool panes); native 8 categories `src/core/menu_native.cpp:1281-1300`.
- **Formatting/defaults/markers**: `src/core/menu_core.cpp:27-170` (`kKeyDefaults`), `:550` (`ON`/`OFF`); `src/core/menu_rows.cpp:268-282` (`RowNeedsRestart`), `:286-309` (NEW pill), `:441-473` (MODE/state pill).
- **Native tools/pages**: `src/core/menu_native.cpp:53-55` (titles), `:1723-1842` (Setting options), `:1848-1880` (Reset all settings list), `:2832-2838` (Tools items), `:1931-1950` (modified list).
- **Config-only fields (no row)**: `src/skygfx.h:444` `depthPrepassEnable`, `:484-486` hair fields, `:540` `cloudHDR`, `:1031` `sunShadowEnable`, `:1037` `legacyFaithful`, `:1045-1047` shadow bias, `:446-450` SMAA internal constants; parse lines `src/core/main_config.cpp:2045,2081,2332,2336`; `applyLegacyFaithfulOverrides` `:903-964`.
- **ImGui residual**: `src/core/debugmenu_ui.cpp:1158` ("Changed only" checkbox).
- **Focus-loss behaviour**: `src/core/crashhandler.cpp:691-700,725-741`.
- **Grounding docs**: `docs/reports/native-menu-execution-report.md:76-132` (inventory), `:124-157` (discrepancies), `:306-320` (residuals); `docs/reports/rockstar-parity-gap-scorecard.md:54-66,104-120,156-182`; `docs/reports/gta6-menu-visual-research.md:36-42,143-186,220-236`; `docs/reports/native-menu-debrand.md:10-81`; `docs/plans/gta6-look-menu-rearrangement-plan.md:35-47`; `docs/MASTER-TODO.md:128-138`.

Fix type: docs | Duration: 17:43:43–17:45:40 UTC | Files: docs/reports/settings-qol-parity-gaps.md
