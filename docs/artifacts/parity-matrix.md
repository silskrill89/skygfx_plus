# Parity matrix (living)

Generated from source on 2026-12-20. **473 rows** — one per field of `struct Config`
(`src/skygfx.h:316-916`), in declaration order. Regenerate after any `Config` field or INI
key changes; every cell is grep-derived from `src/`, nothing is from memory.

## How to read this

- **Key** — the INI key parsed by `readIniFile` (`src/core/main.cpp:3315`). `field (no INI key)`
  means the field exists in `Config` but no INI read in this tree targets it (menu/plumbing
  only). `key (field)` means the INI spelling differs from the struct member.
- **Default** — the default argument at the read site. `(self; 0 on fresh load)` means the read
  falls back to `c->field`, which is 0 on the first load because `Config configs[10]`
  (`main.cpp:71`) is zero-initialised — a bug class several comments in main.cpp document
  (`main.cpp:4013`, `4033`).
- **Consumer** — first non-plumbing `->field` / `.field` call sites in `src/`. `+N` = more files.
  `main.cpp`, `debugmenu_ui.cpp`, `presets.cpp` and `menu_inject.cpp` are excluded as plumbing;
  main.cpp's role as dispatcher is covered in *Vanilla reproducibility*.
- **Pipes** — pipe families implied by the consumer files. `vehicle(all)` / `building(all)` are
  shared callbacks serving every pipe selection; a key that only appears there cannot be
  attributed to one pipe without line-level branch work.
- **Legacy / Modern behavior** — `wired:` = an explicit legacy-pipe or modern-system consumer;
  `shared:` = only a shared file consumes it; `not wired` = no consumer.
- **Verdict** — `both` reaches legacy and modern/shared paths; `modern-only` only modern-system
  files; `legacy-only` only legacy pipe files; `none` no render consumer; `both?` only shared
  callbacks, so pipe support is unproven at line level.

`?` never means "guessed on": it marks a cell the source cannot attribute to one pipe without
following a branch a grep cannot resolve. The Pipes column names the file to inspect.

## Sources

| Source | Supplies |
|---|---|
| `src/skygfx.h:316-916` | field list/order, documented defaults |
| `src/core/main.cpp` `readIniFile` (3315-4599) | INI keys, defaults, clamps, `legacyIni` gates |
| `src/core/main.cpp:3354-3560` | pipeline/preset pipe locking |
| automated `[->.]field\b` grep over `src/**/*.{cpp,h}` | consumer file:line |
| `docs/artifacts/parity-off-evidence.md` | not present at generation time |

**Verdict counts (473):** `none` 247 · `both?` 171 · `both` 32 · `modern-only` 19 · `legacy-only` 4.
Of the 247 `none` rows, 176 are unreferenced outside `src/skygfx.h`; the rest are menu/plumbing only.

## Matrix

### 1 Core / pipeline selection

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `version (no INI key)` | ? | menu/plumbing only: src\core\main.cpp:5549 | none | not wired | not wired | none |
| `gamePreset (preset)` | -1 (PRESET_CUSTOM) | src\render\iv_mode.cpp:71 | GTAIV | wired: src\render\iv_mode.cpp:71 | not wired | legacy-only |
| `grassFixPlacement (fixGrassPlacement)` | 0 | menu/plumbing only: src\core\debugmenu_ui.cpp:294 | none | not wired | not wired | none |
| `sunGlare (doglare)` | -1 -> 0 | src\render\custom_mode.cpp:144, src\render\iv_mode.cpp:107 +4 | Custom(PBR), GTAIV, Mobile, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:107, src\render\mobile.cpp:95 | wired: src\render\custom_mode.cpp:144 | both |
| `pipeline` | PBR (non-legacy); -1 = legacy | src\entities\chars.cpp:1489, src\render\buildingPipe.cpp:416 +4 | peds, building(all), postfx, normalmap, RW-pipe | shared: src\entities\chars.cpp:1489 | shared: src\entities\chars.cpp:1489 | both? |
| `buildingPipe` | pipeline-mapped (3575-3577); legacy 0 (3579) | src\render\buildingPipe.cpp:457, src\render\custom_mode.cpp:70 +8 | building(all), Custom(PBR), GTAIV, Mobile, PC-patched, common, postfx, PS2, vehicle(all... | wired: src\render\iv_mode.cpp:65, src\render\mobile.cpp:63 | wired: src\render\custom_mode.cpp:70 | both |
| `tagsBuildingPipe (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:237 | none | not wired | not wired | none |
| `ps2ModulateBuilding` | config->ps2ModulateGlobal | src\render\buildingPipe.cpp:1266, src\render\custom_mode.cpp:75 +5 | building(all), Custom(PBR), GTAIV, Mobile, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:74, src\render\mobile.cpp:68 | wired: src\render\custom_mode.cpp:75 | both |
| `dualPassBuilding` | config->dualPassGlobal | src\render\buildingPipe.cpp:1363, src\render\custom_mode.cpp:78 +5 | building(all), Custom(PBR), GTAIV, Mobile, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:77, src\render\mobile.cpp:71 | wired: src\render\custom_mode.cpp:78 | both |

### 2 Building PBR env / reflection

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `bldEnvReflect` | 1 | src\render\buildingPipe.cpp:2588 | building(all) | shared: src\render\buildingPipe.cpp:2588 | shared: src\render\buildingPipe.cpp:2588 | both? |
| `bldSkyReflect` | 0.15f | src\render\buildingPipe.cpp:2640 | building(all) | shared: src\render\buildingPipe.cpp:2640 | shared: src\render\buildingPipe.cpp:2640 | both? |

### 3 Timecyc, grass, dual-pass

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `usePCTimecyc` | 0 | src\render\postfx.cpp:5031 | postfx | shared: src\render\postfx.cpp:5031 | shared: src\render\postfx.cpp:5031 | both? |
| `ps2ModulateGrass` | config->ps2ModulateGlobal | src\render\custom_mode.cpp:76, src\render\iv_mode.cpp:75 +4 | Custom(PBR), GTAIV, Mobile, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:75, src\render\mobile.cpp:69 | wired: src\render\custom_mode.cpp:76 | both |
| `grassAddAmbient` | 0 | menu/plumbing only: src\core\debugmenu_ui.cpp:249 | none | not wired | not wired | none |
| `grassBackfaceCull (backfaceCull)` | 1 | menu/plumbing only: src\core\debugmenu_ui.cpp:250 | none | not wired | not wired | none |
| `dualPassDefault` | config->dualPassGlobal | src\render\custom_mode.cpp:82, src\render\iv_mode.cpp:81 +4 | Custom(PBR), GTAIV, Mobile, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:81, src\render\mobile.cpp:75 | wired: src\render\custom_mode.cpp:82 | both |
| `dualPassGrass` | config->dualPassGlobal | src\render\custom_mode.cpp:81, src\render\iv_mode.cpp:80 +4 | Custom(PBR), GTAIV, Mobile, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:80, src\render\mobile.cpp:74 | wired: src\render\custom_mode.cpp:81 | both |
| `dualPassVehicle` | config->dualPassGlobal | src\render\custom_mode.cpp:79, src\render\iv_mode.cpp:78 +6 | Custom(PBR), GTAIV, Mobile, Neo, PC-patched, PS2, vehicle(all), Xbox | wired: src\render\iv_mode.cpp:78, src\render\mobile.cpp:72 | wired: src\render\custom_mode.cpp:79 | both |
| `dualPassPed` | config->dualPassGlobal | src\entities\chars.cpp:1499, src\render\custom_mode.cpp:80 +5 | peds, Custom(PBR), GTAIV, Mobile, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:79, src\render\mobile.cpp:73 | wired: src\render\custom_mode.cpp:80 | both |
| `vehiclePipe` | pipeline-mapped (3596-3598); legacy 0 (3600) | src\render\custom_mode.cpp:71, src\render\envmap.cpp:34 +9 | Custom(PBR), envmap, GTAIV, Mobile, Neo, PC-patched, common, postfx, PS2, vehicle(all),... | wired: src\render\iv_mode.cpp:66, src\render\mobile.cpp:64 | wired: src\render\custom_mode.cpp:71 | both |

### 4 Vehicle multipliers

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `neoShininessMult` | 1.0 | src\render\neoCarpipe.cpp:1040 | Neo | wired: src\render\neoCarpipe.cpp:1040 | not wired | legacy-only |
| `neoSpecularityMult` | 1.0 | src\render\neoCarpipe.cpp:1224 | Neo | wired: src\render\neoCarpipe.cpp:1224 | not wired | legacy-only |

### 5 Colour filter & vision effects

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `colorFilter` | PC (map default 3785); PBR forces Modern | src\render\custom_mode.cpp:72, src\render\iv_mode.cpp:67 +5 | Custom(PBR), GTAIV, Mobile, PC-patched, postfx, PS2, Xbox | wired: src\render\iv_mode.cpp:67, src\render\mobile.cpp:65 | wired: src\render\custom_mode.cpp:72 | both |
| `infraredVision` | PC (1) | src\render\custom_mode.cpp:88, src\render\iv_mode.cpp:87 +5 | Custom(PBR), GTAIV, Mobile, PC-patched, postfx, PS2, Xbox | wired: src\render\iv_mode.cpp:87, src\render\mobile.cpp:81 | wired: src\render\custom_mode.cpp:88 | both |
| `nightVision` | PC (1) | src\render\custom_mode.cpp:89, src\render\iv_mode.cpp:88 +5 | Custom(PBR), GTAIV, Mobile, PC-patched, postfx, PS2, Xbox | wired: src\render\iv_mode.cpp:88, src\render\mobile.cpp:82 | wired: src\render\custom_mode.cpp:89 | both |
| `grainFilter` | PC (1) | src\render\custom_mode.cpp:87, src\render\iv_mode.cpp:86 +5 | Custom(PBR), GTAIV, Mobile, PC-patched, postfx, PS2, Xbox | wired: src\render\iv_mode.cpp:86, src\render\mobile.cpp:80 | wired: src\render\custom_mode.cpp:87 | both |

### 6 Radiosity & trails

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `doRadiosity (no INI key)` | ? | src\render\custom_mode.cpp:85, src\render\iv_mode.cpp:84 +5 | Custom(PBR), GTAIV, Mobile, PC-patched, postfx, PS2, Xbox | wired: src\render\iv_mode.cpp:84, src\render\mobile.cpp:78 | wired: src\render\custom_mode.cpp:85 | both |
| `radiosityFilterPasses` | 2 | menu/plumbing only: src\core\debugmenu_ui.cpp:1910 | none | not wired | not wired | none |
| `radiosityRenderPasses` | 1 | menu/plumbing only: src\core\debugmenu_ui.cpp:1911 | none | not wired | not wired | none |
| `radiosityIntensity` | 0x23 | menu/plumbing only: src\core\debugmenu_ui.cpp:1912 | none | not wired | not wired | none |
| `blurLeft (offLeft)` | defaultColourLeftUOffset (4000 sentinel) | menu/plumbing only: src\core\debugmenu_ui.cpp:1929 | none | not wired | not wired | none |
| `blurRight (offRight)` | defaultColourRightUOffset (4000 sentinel) | menu/plumbing only: src\core\debugmenu_ui.cpp:1931 | none | not wired | not wired | none |
| `blurTop (offTop)` | defaultColourTopVOffset (4000 sentinel) | menu/plumbing only: src\core\debugmenu_ui.cpp:1930 | none | not wired | not wired | none |
| `blurBottom (offBottom)` | defaultColourBottomVOffset (4000 sentinel) | menu/plumbing only: src\core\debugmenu_ui.cpp:1932 | none | not wired | not wired | none |
| `vcsTrails` | 0 | src\render\postfx.cpp:2042 | postfx | shared: src\render\postfx.cpp:2042 | shared: src\render\postfx.cpp:2042 | both? |
| `trailsLimit` | 80 | src\render\postfx.cpp:1359 | postfx | shared: src\render\postfx.cpp:1359 | shared: src\render\postfx.cpp:1359 | both? |
| `trailsIntensity` | 38 | src\render\postfx.cpp:1360 | postfx | shared: src\render\postfx.cpp:1360 | shared: src\render\postfx.cpp:1360 | both? |
| `trailsResolution` | 1 | src\render\postfx.cpp:1407 | postfx | shared: src\render\postfx.cpp:1407 | shared: src\render\postfx.cpp:1407 | both? |

### 7 Shadows & ped toggles

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `pedShadows (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:251 | none | not wired | not wired | none |
| `stencilShadows (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:253 | none | not wired | not wired | none |
| `lightningIlluminatesWorld` | 0 | src\render\buildingPipe.cpp:355 | building(all) | shared: src\render\buildingPipe.cpp:355 | shared: src\render\buildingPipe.cpp:355 | both? |
| `neoWaterDrops` | -1 | src\render\custom_mode.cpp:145, src\render\iv_mode.cpp:108 +5 | Custom(PBR), GTAIV, Mobile, water-drops, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:108, src\render\mobile.cpp:96 | wired: src\render\custom_mode.cpp:145 | both |
| `neoBloodDrops` | 0 | src\render\neoWaterdrops.cpp:476 | water-drops | wired: src\render\neoWaterdrops.cpp:476 | not wired | legacy-only |
| `ps2Modulate (ps2ModulateGlobal)` | 0 | src\render\custom_mode.cpp:74, src\render\iv_mode.cpp:73 +4 | Custom(PBR), GTAIV, Mobile, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:73, src\render\mobile.cpp:67 | wired: src\render\custom_mode.cpp:74 | both |
| `dualPass (dualPassGlobal)` | 0 | src\render\custom_mode.cpp:77, src\render\iv_mode.cpp:76 +4 | Custom(PBR), GTAIV, Mobile, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:76, src\render\mobile.cpp:70 | wired: src\render\custom_mode.cpp:77 | both |

### 8 Hotkeys

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `keySwitch / keyReload (keys)` | ? (bindings) | src\render\postfx.cpp:4974 | postfx | shared: src\render\postfx.cpp:4974 | shared: src\render\postfx.cpp:4974 | both? |

### 9 YCbCr colour correction

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `YCbCrCorrection (bYCbCrFilter)` | 0 | menu/plumbing only: src\core\debugmenu_ui.cpp:320 | none | not wired | not wired | none |
| `lumaScale` | 219/255 | menu/plumbing only: src\core\debugmenu_ui.cpp:321 | none | not wired | not wired | none |
| `lumaOffset` | 16/255 | menu/plumbing only: src\core\debugmenu_ui.cpp:322 | none | not wired | not wired | none |
| `CbScale (cbScale)` | 1.23 | menu/plumbing only: src\core\debugmenu_ui.cpp:323 | none | not wired | not wired | none |
| `CbOffset (cbOffset)` | 0.0 | menu/plumbing only: src\core\debugmenu_ui.cpp:324 | none | not wired | not wired | none |
| `CrScale (crScale)` | 1.23 | menu/plumbing only: src\core\debugmenu_ui.cpp:325 | none | not wired | not wired | none |
| `CrOffset (crOffset)` | 0.0 | menu/plumbing only: src\core\debugmenu_ui.cpp:326 | none | not wired | not wired | none |
| `rgb1Mult` | 1.0f | src\render\postfx.cpp:5103 | postfx | shared: src\render\postfx.cpp:5103 | shared: src\render\postfx.cpp:5103 | both? |
| `rgb2Mult` | 1.0f | src\render\postfx.cpp:5107 | postfx | shared: src\render\postfx.cpp:5107 | shared: src\render\postfx.cpp:5107 | both? |
| `zwriteThreshold` | 128 | src\extras\texdb.cpp:251 | texdb | shared: src\extras\texdb.cpp:251 | shared: src\extras\texdb.cpp:251 | both? |
| `zwriteThresholdGrass` | 128 | menu/plumbing only: src\core\debugmenu_ui.cpp:306 | none | not wired | not wired | none |
| `zwriteThresholdPed` | 128 | src\entities\chars.cpp:1539 | peds | shared: src\entities\chars.cpp:1539 | shared: src\entities\chars.cpp:1539 | both? |
| `leedsShininessMult` | 1.0 | src\render\vehiclePipe.cpp:2139 | vehicle(all) | shared: src\render\vehiclePipe.cpp:2139 | shared: src\render\vehiclePipe.cpp:2139 | both? |
| `detailMaps` | (self; 0 on fresh load) | src\render\buildingPipe.cpp:1115, src\render\custom_mode.cpp:142 +5 | building(all), Custom(PBR), GTAIV, Mobile, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:105, src\render\mobile.cpp:93 | wired: src\render\custom_mode.cpp:142 | both |
| `stochasticTexturing (stochastic)` | (self) | src\extras\texdb.cpp:247, src\render\buildingPipe.cpp:1147 +6 | texdb, building(all), Custom(PBR), GTAIV, Mobile, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:106, src\render\mobile.cpp:94 | wired: src\render\custom_mode.cpp:143 | both |
| `envMapUseLODs` | 0 | menu/plumbing only: src\core\debugmenu_ui.cpp:248 | none | not wired | not wired | none |
| `envMapSize` | legacy ? 256 : c->envMapSize | src\render\custom_mode.cpp:146, src\render\envmap.cpp:33 +6 | Custom(PBR), envmap, GTAIV, Mobile, Neo, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:109, src\render\mobile.cpp:97 | wired: src\render\custom_mode.cpp:146 | both |
| `envMapFarClipMult` | legacy ? 1.0f : c->envMapFarClipMult | src\render\custom_mode.cpp:147, src\render\envmap.cpp:310 +5 | Custom(PBR), envmap, GTAIV, Mobile, PC-patched, PS2, Xbox | wired: src\render\iv_mode.cpp:110, src\render\mobile.cpp:98 | wired: src\render\custom_mode.cpp:147 | both |

### 10 Radiosity mode

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `radiosity` | Shader (1) | src\render\custom_mode.cpp:84, src\render\iv_mode.cpp:83 +5 | Custom(PBR), GTAIV, Mobile, PC-patched, postfx, PS2, Xbox | wired: src\render\iv_mode.cpp:83, src\render\mobile.cpp:77 | wired: src\render\custom_mode.cpp:84 | both |
| `coronaZtest` | -1 | src\render\coronaShield.cpp:587 | coronas | shared: src\render\coronaShield.cpp:587 | shared: src\render\coronaShield.cpp:587 | both? |

### 11 Sun corona

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `sunCoronaIntensity` | 0.4f | src\core\weather.cpp:302 | weather | shared: src\core\weather.cpp:302 | shared: src\core\weather.cpp:302 | both? |
| `sunCoreIntensity` | 0.6f | src\core\weather.cpp:303 | weather | shared: src\core\weather.cpp:303 | shared: src\core\weather.cpp:303 | both? |
| `sunStreakIntensity` | 0.5f | src\core\weather.cpp:305 | weather | shared: src\core\weather.cpp:305 | shared: src\core\weather.cpp:305 | both? |
| `sunStreakSize` | 0.6f | src\core\weather.cpp:306 | weather | shared: src\core\weather.cpp:306 | shared: src\core\weather.cpp:306 | both? |

### 12 Env-map / normal-map

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `envShininessMult` | 1.0 | src\render\custom_mode.cpp:148, src\render\vehiclePipe.cpp:2544 | Custom(PBR), vehicle(all) | shared: src\render\vehiclePipe.cpp:2544 | wired: src\render\custom_mode.cpp:148 | both? |
| `envSpecularityMult` | 1.0 | src\render\custom_mode.cpp:149, src\render\vehiclePipe.cpp:2545 | Custom(PBR), vehicle(all) | shared: src\render\vehiclePipe.cpp:2545 | wired: src\render\custom_mode.cpp:149 | both? |
| `envPower` | 20.0 | src\render\custom_mode.cpp:150, src\render\vehiclePipe.cpp:2543 | Custom(PBR), vehicle(all) | shared: src\render\vehiclePipe.cpp:2543 | wired: src\render\custom_mode.cpp:150 | both? |
| `envFresnel` | legacy ? 0.7f : 0.4f | src\render\custom_mode.cpp:154, src\render\vehiclePipe.cpp:2542 | Custom(PBR), vehicle(all) | shared: src\render\vehiclePipe.cpp:2542 | wired: src\render\custom_mode.cpp:154 | both? |

### 13 Normal maps

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `normalMapEnable` | 0 | src\rw\normalmap.cpp:464 | normalmap | shared: src\rw\normalmap.cpp:464 | shared: src\rw\normalmap.cpp:464 | both? |
| `normalMapIntensity` | 1.0f | src\render\custom_mode.cpp:129 | Custom(PBR) | not wired | wired: src\render\custom_mode.cpp:129 | modern-only |
| `normalMapPlayerOnly` | 1 | menu/plumbing only: src\core\debugmenu_ui.cpp:1781 | none | not wired | not wired | none |

### 14 SSS / skin / hair / vegetation

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `sssEnable` | legacy ? 0 : 1 | src\entities\chars.cpp:494 | peds | shared: src\entities\chars.cpp:494 | shared: src\entities\chars.cpp:494 | both? |
| `sssIntensity` | (self; 0 on fresh load) | menu/plumbing only: src\core\debugmenu_ui.cpp:1996 | none | not wired | not wired | none |
| `sssVegIntensity` | (self; 0 on fresh load) | menu/plumbing only: src\core\debugmenu_ui.cpp:1997 | none | not wired | not wired | none |
| `sssSkinIntensity` | (self; 0 on fresh load) | menu/plumbing only: src\core\debugmenu_ui.cpp:1998 | none | not wired | not wired | none |
| `sssClothIntensity` | (self; 0 on fresh load) | menu/plumbing only: src\core\debugmenu_ui.cpp:1999 | none | not wired | not wired | none |

### 15 SSAO

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `ssaoEnable` | (self; 0 on fresh load) | src\entities\chars.cpp:518, src\render\custom_mode.cpp:91 +7 | peds, Custom(PBR), GTAIV, Mobile, PC-patched, postfx, postfx-temporal, PS2, Xbox | wired: src\render\iv_mode.cpp:90, src\render\mobile.cpp:84 | wired: src\render\custom_mode.cpp:91, src\render\postfx_temporal.cpp:128 | both |
| `ssaoRadius` | (self; 0 on fresh load) | src\render\custom_mode.cpp:92, src\render\postfx.cpp:6384 | Custom(PBR), postfx | shared: src\render\postfx.cpp:6384 | wired: src\render\custom_mode.cpp:92 | both? |
| `ssaoPower` | (self; 0 on fresh load) | src\render\custom_mode.cpp:93, src\render\postfx.cpp:6385 | Custom(PBR), postfx | shared: src\render\postfx.cpp:6385 | wired: src\render\custom_mode.cpp:93 | both? |
| `ssaoKernelSize` | (self; 0 on fresh load) | src\render\custom_mode.cpp:94 | Custom(PBR) | not wired | wired: src\render\custom_mode.cpp:94 | modern-only |
| `ssaoSampleCount` | (self; 0 on fresh load) | src\render\custom_mode.cpp:95 | Custom(PBR) | not wired | wired: src\render\custom_mode.cpp:95 | modern-only |
| `ssaoTemporalEnable` | legacy ? 0 : 1 | src\render\postfx.cpp:6693, src\render\postfx_temporal.cpp:129 | postfx, postfx-temporal | shared: src\render\postfx.cpp:6693 | wired: src\render\postfx_temporal.cpp:129 | both? |
| `ssaoTemporalBlend` | 0.1f | src\render\postfx.cpp:6693 | postfx | shared: src\render\postfx.cpp:6693 | shared: src\render\postfx.cpp:6693 | both? |
| `ssaoBlurPasses` | 2 | src\render\postfx.cpp:6721, src\render\postfx_temporal.cpp:129 | postfx, postfx-temporal | shared: src\render\postfx.cpp:6721 | wired: src\render\postfx_temporal.cpp:129 | both? |
| `ssaoBlurRadius` | 3.0f | src\render\postfx.cpp:6744 | postfx | shared: src\render\postfx.cpp:6744 | shared: src\render\postfx.cpp:6744 | both? |
| `ssaoDepthThreshold` | 0.01f | src\render\postfx.cpp:6744 | postfx | shared: src\render\postfx.cpp:6744 | shared: src\render\postfx.cpp:6744 | both? |
| `depthPrepassEnable` | (self; 0 on fresh load) | src\render\buildingPipe.cpp:2724, src\render\depthPrepass.cpp:208 +1 | building(all), depth-prepass, postfx | shared: src\render\buildingPipe.cpp:2724 | wired: src\render\depthPrepass.cpp:208 | both? |

### 16 SMAA / motion blur

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `smaaEnable` | (self; 0 on fresh load) | src\render\custom_mode.cpp:96, src\render\iv_mode.cpp:91 +6 | Custom(PBR), GTAIV, Mobile, PC-patched, postfx, postfx-temporal, PS2, Xbox | wired: src\render\iv_mode.cpp:91, src\render\mobile.cpp:85 | wired: src\render\custom_mode.cpp:96, src\render\postfx_temporal.cpp:142 | both |
| `_reserved_smaaPreset (no INI key)` | ? | none | none | not wired | not wired | none |
| `_reserved_smaaPredication (no INI key)` | ? | none | none | not wired | not wired | none |
| `_reserved_smaaTemporal (no INI key)` | ? | none | none | not wired | not wired | none |
| `motionBlurEnable` | legacy ? 0 : c->motionBlurEnable | src\render\custom_mode.cpp:99, src\render\postfx.cpp:4906 +1 | Custom(PBR), postfx, postfx-temporal | shared: src\render\postfx.cpp:4906 | wired: src\render\custom_mode.cpp:99, src\render\postfx_temporal.cpp:292 | both? |
| `motionBlurStrength` | (self; 0 on fresh load) | src\render\custom_mode.cpp:100, src\render\postfx_temporal.cpp:710 | Custom(PBR), postfx-temporal | not wired | wired: src\render\custom_mode.cpp:100, src\render\postfx_temporal.cpp:710 | modern-only |
| `motionBlurRadial` | (self; 0 on fresh load) | src\render\custom_mode.cpp:101, src\render\postfx_temporal.cpp:783 | Custom(PBR), postfx-temporal | not wired | wired: src\render\custom_mode.cpp:101, src\render\postfx_temporal.cpp:783 | modern-only |
| `motionBlurSpeedFactor` | (self; 0 on fresh load) | src\render\custom_mode.cpp:102, src\render\postfx_temporal.cpp:785 | Custom(PBR), postfx-temporal | not wired | wired: src\render\custom_mode.cpp:102, src\render\postfx_temporal.cpp:785 | modern-only |
| `motionBlurCameraAware` | (self; 0 on fresh load) | src\render\custom_mode.cpp:103, src\render\postfx_temporal.cpp:703 | Custom(PBR), postfx-temporal | not wired | wired: src\render\custom_mode.cpp:103, src\render\postfx_temporal.cpp:703 | modern-only |

### 17 SSS post-process & screen effects

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `sssPostProcessEnable` | legacy ? 0 : c->sssPostProcessEnable | src\entities\chars.cpp:487, src\render\custom_mode.cpp:106 | peds, Custom(PBR) | shared: src\entities\chars.cpp:487 | wired: src\render\custom_mode.cpp:106 | both? |
| `sssPostProcessStrength` | (self; 0 on fresh load) | src\entities\chars.cpp:560, src\render\custom_mode.cpp:107 | peds, Custom(PBR) | shared: src\entities\chars.cpp:560 | wired: src\render\custom_mode.cpp:107 | both? |
| `sssPostProcessRadius` | (self; 0 on fresh load) | src\entities\chars.cpp:557, src\render\custom_mode.cpp:108 | peds, Custom(PBR) | shared: src\entities\chars.cpp:557 | wired: src\render\custom_mode.cpp:108 | both? |
| `sssPostProcessThreshold` | (self; 0 on fresh load) | menu/plumbing only: src\core\debugmenu_ui.cpp:2003 | none | not wired | not wired | none |
| `sssAmbientBoost` | 1.0f | src\entities\chars.cpp:565 | peds | shared: src\entities\chars.cpp:565 | shared: src\entities\chars.cpp:565 | both? |
| `skinEnhanceEnable` | legacy ? 0 : c->skinEnhanceEnable | src\entities\chars.cpp:488, src\render\custom_mode.cpp:111 | peds, Custom(PBR) | shared: src\entities\chars.cpp:488 | wired: src\render\custom_mode.cpp:111 | both? |
| `skinWrapFactor` | (self; 0 on fresh load) | src\render\custom_mode.cpp:112 | Custom(PBR) | not wired | wired: src\render\custom_mode.cpp:112 | modern-only |
| `skinSpecularPower` | (self; 0 on fresh load) | src\render\custom_mode.cpp:113 | Custom(PBR) | not wired | wired: src\render\custom_mode.cpp:113 | modern-only |
| `skinSpecularStrength` | (self; 0 on fresh load) | src\render\custom_mode.cpp:114 | Custom(PBR) | not wired | wired: src\render\custom_mode.cpp:114 | modern-only |
| `skinSSSStrength` | (self; 0 on fresh load) | src\entities\chars.cpp:570, src\render\custom_mode.cpp:115 | peds, Custom(PBR) | shared: src\entities\chars.cpp:570 | wired: src\render\custom_mode.cpp:115 | both? |
| `hairEnhanceEnable` | legacy ? 0 : c->hairEnhanceEnable | src\render\custom_mode.cpp:118 | Custom(PBR) | not wired | wired: src\render\custom_mode.cpp:118 | modern-only |
| `hairAnisotropicPower` | (self; 0 on fresh load) | src\render\custom_mode.cpp:119 | Custom(PBR) | not wired | wired: src\render\custom_mode.cpp:119 | modern-only |
| `hairAnisotropicStrength` | (self; 0 on fresh load) | src\render\custom_mode.cpp:120 | Custom(PBR) | not wired | wired: src\render\custom_mode.cpp:120 | modern-only |
| `hairSSSStrength` | (self; 0 on fresh load) | src\render\custom_mode.cpp:121 | Custom(PBR) | not wired | wired: src\render\custom_mode.cpp:121 | modern-only |
| `vegetationEnhanceEnable` | legacy ? 0 : c->vegetationEnhanceEnable | src\render\custom_mode.cpp:124 | Custom(PBR) | not wired | wired: src\render\custom_mode.cpp:124 | modern-only |
| `vegetationSSSStrength` | (self; 0 on fresh load) | src\render\custom_mode.cpp:125 | Custom(PBR) | not wired | wired: src\render\custom_mode.cpp:125 | modern-only |
| `vegetationAmbientBoost` | (self; 0 on fresh load) | src\render\custom_mode.cpp:126 | Custom(PBR) | not wired | wired: src\render\custom_mode.cpp:126 | modern-only |

### 18 GTA IV grade

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `ivMode` | (c->pipeline == PIPELINE_GTAIV) ? 1 : 0 | src\render\buildingPipe.cpp:1288, src\render\custom_mode.cpp:131 +7 | building(all), Custom(PBR), GTAIV, Mobile, PC-patched, postfx, PS2, vehicle(all), Xbox | wired: src\render\iv_mode.cpp:93, src\render\mobile.cpp:87 | wired: src\render\custom_mode.cpp:131 | both |
| `ivDesaturation` | (self; 0 on fresh load) | src\render\custom_mode.cpp:132, src\render\mobile.cpp:88 +4 | Custom(PBR), Mobile, PC-patched, postfx, PS2, Xbox | wired: src\render\mobile.cpp:88, src\render\pc_patched_mode.cpp:89 | wired: src\render\custom_mode.cpp:132 | both |
| `ivGamma` | (self; 0 on fresh load) | src\render\custom_mode.cpp:133, src\render\mobile.cpp:89 +4 | Custom(PBR), Mobile, PC-patched, postfx, PS2, Xbox | wired: src\render\mobile.cpp:89, src\render\pc_patched_mode.cpp:90 | wired: src\render\custom_mode.cpp:133 | both |
| `ivSaturation` | (self; 0 on fresh load) | src\render\custom_mode.cpp:134, src\render\iv_mode.cpp:102 | Custom(PBR), GTAIV | wired: src\render\iv_mode.cpp:102 | wired: src\render\custom_mode.cpp:134 | both |
| `ivCurves` | (self; 0 on fresh load) | src\render\custom_mode.cpp:135, src\render\iv_mode.cpp:103 | Custom(PBR), GTAIV | wired: src\render\iv_mode.cpp:103 | wired: src\render\custom_mode.cpp:135 | both |
| `ivVignetteIntensity` | (self; 0 on fresh load) | src\render\custom_mode.cpp:136, src\render\mobile.cpp:90 +4 | Custom(PBR), Mobile, PC-patched, postfx, PS2, Xbox | wired: src\render\mobile.cpp:90, src\render\pc_patched_mode.cpp:91 | wired: src\render\custom_mode.cpp:136 | both |
| `ivVignetteRadius` | (self; 0 on fresh load) | src\render\custom_mode.cpp:137, src\render\postfx.cpp:3699 | Custom(PBR), postfx | shared: src\render\postfx.cpp:3699 | wired: src\render\custom_mode.cpp:137 | both? |
| `ivVignetteContrast` | (self; 0 on fresh load) | src\render\custom_mode.cpp:138, src\render\postfx.cpp:3700 | Custom(PBR), postfx | shared: src\render\postfx.cpp:3700 | wired: src\render\custom_mode.cpp:138 | both? |
| `ivBloomIntensity` | (self; 0 on fresh load) | src\render\custom_mode.cpp:139, src\render\mobile.cpp:91 +4 | Custom(PBR), Mobile, PC-patched, postfx, PS2, Xbox | wired: src\render\mobile.cpp:91, src\render\pc_patched_mode.cpp:92 | wired: src\render\custom_mode.cpp:139 | both |
| `ivExposure` | (self; 0 on fresh load) | src\render\custom_mode.cpp:140, src\render\postfx.cpp:3698 | Custom(PBR), postfx | shared: src\render\postfx.cpp:3698 | wired: src\render\custom_mode.cpp:140 | both? |

### 19 Expanded weather/timecycle: sky

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `skyZenithR (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyZenithG (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyZenithB (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyZenithInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyZenithTransR (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyZenithTransG (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyZenithTransB (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyZenithTransInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyAzimuthEastR (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyAzimuthEastG (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyAzimuthEastB (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyAzimuthEastInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyAzimuthTransR (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyAzimuthTransG (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyAzimuthTransB (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyAzimuthTransInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyAzimuthWestR (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyAzimuthWestG (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyAzimuthWestB (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyAzimuthWestInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyPlaneR (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyPlaneG (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyPlaneB (no INI key)` | ? | none | none | not wired | not wired | none |
| `skyPlaneInten (no INI key)` | ? | none | none | not wired | not wired | none |

### 20 Sun

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `sunR (no INI key)` | ? | none | none | not wired | not wired | none |
| `sunG (no INI key)` | ? | none | none | not wired | not wired | none |
| `sunB (no INI key)` | ? | none | none | not wired | not wired | none |
| `sunDiscR (no INI key)` | ? | none | none | not wired | not wired | none |
| `sunDiscG (no INI key)` | ? | none | none | not wired | not wired | none |
| `sunDiscB (no INI key)` | ? | none | none | not wired | not wired | none |
| `sunDiscSize (no INI key)` | ? | none | none | not wired | not wired | none |
| `sunMiePhase (no INI key)` | ? | none | none | not wired | not wired | none |
| `sunMieScatter (no INI key)` | ? | none | none | not wired | not wired | none |
| `sunMieIntenMult (no INI key)` | ? | none | none | not wired | not wired | none |
| `sunInfluenceRadius (no INI key)` | ? | none | none | not wired | not wired | none |
| `sunScatterInten (no INI key)` | ? | none | none | not wired | not wired | none |

### 21 Moon & stars

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `moonR (no INI key)` | ? | none | none | not wired | not wired | none |
| `moonG (no INI key)` | ? | none | none | not wired | not wired | none |
| `moonB (no INI key)` | ? | none | none | not wired | not wired | none |
| `moonDiscSize (no INI key)` | ? | none | none | not wired | not wired | none |
| `moonInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `starsInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `moonInfluenceRadius (no INI key)` | ? | none | none | not wired | not wired | none |
| `moonScatterInten (no INI key)` | ? | none | none | not wired | not wired | none |

### 22 Clouds

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `cloudGenFreq (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudGenScale (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudGenThresh (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudGenSoftness (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudDensityMult (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudDensityBias (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudMidR (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudMidG (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudMidB (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudBaseR (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudBaseG (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudBaseB (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudBaseStrength (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudShadowR (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudShadowG (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudShadowB (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudShadowStrength (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudGenDensityOffset (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudOffset (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudOverallStrength (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudOverallColor (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudEdgeStrength (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudFadeout (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudHDR (no INI key)` | ? | none | none | not wired | not wired | none |
| `cloudDitherStrength (no INI key)` | ? | none | none | not wired | not wired | none |
| `smallCloudR (no INI key)` | ? | none | none | not wired | not wired | none |
| `smallCloudG (no INI key)` | ? | none | none | not wired | not wired | none |
| `smallCloudB (no INI key)` | ? | none | none | not wired | not wired | none |
| `smallCloudDetailStrength (no INI key)` | ? | none | none | not wired | not wired | none |
| `smallCloudDetailScale (no INI key)` | ? | none | none | not wired | not wired | none |
| `smallCloudDensityMult (no INI key)` | ? | none | none | not wired | not wired | none |
| `smallCloudDensityBias (no INI key)` | ? | none | none | not wired | not wired | none |

### 23 Light

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `lightDirR (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightDirG (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightDirB (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightDirMult (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightDirAmbR (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightDirAmbG (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightDirAmbB (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightDirAmbInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightDirAmbIntenMult (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightDirAmbBounce (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightAmbDownWrap (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightNatAmbDownR (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightNatAmbDownG (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightNatAmbDownB (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightNatAmbDownInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightNatAmbBaseR (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightNatAmbBaseG (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightNatAmbBaseB (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightNatAmbBaseInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightNatAmbBaseIntenMult (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifIntAmbDownR (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifIntAmbDownG (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifIntAmbDownB (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifIntAmbDownInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifIntAmbBaseR (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifIntAmbBaseG (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifIntAmbBaseB (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifIntAmbBaseInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifExtAmbDownR (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifExtAmbDownG (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifExtAmbDownB (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifExtAmbDownInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifExtAmbBaseR (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifExtAmbBaseG (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifExtAmbBaseB (no INI key)` | ? | none | none | not wired | not wired | none |
| `lightArtifExtAmbBaseInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `pedLightR (no INI key)` | ? | none | none | not wired | not wired | none |
| `pedLightG (no INI key)` | ? | none | none | not wired | not wired | none |
| `pedLightB (no INI key)` | ? | none | none | not wired | not wired | none |
| `pedLightMult (no INI key)` | ? | none | none | not wired | not wired | none |
| `pedLightDirX (no INI key)` | ? | none | none | not wired | not wired | none |
| `pedLightDirY (no INI key)` | ? | none | none | not wired | not wired | none |
| `pedLightDirZ (no INI key)` | ? | none | none | not wired | not wired | none |

### 24 PostFX

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `postfxExposure (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxExposureMin (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxExposureMax (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxBrightPassThreshWidth (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxBrightPassThresh (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxIntensityBloom (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxCorrectR (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxCorrectG (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxCorrectB (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxCorrectCutoff (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxShiftR (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxShiftG (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxShiftB (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxShiftCutoff (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxDesaturation (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxNoise (no INI key)` | ? | none | none | not wired | not wired | none |
| `postfxNoiseSize (no INI key)` | ? | none | none | not wired | not wired | none |

### 25 Vignette / grading / lens

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `vignetteIntensity (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:1936 | none | not wired | not wired | none |
| `vignetteRadius (no INI key)` | ? | none | none | not wired | not wired | none |
| `vignetteContrast (no INI key)` | ? | none | none | not wired | not wired | none |
| `vignetteR (no INI key)` | ? | none | none | not wired | not wired | none |
| `vignetteG (no INI key)` | ? | none | none | not wired | not wired | none |
| `vignetteB (no INI key)` | ? | none | none | not wired | not wired | none |
| `gradTopR (no INI key)` | ? | none | none | not wired | not wired | none |
| `gradTopG (no INI key)` | ? | none | none | not wired | not wired | none |
| `gradTopB (no INI key)` | ? | none | none | not wired | not wired | none |
| `gradMidR (no INI key)` | ? | none | none | not wired | not wired | none |
| `gradMidG (no INI key)` | ? | none | none | not wired | not wired | none |
| `gradMidB (no INI key)` | ? | none | none | not wired | not wired | none |
| `gradBotR (no INI key)` | ? | none | none | not wired | not wired | none |
| `gradBotG (no INI key)` | ? | none | none | not wired | not wired | none |
| `gradBotB (no INI key)` | ? | none | none | not wired | not wired | none |
| `gradMidpoint (no INI key)` | ? | none | none | not wired | not wired | none |
| `gradTopMidMidpoint (no INI key)` | ? | none | none | not wired | not wired | none |
| `gradMidBotMidpoint (no INI key)` | ? | none | none | not wired | not wired | none |
| `lensDistortionCoeff (no INI key)` | ? | none | none | not wired | not wired | none |
| `lensDistortionCubeCoeff (no INI key)` | ? | none | none | not wired | not wired | none |
| `lensChromaticAberrationCoeff (no INI key)` | ? | none | none | not wired | not wired | none |
| `lensChromaticAberrationCubeCoeff (no INI key)` | ? | none | none | not wired | not wired | none |
| `lensArtefactsInten (no INI key)` | ? | none | none | not wired | not wired | none |
| `lensArtefactsIntenMinExp (no INI key)` | ? | none | none | not wired | not wired | none |
| `lensArtefactsIntenMaxExp (no INI key)` | ? | none | none | not wired | not wired | none |

### 26 Water

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `waterReflectionFarClip` | 1000.0f | menu/plumbing only: src\core\debugmenu_ui.cpp:2378 | none | not wired | not wired | none |
| `waterParallaxEnable` | legacy ? 0 : 1 | src\render\waterPipe.cpp:2009 | water | shared: src\render\waterPipe.cpp:2009 | shared: src\render\waterPipe.cpp:2009 | both? |
| `waterParallaxScale` | 1.0f | src\render\waterPipe.cpp:1795 | water | shared: src\render\waterPipe.cpp:1795 | shared: src\render\waterPipe.cpp:1795 | both? |
| `waterNormalStrength` | 1.0f | src\render\waterPipe.cpp:1744 | water | shared: src\render\waterPipe.cpp:1744 | shared: src\render\waterPipe.cpp:1744 | both? |
| `waterFresnelPower` | 5.0f | src\render\waterPipe.cpp:1745 | water | shared: src\render\waterPipe.cpp:1745 | shared: src\render\waterPipe.cpp:1745 | both? |
| `waterSpecularPower` | 512.0f | src\render\waterPipe.cpp:1713 | water | shared: src\render\waterPipe.cpp:1713 | shared: src\render\waterPipe.cpp:1713 | both? |
| `waterSpecularIntensity` | 1.0f | src\render\waterPipe.cpp:1714 | water | shared: src\render\waterPipe.cpp:1714 | shared: src\render\waterPipe.cpp:1714 | both? |
| `waterUnderwaterFog` | 1.0f | menu/plumbing only: src\core\debugmenu_ui.cpp:2038 | none | not wired | not wired | none |
| `waterFoamThreshold` | 0.6f | src\render\waterPipe.cpp:1738 | water | shared: src\render\waterPipe.cpp:1738 | shared: src\render\waterPipe.cpp:1738 | both? |
| `waterFoamSoftness` | 0.2f | src\render\waterPipe.cpp:1739 | water | shared: src\render\waterPipe.cpp:1739 | shared: src\render\waterPipe.cpp:1739 | both? |
| `waterShallowR` | 0.13f | src\render\waterPipe.cpp:1696 | water | shared: src\render\waterPipe.cpp:1696 | shared: src\render\waterPipe.cpp:1696 | both? |
| `waterShallowG` | 0.45f | src\render\waterPipe.cpp:1697 | water | shared: src\render\waterPipe.cpp:1697 | shared: src\render\waterPipe.cpp:1697 | both? |
| `waterShallowB` | 0.55f | src\render\waterPipe.cpp:1698 | water | shared: src\render\waterPipe.cpp:1698 | shared: src\render\waterPipe.cpp:1698 | both? |
| `waterDeepR` | 0.01f | src\render\waterPipe.cpp:1699 | water | shared: src\render\waterPipe.cpp:1699 | shared: src\render\waterPipe.cpp:1699 | both? |
| `waterDeepG` | 0.03f | src\render\waterPipe.cpp:1700 | water | shared: src\render\waterPipe.cpp:1700 | shared: src\render\waterPipe.cpp:1700 | both? |
| `waterDeepB` | 0.08f | src\render\waterPipe.cpp:1701 | water | shared: src\render\waterPipe.cpp:1701 | shared: src\render\waterPipe.cpp:1701 | both? |
| `waterTileScale` | 1.0f | src\render\waterPipe.cpp:1744 | water | shared: src\render\waterPipe.cpp:1744 | shared: src\render\waterPipe.cpp:1744 | both? |
| `waterShoreFade` | 2.0f | src\render\waterPipe.cpp:1753 | water | shared: src\render\waterPipe.cpp:1753 | shared: src\render\waterPipe.cpp:1753 | both? |
| `waterTranslucency` | 1.0f | src\render\waterPipe.cpp:1755 | water | shared: src\render\waterPipe.cpp:1755 | shared: src\render\waterPipe.cpp:1755 | both? |
| `waterReflectionStrength` | 0.55f | src\render\waterPipe.cpp:1715 | water | shared: src\render\waterPipe.cpp:1715 | shared: src\render\waterPipe.cpp:1715 | both? |
| `waterUseTimecycle` | 1 | src\render\waterPipe.cpp:1428 | water | shared: src\render\waterPipe.cpp:1428 | shared: src\render\waterPipe.cpp:1428 | both? |
| `waterStyle` | Xbox (0) | src\render\waterPipe.cpp:51 | water | shared: src\render\waterPipe.cpp:51 | shared: src\render\waterPipe.cpp:51 | both? |
| `waterQuality` | 3 | src\render\waterPipe.cpp:2018 | water | shared: src\render\waterPipe.cpp:2018 | shared: src\render\waterPipe.cpp:2018 | both? |
| `waterWaveHeight` | 0.0f | src\render\waterPipe.cpp:1600 | water | shared: src\render\waterPipe.cpp:1600 | shared: src\render\waterPipe.cpp:1600 | both? |
| `waterWaveScale` | 1.0f | src\render\waterPipe.cpp:1601 | water | shared: src\render\waterPipe.cpp:1601 | shared: src\render\waterPipe.cpp:1601 | both? |
| `waterWaveSpeed` | 1.0f | src\render\waterPipe.cpp:1602 | water | shared: src\render\waterPipe.cpp:1602 | shared: src\render\waterPipe.cpp:1602 | both? |
| `waterWaveLength` | 34.0f | src\render\waterPipe.cpp:1603 | water | shared: src\render\waterPipe.cpp:1603 | shared: src\render\waterPipe.cpp:1603 | both? |
| `waterWaveRate` | 1.0f | src\render\waterPipe.cpp:1604 | water | shared: src\render\waterPipe.cpp:1604 | shared: src\render\waterPipe.cpp:1604 | both? |
| `waterOverrides` | 0 (mask; only keys present set bits) | src\render\waterPipe.cpp:1427 | water | shared: src\render\waterPipe.cpp:1427 | shared: src\render\waterPipe.cpp:1427 | both? |

### 27 Weather cycle & debug menu

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `currentWeatherType (no INI key)` | ? | none | none | not wired | not wired | none |
| `weatherTransition (no INI key)` | ? | none | none | not wired | not wired | none |
| `weatherCycleEnabled (no INI key)` | ? | none | none | not wired | not wired | none |
| `timecycleOverrideHour (no INI key)` | ? | none | none | not wired | not wired | none |
| `timecycleOverrideEnabled (no INI key)` | ? | none | none | not wired | not wired | none |
| `debugMenuOpen (no INI key)` | ? | src\render\postfx.cpp:5400 | postfx | shared: src\render\postfx.cpp:5400 | shared: src\render\postfx.cpp:5400 | both? |

### 28 Unified pipeline constants

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `unifiedEnable (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:383 | none | not wired | not wired | none |
| `unifiedVersion (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:442 | none | not wired | not wired | none |
| `unifiedSatBoost (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:396 | none | not wired | not wired | none |
| `unifiedIblTintStrength (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:396 | none | not wired | not wired | none |
| `unifiedSsaoNoiseScale (no INI key)` | ? | none | none | not wired | not wired | none |
| `unifiedShadowSoftness (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:400 | none | not wired | not wired | none |
| `unifiedCloudShadowStr (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:401 | none | not wired | not wired | none |
| `unifiedSunShadowStr (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:402 | none | not wired | not wired | none |
| `unifiedVertexAOBoost (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:407 | none | not wired | not wired | none |
| `unifiedDayReduction (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:403 | none | not wired | not wired | none |
| `unifiedPointLightOverride (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:407 | none | not wired | not wired | none |
| `unifiedSmaaThreshold (no INI key)` | ? | none | none | not wired | not wired | none |
| `unifiedSmaaCornerRounding (no INI key)` | ? | none | none | not wired | not wired | none |
| `unifiedSmaaMaxSearchSteps (no INI key)` | ? | none | none | not wired | not wired | none |
| `unifiedShowMenu (no INI key)` | ? | none | none | not wired | not wired | none |
| `unifiedShowOverlay (no INI key)` | ? | none | none | not wired | not wired | none |
| `unifiedDebugOcclusion (no INI key)` | ? | none | none | not wired | not wired | none |
| `unifiedEnablePrePass (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:411 | none | not wired | not wired | none |
| `unifiedEnableEdgeDetect (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:412 | none | not wired | not wired | none |
| `unifiedEnableOcclusion (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:413 | none | not wired | not wired | none |
| `unifiedEnableStoredShadows (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:419 | none | not wired | not wired | none |
| `unifiedEnableCloudShadows (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:420 | none | not wired | not wired | none |
| `unifiedEnableSunShadows (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:421 | none | not wired | not wired | none |
| `unifiedEnableTimeOfDay (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:422 | none | not wired | not wired | none |
| `unifiedEnableVertexAO (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:427 | none | not wired | not wired | none |
| `unifiedEnablePointLightOverride (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:428 | none | not wired | not wired | none |
| `unifiedEnablePostPass (no INI key)` | ? | none | none | not wired | not wired | none |
| `unifiedEnableIBL (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:429 | none | not wired | not wired | none |
| `unifiedEnableIBLTint (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:430 | none | not wired | not wired | none |
| `unifiedEnableSurfaceWeights (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:435 | none | not wired | not wired | none |
| `unifiedEnableGrading (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:436 | none | not wired | not wired | none |
| `unifiedEnableGamma (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:437 | none | not wired | not wired | none |

### 29 Buffers, pipe chain, debug toggles

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `normalBufferEnable` | legacy ? 0 : 1 | src\render\postfx.cpp:839 | postfx | shared: src\render\postfx.cpp:839 | shared: src\render\postfx.cpp:839 | both? |
| `pipeChainEnable` | 0 | src\render\postfx.cpp:839 | postfx | shared: src\render\postfx.cpp:839 | shared: src\render\postfx.cpp:839 | both? |
| `pipeChainIntensity` | 0.3f | src\render\postfx.cpp:7855 | postfx | shared: src\render\postfx.cpp:7855 | shared: src\render\postfx.cpp:7855 | both? |
| `colorFilterEnable` | 1 | src\render\postfx.cpp:3661 | postfx | shared: src\render\postfx.cpp:3661 | shared: src\render\postfx.cpp:3661 | both? |
| `radiosityEnable` | legacy ? 1 : 0 | src\render\postfx.cpp:2024 | postfx | shared: src\render\postfx.cpp:2024 | shared: src\render\postfx.cpp:2024 | both? |
| `grainEnable` | 1 | src\render\postfx.cpp:3164 | postfx | shared: src\render\postfx.cpp:3164 | shared: src\render\postfx.cpp:3164 | both? |
| `pipelineOverride` | -1 | src\render\postfx.cpp:4899 | postfx | shared: src\render\postfx.cpp:4899 | shared: src\render\postfx.cpp:4899 | both? |
| `postfxDumpDebug` | 0 | src\render\postfx.cpp:383 | postfx | shared: src\render\postfx.cpp:383 | shared: src\render\postfx.cpp:383 | both? |

### 30 Atmosphere (height fog, god rays)

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `heightFogEnable` | legacy ? 0 : c->heightFogEnable | src\render\postfx.cpp:9167 | postfx | shared: src\render\postfx.cpp:9167 | shared: src\render\postfx.cpp:9167 | both? |
| `heightFogDensity` | (self; 0 on fresh load) | src\render\postfx.cpp:9203 | postfx | shared: src\render\postfx.cpp:9203 | shared: src\render\postfx.cpp:9203 | both? |
| `heightFogHeightFalloff` | (self; 0 on fresh load) | src\render\postfx.cpp:9206 | postfx | shared: src\render\postfx.cpp:9206 | shared: src\render\postfx.cpp:9206 | both? |
| `heightFogStartHeight` | (self; 0 on fresh load) | src\render\postfx.cpp:9231 | postfx | shared: src\render\postfx.cpp:9231 | shared: src\render\postfx.cpp:9231 | both? |
| `heightFogR` | (self; 0 on fresh load) | src\render\postfx.cpp:9222 | postfx | shared: src\render\postfx.cpp:9222 | shared: src\render\postfx.cpp:9222 | both? |
| `heightFogG` | (self; 0 on fresh load) | src\render\postfx.cpp:9222 | postfx | shared: src\render\postfx.cpp:9222 | shared: src\render\postfx.cpp:9222 | both? |
| `heightFogB` | (self; 0 on fresh load) | src\render\postfx.cpp:9222 | postfx | shared: src\render\postfx.cpp:9222 | shared: src\render\postfx.cpp:9222 | both? |
| `heightFogTimecycleScale` | (self; 0 on fresh load) | src\render\postfx.cpp:9209 | postfx | shared: src\render\postfx.cpp:9209 | shared: src\render\postfx.cpp:9209 | both? |
| `godRaysEnable` | legacy ? 0 : c->godRaysEnable | src\render\postfx.cpp:9405 | postfx | shared: src\render\postfx.cpp:9405 | shared: src\render\postfx.cpp:9405 | both? |
| `godRaysExposure` | (self; 0 on fresh load) | src\render\postfx.cpp:9471 | postfx | shared: src\render\postfx.cpp:9471 | shared: src\render\postfx.cpp:9471 | both? |
| `godRaysDecay` | (self; 0 on fresh load) | src\render\postfx.cpp:9472 | postfx | shared: src\render\postfx.cpp:9472 | shared: src\render\postfx.cpp:9472 | both? |
| `godRaysDensity` | (self; 0 on fresh load) | src\render\postfx.cpp:9513 | postfx | shared: src\render\postfx.cpp:9513 | shared: src\render\postfx.cpp:9513 | both? |
| `godRaysWeight` | (self; 0 on fresh load) | src\render\postfx.cpp:9514 | postfx | shared: src\render\postfx.cpp:9514 | shared: src\render\postfx.cpp:9514 | both? |
| `godRaysNumSamples` | (self; 0 on fresh load) | src\render\postfx.cpp:9523 | postfx | shared: src\render\postfx.cpp:9523 | shared: src\render\postfx.cpp:9523 | both? |

### 31 Velocity / Forward+ / ragdoll / PBR clamps

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `velocityBufferEnable` | legacy ? 0 : 1 | src\render\postfx.cpp:8889, src\render\postfx_temporal.cpp:142 | postfx, postfx-temporal | shared: src\render\postfx.cpp:8889 | wired: src\render\postfx_temporal.cpp:142 | both? |
| `forwardPlusEnable` | legacy ? 0 : 1 | src\render\buildingPipe.cpp:1238, src\render\forwardplus.cpp:642 | building(all), Forward+ | shared: src\render\buildingPipe.cpp:1238 | wired: src\render\forwardplus.cpp:642 | both? |
| `ragdollEnable` | legacy ? 0 : 1 | menu/plumbing only: src\core\debugmenu_ui.cpp:1714 | none | not wired | not wired | none |
| `pbrAmbientFloor` | 0.0f | src\render\buildingPipe.cpp:290, src\render\pipelinecommon.cpp:305 | building(all), common | shared: src\render\buildingPipe.cpp:290 | shared: src\render\buildingPipe.cpp:290 | both? |
| `tonemapBlackLift` | 0.0f | src\render\postfx.cpp:2600 | postfx | shared: src\render\postfx.cpp:2600 | shared: src\render\postfx.cpp:2600 | both? |

### 32 PBR vehicle layers & reflection model

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `vehPBRLayers` | 255 | src\render\vehiclePipe.cpp:3475 | vehicle(all) | shared: src\render\vehiclePipe.cpp:3475 | shared: src\render\vehiclePipe.cpp:3475 | both? |
| `vehPrelightFallback` | 0.15f | src\render\vehiclePipe.cpp:1352 | vehicle(all) | shared: src\render\vehiclePipe.cpp:1352 | shared: src\render\vehiclePipe.cpp:1352 | both? |

### 33 Modern vehicle reflection terms

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `vehEnvFallback` | 1 | src\render\vehiclePipe.cpp:2764 | vehicle(all) | shared: src\render\vehiclePipe.cpp:2764 | shared: src\render\vehiclePipe.cpp:2764 | both? |
| `vehEnvStrengthMode` | 1 | src\render\vehiclePipe.cpp:2763 | vehicle(all) | shared: src\render\vehiclePipe.cpp:2763 | shared: src\render\vehiclePipe.cpp:2763 | both? |
| `vehEnvMask` | 1 | src\render\vehiclePipe.cpp:2765 | vehicle(all) | shared: src\render\vehiclePipe.cpp:2765 | shared: src\render\vehiclePipe.cpp:2765 | both? |
| `vehWetEnv` | 1 | src\render\vehiclePipe.cpp:2766 | vehicle(all) | shared: src\render\vehiclePipe.cpp:2766 | shared: src\render\vehiclePipe.cpp:2766 | both? |
| `vehEnvGlint` | 0.0f | src\render\vehiclePipe.cpp:2761 | vehicle(all) | shared: src\render\vehiclePipe.cpp:2761 | shared: src\render\vehiclePipe.cpp:2761 | both? |
| `vehEnvIntensity` | legacy ? 0.4f : 1.0f | src\render\custom_mode.cpp:155, src\render\vehiclePipe.cpp:2754 | Custom(PBR), vehicle(all) | shared: src\render\vehiclePipe.cpp:2754 | wired: src\render\custom_mode.cpp:155 | both? |
| `vehChromeEnvThreshold` | 0.0f | src\render\custom_mode.cpp:157, src\render\vehiclePipe.cpp:2767 | Custom(PBR), vehicle(all) | shared: src\render\vehiclePipe.cpp:2767 | wired: src\render\custom_mode.cpp:157 | both? |
| `vehAutoChrome` | 1 | src\extras\veh_shaders.cpp:469 | vehicle | shared: src\extras\veh_shaders.cpp:469 | shared: src\extras\veh_shaders.cpp:469 | both? |
| `chromeF0` | 0.56f | src\render\vehiclePipe.cpp:2555 | vehicle(all) | shared: src\render\vehiclePipe.cpp:2555 | shared: src\render\vehiclePipe.cpp:2555 | both? |
| `chromeGloss` | 0.90f | src\render\vehiclePipe.cpp:2556 | vehicle(all) | shared: src\render\vehiclePipe.cpp:2556 | shared: src\render\vehiclePipe.cpp:2556 | both? |
| `chromeMetallic` | 1.0f | src\render\vehiclePipe.cpp:2557 | vehicle(all) | shared: src\render\vehiclePipe.cpp:2557 | shared: src\render\vehiclePipe.cpp:2557 | both? |
| `chromeEnvBoost` | 1.0f | src\render\vehiclePipe.cpp:2541 | vehicle(all) | shared: src\render\vehiclePipe.cpp:2541 | shared: src\render\vehiclePipe.cpp:2541 | both? |
| `chromeClearcoat` | 0.6f | src\render\vehiclePipe.cpp:2549 | vehicle(all) | shared: src\render\vehiclePipe.cpp:2549 | shared: src\render\vehiclePipe.cpp:2549 | both? |

### 34 Tonemap

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `tonemapAutoExposure` | legacy ? 0 : 1 | src\render\custom_mode.cpp:158, src\render\postfx.cpp:2435 | Custom(PBR), postfx | shared: src\render\postfx.cpp:2435 | wired: src\render\custom_mode.cpp:158 | both? |
| `tonemapAdaptSpeed` | 0.12f | src\render\custom_mode.cpp:159, src\render\postfx.cpp:2436 | Custom(PBR), postfx | shared: src\render\postfx.cpp:2436 | wired: src\render\custom_mode.cpp:159 | both? |
| `tonemapKeyStrength` | 1.0f | src\render\custom_mode.cpp:160, src\render\postfx.cpp:2737 | Custom(PBR), postfx | shared: src\render\postfx.cpp:2737 | wired: src\render\custom_mode.cpp:160 | both? |
| `tonemapMinExposure` | 0.5f | src\render\custom_mode.cpp:161, src\render\postfx.cpp:2549 | Custom(PBR), postfx | shared: src\render\postfx.cpp:2549 | wired: src\render\custom_mode.cpp:161 | both? |
| `tonemapMaxExposure` | 1.0f | src\render\custom_mode.cpp:164, src\render\postfx.cpp:2614 | Custom(PBR), postfx | shared: src\render\postfx.cpp:2614 | wired: src\render\custom_mode.cpp:164 | both? |
| `tonemapCurveLows` | 0.0f | src\render\postfx.cpp:2770 | postfx | shared: src\render\postfx.cpp:2770 | shared: src\render\postfx.cpp:2770 | both? |
| `tonemapCurveHighs` | 0.0f | src\render\postfx.cpp:2771 | postfx | shared: src\render\postfx.cpp:2771 | shared: src\render\postfx.cpp:2771 | both? |
| `tonemapCurveMid` | 0.5f | src\render\postfx.cpp:2772 | postfx | shared: src\render\postfx.cpp:2772 | shared: src\render\postfx.cpp:2772 | both? |

### 35 Ambient

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `pbrIblAmbientWeight` | 0.5f | src\render\buildingPipe.cpp:2342, src\render\custom_mode.cpp:156 +1 | building(all), Custom(PBR), vehicle(all) | shared: src\render\buildingPipe.cpp:2342 | wired: src\render\custom_mode.cpp:156 | both? |

### 36 Ambient clamp / legacy gate

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `ambientNightClamp` | legacy ? 0 : 1 | src\render\pipelinecommon.cpp:166 | common | shared: src\render\pipelinecommon.cpp:166 | shared: src\render\pipelinecommon.cpp:166 | both? |
| `legacyCompat (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:2370 | none | not wired | not wired | none |

### 37 Backported debug-menu surface

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `altTimecycEnable` | 0 | src\core\weather.cpp:485 | weather | shared: src\core\weather.cpp:485 | shared: src\core\weather.cpp:485 | both? |
| `ambientFloor (no INI key)` | 0.10f | src\render\buildingPipe.cpp:291, src\render\pipelinecommon.cpp:278 | building(all), common | shared: src\render\buildingPipe.cpp:291 | shared: src\render\buildingPipe.cpp:291 | both? |
| `ambientClampEnable (no INI key)` | 0 | src\render\pipelinecommon.cpp:166 | common | shared: src\render\pipelinecommon.cpp:166 | shared: src\render\pipelinecommon.cpp:166 | both? |
| `ambientMult (no INI key)` | 1.0f | menu/plumbing only: src\core\debugmenu_ui.cpp:1719 | none | not wired | not wired | none |

### 38 Aliased legacy keys

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `noiseDetail (aliases stochasticTexturing, stochastic) (noiseDetail)` | (self) | src\render\utilitynoise.cpp:306 | noise | not wired | wired: src\render\utilitynoise.cpp:306 | modern-only |

### 39 Ped / effects lane

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `transparencyEnable (no INI key)` | 0 | src\render\transparency.cpp:261, src\render\transparency.h:37 | transparency | shared: src\render\transparency.cpp:261 | shared: src\render\transparency.cpp:261 | both? |
| `pedOpaqueContract` | 1 | src\entities\chars.cpp:1230 | peds | shared: src\entities\chars.cpp:1230 | shared: src\entities\chars.cpp:1230 | both? |
| `pedCullMode` | -1 | src\entities\chars.cpp:1245 | peds | shared: src\entities\chars.cpp:1245 | shared: src\entities\chars.cpp:1245 | both? |
| `pedAlphaTestEnable` | 1 | src\entities\chars.cpp:1231 | peds | shared: src\entities\chars.cpp:1231 | shared: src\entities\chars.cpp:1231 | both? |
| `pedTexResync` | 1 | src\entities\chars.cpp:1141 | peds | shared: src\entities\chars.cpp:1141 | shared: src\entities\chars.cpp:1141 | both? |
| `moonMaskAlpha` | 1 | menu/plumbing only: src\core\debugmenu_ui.cpp:1680 | none | not wired | not wired | none |
| `skidmarkAlphaFix` | 1 | menu/plumbing only: src\core\debugmenu_ui.cpp:1683 | none | not wired | not wired | none |

### 40 Diagnostics

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `diagLevel` | 0 | src\core\diagnostics.cpp:537, src\core\diagnostics.h:86 +2 | diagnostics, building(all), postfx | shared: src\core\diagnostics.cpp:537 | shared: src\core\diagnostics.cpp:537 | both? |

### 41 State-integrity lane

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `texAlphaClassify (no INI key)` | 1 | src\render\buildingPipe.cpp:2496, src\render\vehiclePipe.cpp:3923 | building(all), vehicle(all) | shared: src\render\buildingPipe.cpp:2496 | shared: src\render\buildingPipe.cpp:2496 | both? |
| `stateBaselineEnable (no INI key)` | 1 | src\render\postfx.cpp:5505 | postfx | shared: src\render\postfx.cpp:5505 | shared: src\render\postfx.cpp:5505 | both? |
| `defaultCbShaderHygiene (no INI key)` | 1 | menu/plumbing only: src\core\debugmenu_ui.cpp:1628 | none | not wired | not wired | none |
| `spriteStateShield` | 1 | src\render\coronaShield.cpp:213 | coronas | shared: src\render\coronaShield.cpp:213 | shared: src\render\coronaShield.cpp:213 | both? |
| `coronaBlendShield` | 1 | src\render\coronaShield.cpp:177 | coronas | shared: src\render\coronaShield.cpp:177 | shared: src\render\coronaShield.cpp:177 | both? |
| `spriteFlushShield` | 1 | src\render\spriteFlushShield.cpp:588, src\render\spriteFlushShield.h:145 | sprites, spriteFlushShield | shared: src\render\spriteFlushShield.cpp:588 | shared: src\render\spriteFlushShield.cpp:588 | both? |
| `effectsAlphaBlock` | 1 | menu/plumbing only: src\core\debugmenu_ui.cpp:1670 | none | not wired | not wired | none |
| `camRasterRepair` | 1 | menu/plumbing only: src\core\debugmenu_ui.cpp:1676 | none | not wired | not wired | none |
| `shadowContractEnable` | 0 | src\render\shadowContract.cpp:124, src\render\shadowContract.h:33 | shadows, shadowContract | shared: src\render\shadowContract.cpp:124 | shared: src\render\shadowContract.cpp:124 | both? |

### 42 Cloud sub-fixes

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `cloudNoiseFix` | 1 | menu/plumbing only: src\core\debugmenu_ui.cpp:1636 | none | not wired | not wired | none |
| `cloudFilterFix (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:1638 | none | not wired | not wired | none |
| `cloudAlphaFix (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:1640 | none | not wired | not wired | none |
| `cloudFogFix (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:1642 | none | not wired | not wired | none |
| `cloudStage0Fix (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:1644 | none | not wired | not wired | none |
| `cloudZFix (no INI key)` | ? | menu/plumbing only: src\core\debugmenu_ui.cpp:1646 | none | not wired | not wired | none |

### 43 Building PBR / pipe chain / mirrors

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `buildingPBRWetGGX (no INI key)` | ? | src\render\buildingPipe.cpp:2194 | building(all) | shared: src\render\buildingPipe.cpp:2194 | shared: src\render\buildingPipe.cpp:2194 | both? |
| `pipeChainReflEnable` | 0 | src\render\postfx.cpp:7390 | postfx | shared: src\render\postfx.cpp:7390 | shared: src\render\postfx.cpp:7390 | both? |
| `reflectionMsaaLevel` | 0 | src\render\envmap.cpp:220 | envmap | shared: src\render\envmap.cpp:220 | shared: src\render\envmap.cpp:220 | both? |
| `mirrorDistortionFix` | 0 | src\render\mirrorPass.cpp:433 | mirrors | shared: src\render\mirrorPass.cpp:433 | shared: src\render\mirrorPass.cpp:433 | both? |

### 44 ABI filler / grass / water rewrite

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `rwFixesEnable` | 1 | src\render\coronaShield.cpp:767, src\render\coronaShield.h:72 +2 | coronas, coronaShield, sprites, spriteFlushShield | shared: src\render\coronaShield.cpp:767 | shared: src\render\coronaShield.cpp:767 | both? |
| `gpuParticlesEnable` | 0 | src\render\particles_gpu.cpp:89 | particles | not wired | wired: src\render\particles_gpu.cpp:89 | modern-only |

### 45 Grass instancing & water rewrite toggles

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `grassInstancing` | 0 | src\render\GrassSystem.h:17 | GrassSystem | shared: src\render\GrassSystem.h:17 | shared: src\render\GrassSystem.h:17 | both? |
| `waterReflectionMix` | 0.7f | src\render\waterPipe.cpp:1835 | water | shared: src\render\waterPipe.cpp:1835 | shared: src\render\waterPipe.cpp:1835 | both? |
| `waterShoreFoam` | 1 | src\render\waterPipe.cpp:1433 | water | shared: src\render\waterPipe.cpp:1433 | shared: src\render\waterPipe.cpp:1433 | both? |
| `waterBodyClassify` | 1 | src\render\waterPipe.cpp:1429 | water | shared: src\render\waterPipe.cpp:1429 | shared: src\render\waterPipe.cpp:1429 | both? |
| `waterRefractionValid` | 1 | src\render\waterPipe.cpp:1430 | water | shared: src\render\waterPipe.cpp:1430 | shared: src\render\waterPipe.cpp:1430 | both? |
| `waterCaustics` | 1 | src\render\waterPipe.cpp:757 | water | shared: src\render\waterPipe.cpp:757 | shared: src\render\waterPipe.cpp:757 | both? |
| `waterSss` | 1 | src\render\waterPipe.cpp:1431 | water | shared: src\render\waterPipe.cpp:1431 | shared: src\render\waterPipe.cpp:1431 | both? |
| `waterVolume` | 1 | src\render\waterPipe.cpp:1432 | water | shared: src\render\waterPipe.cpp:1432 | shared: src\render\waterPipe.cpp:1432 | both? |

### 46 Tree lane

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `treeWind` | 0 | menu/plumbing only: src\core\debugmenu_ui.cpp:2161 | none | not wired | not wired | none |
| `treeFx` | 0 | src\render\pipelinecommon.cpp:19 | common | shared: src\render\pipelinecommon.cpp:19 | shared: src\render\pipelinecommon.cpp:19 | both? |

### 47 Profiler & new post effects

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `forwardPlusDebug` | 0 | src\render\forwardplus.cpp:639, src\render\postfx.cpp:5496 | Forward+, postfx | shared: src\render\postfx.cpp:5496 | wired: src\render\forwardplus.cpp:639 | both? |
| `profilerEnable` | 1 | src\core\diagnostics.cpp:882 | diagnostics | shared: src\core\diagnostics.cpp:882 | shared: src\core\diagnostics.cpp:882 | both? |
| `profilerGpuTimers` | 0 | src\core\diagnostics.cpp:895 | diagnostics | shared: src\core\diagnostics.cpp:895 | shared: src\core\diagnostics.cpp:895 | both? |

### 48 DoF / tonemap operator / bloom / sun shafts / FXAA / grain / CA

| Key | Default | Consumer | Pipes | Legacy behavior | Modern behavior | Verdict |
|---|---|---|---|---|---|---|
| `dofEnable` | 0 | src\render\postfx.cpp:4462 | postfx | shared: src\render\postfx.cpp:4462 | shared: src\render\postfx.cpp:4462 | both? |
| `dofFocusDistance` | 20.0f | src\render\postfx.cpp:4488 | postfx | shared: src\render\postfx.cpp:4488 | shared: src\render\postfx.cpp:4488 | both? |
| `dofFocusRange` | 15.0f | src\render\postfx.cpp:4488 | postfx | shared: src\render\postfx.cpp:4488 | shared: src\render\postfx.cpp:4488 | both? |
| `dofBokehRadius` | 4.0f | src\render\postfx.cpp:4488 | postfx | shared: src\render\postfx.cpp:4488 | shared: src\render\postfx.cpp:4488 | both? |
| `dofMaxBlur` | 0.5f | src\render\postfx.cpp:4489 | postfx | shared: src\render\postfx.cpp:4489 | shared: src\render\postfx.cpp:4489 | both? |
| `tonemapOperator` | 0 | src\render\postfx.cpp:2797 | postfx | shared: src\render\postfx.cpp:2797 | shared: src\render\postfx.cpp:2797 | both? |
| `bloomEnable` | 0 | src\render\postfx.cpp:4542 | postfx | shared: src\render\postfx.cpp:4542 | shared: src\render\postfx.cpp:4542 | both? |
| `bloomQuality` | 2 | src\render\postfx.cpp:4561 | postfx | shared: src\render\postfx.cpp:4561 | shared: src\render\postfx.cpp:4561 | both? |
| `bloomThreshold` | 1.0f | src\render\postfx.cpp:4558 | postfx | shared: src\render\postfx.cpp:4558 | shared: src\render\postfx.cpp:4558 | both? |
| `bloomIntensity` | 0.8f | src\render\postfx.cpp:4559 | postfx | shared: src\render\postfx.cpp:4559 | shared: src\render\postfx.cpp:4559 | both? |
| `sunShaftsEnable` | 0 | src\render\postfx.cpp:4399 | postfx | shared: src\render\postfx.cpp:4399 | shared: src\render\postfx.cpp:4399 | both? |
| `sunShaftsDensity` | 0.84f | src\render\postfx.cpp:4410 | postfx | shared: src\render\postfx.cpp:4410 | shared: src\render\postfx.cpp:4410 | both? |
| `sunShaftsDecay` | 1.0f | src\render\postfx.cpp:4410 | postfx | shared: src\render\postfx.cpp:4410 | shared: src\render\postfx.cpp:4410 | both? |
| `fxaaEnable` | 0 | src\render\postfx.cpp:4698 | postfx | shared: src\render\postfx.cpp:4698 | shared: src\render\postfx.cpp:4698 | both? |
| `grainIntensity` | 0.0f | src\render\postfx.cpp:4665 | postfx | shared: src\render\postfx.cpp:4665 | shared: src\render\postfx.cpp:4665 | both? |
| `caIntensity` | 0.0f | src\render\postfx.cpp:4626 | postfx | shared: src\render\postfx.cpp:4626 | shared: src\render\postfx.cpp:4626 | both? |

## Vanilla reproducibility

The switch is `legacyCompat` (`Config`, skygfx.h:800). Detection in `readIniFile`:

- explicit `legacyCompat=1` wins; explicit `legacyCompat=0` disables auto-detection;
- with no explicit flag, an INI is legacy when ALL of `pipeline`, `qualityPreset`,
  `forwardPlusEnable`, `vehEnvIntensity`, `vehPBRLayers`, `waterParallaxEnable` are absent
  (`main.cpp:3322-3332`);
- the result is stored as `c->legacyCompat` (`main.cpp:3333`) and written on save (`main.cpp:4993`).

What an off-path (legacy) INI guarantees today. Every entry is a *default*, not a lock, so an
explicit key still overrides it:

| Key / decision | Legacy default | Line |
|---|---|---|
| `pipeline` | `-1` (no unified lock) | main.cpp:3363 |
| `qualityPreset` | `-1` (no preset) | main.cpp:3402 |
| `buildingPipe` | `0` = BUILDING_PS2 | main.cpp:3579 |
| `vehiclePipe` | `0` = CAR_PS2 | main.cpp:3600 |
| `envPower` range clamp | skipped | main.cpp:3637 |
| `envFresnel` | `0.7` (vs 0.4) | main.cpp:3648 |
| `vehEnvIntensity` | `0.4` (vs 1.0) | main.cpp:3651 |
| `tonemapAutoExposure` | `0` | main.cpp:3666 |
| `envMapSize` | `256` | main.cpp:3680 |
| `envMapFarClipMult` | `1.0` | main.cpp:3688 |
| `cloudRenderFix` | `0` | main.cpp:3776 |
| `motionBlurEnable` | `0` | main.cpp:3916 |
| `velocityBufferEnable` | `0` | main.cpp:3923 |
| `normalBufferEnable` | `0` | main.cpp:3926 |
| `radiosityEnable` | `1` (vs 0) | main.cpp:3943 |
| `ragdollEnable` | `0` | main.cpp:3967 |
| `ambientNightClamp` | `0` | main.cpp:3973 |
| `heightFogEnable` | `0` | main.cpp:3995 |
| `godRaysEnable` | `0` | main.cpp:4005 |
| `ssaoTemporalEnable` | `0` | main.cpp:4017 |
| `sssPostProcessEnable` | `0` | main.cpp:4054 |
| `skinEnhanceEnable` | `0` | main.cpp:4055 |
| `hairEnhanceEnable` | `0` | main.cpp:4056 |
| `vegetationEnhanceEnable` | `0` | main.cpp:4057 |
| `sssEnable` | `0` | main.cpp:4063 |
| `forwardPlusEnable` | `0` | main.cpp:4073 |
| `waterParallaxEnable` | `0` | main.cpp:4097 |

Other off-path guarantees:

- A legacy INI is not rewritten by the migration block (`else if(!legacyIni)` at
  `main.cpp:4488`; write guard `main.cpp:4594-4595`). A brand-new INI is the only legacy file
  written, because `iniDirty` starts true (`main.cpp:3320`).
- Writes are atomic (`.tmp` + `MoveFileEx`, `writeIniAtomic`, `main.cpp:3267`).
- Unknown INI keys are logged instead of silently defaulting (`main.cpp:4340-4375`).
- `pipeline=-1` skips the pipeline→pipe mapping block (`main.cpp:3354-3400`), leaving the
  building/vehicle pipes free.

Gaps: `legacyCompat` only changes defaults. There is no vanilla lock that re-forces PS2/Xbox
values once a user key is present: a legacy INI that also sets a modern key (for example
`vehEnvIntensity=1.0`) keeps the modern value. `pipeline=-1` also leaves `buildingPipe` and
`vehiclePipe` independently overridable (`main.cpp:3566-3600`).

## Mix-and-match hazards

Keys honored by exactly one pipe family (verdict `legacy-only` or `modern-only` above).
Selecting another pipe silently ignores them.

### Legacy-only, grouped by pipe

- **GTAIV** (1): `preset` — only `iv_mode.cpp:71` reads it directly; `presets.cpp` (menu style
  combo) is the real driver, so this is a display value, not a GTAIV render feature.
- **Neo** (2): `neoShininessMult`, `neoSpecularityMult`
- **water-drops** (1): `neoBloodDrops`

### Modern-only (19)

`normalMapIntensity`, `ssaoKernelSize`, `ssaoSampleCount`, `motionBlurStrength`,
`motionBlurRadial`, `motionBlurSpeedFactor`, `motionBlurCameraAware`, `skinWrapFactor`,
`skinSpecularPower`, `skinSpecularStrength`, `hairEnhanceEnable`, `hairAnisotropicPower`,
`hairAnisotropicStrength`, `hairSSSStrength`, `vegetationEnhanceEnable`,
`vegetationSSSStrength`, `vegetationAmbientBoost`, `noiseDetail`, `gpuParticlesEnable`

Caveat: `modern-only` here means *only PBR-mode code reads the Config field*. Several of these
(postfx/character levers) still run under any building/vehicle pipe; the verdict is about the
field's consumer, not about whether the effect is visible in a legacy pipe.

### Documented interaction hazards (from source)

- `pipeline` locks `buildingPipe`/`vehiclePipe`/`colorFilter` together (`main.cpp:3354-3400`),
  but explicit `buildingPipe`/`vehiclePipe` keys override the lock, and then
  `derivePipelineFromPipes` re-derives `pipeline` from the actual pipes (`main.cpp:3602-3607`).
  A mismatched pair therefore silently changes which branch later `pipeline` checks take.
- Under `pipeline=PBR`, `colorFilter` is forced to `Modern` (8) regardless of the INI value
  (`main.cpp:3809`), so a legacy colour-filter key is a no-op in that case.
- `waterOverrides` is a bitmask set only for water keys actually present in the file
  (`main.cpp:4162-4172`): deleting a key silently removes its override.
- `envFresnel` / `envShininessMult` / `envSpecularityMult` are clamped to [0..0.4] unless
  `legacyCompat` (`main.cpp:349-360`, `3655`), so a modern INI cannot express the legacy 0.7
  fresnel even with a legacy pipe selected.
- `pedShadows` / `stencilShadows` accept -1/0/1 and clamp anything else (`main.cpp:3751`);
  -1 means "leave the game default", not 0.

## Notes and open uncertainties

- 176 of the 473 fields have no reference outside `src/skygfx.h`. That is expected for the
  backported debug-menu surface (`skygfx.h:803-804`: APPEND-ONLY, only the debug menu consumes
  these unless a renderer lane exists in this tree).
- 171 rows are `both?` because only shared callbacks consume them: `postfx.cpp` (216 field
  accesses), `vehiclePipe.cpp` (88) and `buildingPipe.cpp` (34). Resolving those to one pipe
  needs branch-level reading of those three files, not another grep.
- Fields pinned by asm in main.cpp (`fixGrassPlacement`, `doglare`; asserted at
  `skygfx.h:917-919`) are consumed there even when the Consumer column shows `none`.
- `docs/artifacts/parity-off-evidence.md` does not exist at generation time. When it lands,
  merge its off-path guarantees into *Vanilla reproducibility* and keep this matrix as the
  per-key index.
