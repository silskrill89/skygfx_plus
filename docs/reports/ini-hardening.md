# INI layer hardening

Scope: the config layer of this tree (`skygfx_plus_expIV`) - parser, defaults,
clamps, sections, save path and the duplicate registries that grew around them.
Goal: a transferable structure so future features cannot reintroduce the bug
classes already hit here.

Inputs read for this pass:
`src/core/main.cpp` (`readIniFile`, `saveConfigTo`, `ADD_IF_MISSING`, clamp
helpers, unknown-key report), `src/skygfx.h` (`Config`, presets),
`src/core/presets.cpp` (`ApplyPreset`), `src/core/debugmenu_ui.cpp`
(`kKeyDefaults`, `ClampMenuRanges`, `MenuWriteMissingIniKeys`),
`external/ini_parser.hpp` (linb::ini), `tools/ini_map.py`, the live
`E:/games/gtasa_skygfx_plus/skygfx.ini`, and the existing audits
`docs/artifacts/parity-matrix.md`, `docs/artifacts/parity-off-evidence.md`,
`docs/reports/deep-audit-core.md` (DA1-01/02/08), `docs/MASTER-TODO.md` (SI2).

> `docs/reports/parity-matrix.md` does not exist; the living matrix is
> `docs/artifacts/parity-matrix.md` (473 `Config` rows). All line numbers below
> are from the snapshot at the time of this pass - the tree is live, so cite the
> quoted code text, not the number.

---

## 0. Headline numbers

| Metric | Value |
|---|---|
| `Config` fields (parity matrix, generated) | **473** |
| `readint`/`readfloat`/`readhex` calls inside `readIniFile` | **278** |
| of those, default is `c->field` (self-fallback) | **54** |
| direct `cfg.get("SkyGfx", ...)` reads | **305** |
| section-fallback reads (`iniGet2`/`readint2`/`readfloat2`) | **34** |
| `ADD_IF_MISSING(...)` entries | **102** |
| `cfg.set(...)` calls in `saveConfigTo` | **318** (286 `[SkyGfx]` + 32 in 6 other sections) |
| explicit range-check lines in `readIniFile` | **145** + 4 shared clamp helpers |
| distinct clamp helper definitions | **5** (`clampEnvSliderRanges`, `clampTonemapExposureRanges`, `clampSsaoPower`, `clampChromeParams`, `ivSub`) |
| "clamping" log sites in `main.cpp` | **15** |
| live INI | 340 lines, 7 sections + one dead `[Modes]` section |
| live INI keys present in **more than one section** | **7** |
| live INI keys with a non-literal default (`ini_map.py`) | **22 of 325** |
| code-only `[SkyGfx]` keys (fallback targets absent from INI) | **26** |
| INI test fixtures in the repo | **0** (no test directory) |
| Failure modes catalogued below | **23** |
| Proposals below | **8** |

Existing proto-registries that already duplicate each other (the core problem):
`readIniFile` literals, `saveConfigTo` writer, `ADD_IF_MISSING` list, fresh-INI
writer block, `kKeyDefaults[]` (`debugmenu_ui.cpp:4022`), `ClampMenuRanges()`
(`:5814`), ImGui row min/max, legacy-menu min/max, `presetConfigs[]`
(`presets.cpp:27`), `skygfx.h` doc comments, and `tools/ini_map.py`'s regex map.
A default or range has up to **10** places to live and no owner.

---

## 1. Failure-mode catalogue

Status legend: **O** = observed in this project's history (comment, audit or live
INI is the evidence); **L** = latent code fact (guaranteed by the code, not yet
reported in the field).

### Family A - defaults and initialisation

| ID | Failure mode | Concrete example | Status |
|---|---|---|---|
| FM-01 | **Self-fallback into zero-initialised storage**: `readX(cfg.get(...), c->field)` uses the destination as its own default. `Config configs[10]` is zero-init, so on first load a missing key becomes 0, not the documented default. | `sssAmbientBoost` (`main.cpp:4437`), `ssaoTemporalEnable/Blend`, `ssaoBlurPasses/Radius/DepthThreshold` (`:4413-4421`, comment: "self-fallback inherited 0 ... unblurred hard AO silhouette"), `sunCorona/Core/Streak*` (`:4481-4484`, "the sun black"), `waterParallaxEnable` (`:4499`, "gate always failed while the hook replaced the draw (stale PBR shaders = garbage water)"). `docs/MASTER-TODO.md:250` SI2 "sun* zero-init multipliers blacken the sun". `verify-chars.md:39` `pedLight*` dead. | O |
| FM-02 | **Preset clobbered by a later unconditional read with a sentinel default**: the preset writes a value, a later `readint(..., -1)` overwrites it when the key is absent. | `doglare` / `neoWaterDrops` (`main.cpp:4084-4088`, `:4217-4221`): HIGH/ULTRA preset sets 1, absent key re-reads as -1, zeroes the field and latches `iCanHasSunGlare/iCanHasNeoDrops=false`. DA1-08 (`deep-audit-core.md:281-284`). | O |
| FM-03 | **Default contradicts the clamp**: the absent-key default is outside the range every load immediately enforces, so the default is a lie. | `envFresnel` default 0.7 vs clamp ceiling 0.4 (`main.cpp:4003-4013`); `tonemapMaxExposure` default 2.0 vs clamp 1.0 (`:4043-4045`); ULTRA preset `envFresnel=0.95` immediately clamped (`:3894-3897`). | O |
| FM-04 | **One default, many copies, drifted**: header comment, parser, fresh-INI writer, `ADD_IF_MISSING`, preset and menu disagree. | `pbrAmbientFloor`: `skygfx.h:679-680` says "default 0.12", parser uses `0.0f` (`main.cpp:4367`), `ADD_IF_MISSING` writes 0.0, live INI holds 0.202. `smaaEnable`: fresh INI writes 0 while ULTRA sets 1 (DA1-08). `sssEnable`: parser default 1, `ADD_IF_MISSING` literal 1, preset seeds by tier. | O |

### Family B - range, type and parsing

| ID | Failure mode | Concrete example | Status |
|---|---|---|---|
| FM-05 | **Uneven clamp coverage, no owner**: some keys are clamped at read, some by helpers, some only in the menu, many never. | No clamp at all: `vehPBRLayers` (`:4008`), `pbrIblAmbientWeight` (`:4368`), `pbrAmbientFloor`, `motionBlur*`, `waterReflectionMix`, `rgb1/2Mult`, `env*Mult`, `ivGradeMask`. The live INI proves it: `pbrIblAmbientWeight=1.753` (header says 0-1), `motionBlurSpeedFactor=1.902` (header says 0.0-1.0), `waterReflectionStrength=1.000` (header says "< 1, anti-chrome"). | O (live INI) |
| FM-06 | **Range duplicated across surfaces and disagreeing**: parser, save helper, ImGui row, legacy menu and menu clamp each carry their own min/max. | `tonemapMaxExposure`: parser/save `[-0.5..1.0]` vs ImGui `0.2..4.0` vs per-frame menu clamp `0.2..4.0`; row tooltip claims the parser range (false). `tonemapCurveLows/Highs`: ±0.35 menu vs ±1.0 parser. `envPower`: legacy menu `0..2000` vs parser `[1..128]`. DA1-08 (`deep-audit-core.md:269-297`). | O |
| FM-07 | **NaN bypasses every comparison clamp**: clamps are written `if(x < lo) x = lo; if(x > hi) x = hi;`, and every comparison with NaN is false. `readfloat` accepts `"nan"` (std::stof does not throw). | `envFresnel=nan`, `ssaoPower=nan`, `tonemapMaxExposure=nan` survive `clampEnvSliderRanges`/`clampSsaoPower`/`clampTonemapExposureRanges` and reach shader constants. `inf` is caught (it compares), NaN is not. | L |
| FM-08 | **Malformed values parse partially or collapse to the default, indistinguishably from "missing"**: `readint` = `std::stoi`, `readfloat` = `std::stof`, both catch-all. | `std::stoi("1abc") == 1`; `std::stoi("0x10") == 0` (a hex value in a decimal key silently becomes 0, e.g. `envMapSize=0x800` → 1 after the power-of-two clamp); `std::stoi("3000000000")` throws `out_of_range` → default; `"1,5"` → 1.0. The parser cannot report "bad value", only "use default". | L |
| FM-09 | **Signed/unsigned and sentinel-in-boolean hazards**: untyped storage, bitmasks in `int`, tri-state sentinels in `RwBool`. | `readhex` = `sscanf("%X")` into `int`; bit-31 masks (`reflectionOverrides`, `waterOverrides`) are negative ints until each consumer casts to `uint32_t` (`main.cpp:4038`, `:4571`). `RwBool` fields hold -1 sentinels (`shadowPed/shadowVehicle/shadowStatic`, `doglare`, `neoWaterDrops`) while `Config` also has real `bool` fields - a copy-paste into `bool` turns -1 into true. `vehPBRLayers`/`ivGradeMask` accept any int (0 has special meaning at the `ivGradeMask` consumer). Two `readhex` overloads have different contracts: `readhex(char*)` requires a `0x` prefix, `readhex(const char*)` does not (`:3396` vs `:3450`). | L |
| FM-10 | **Sentinel values collide with legitimate values**: the "use default" marker is in the value domain. | `blurLeft/Top/Right/Bottom` and `doRadiosity` use 4000 as sentinel (`:4189-4199`) - a real 4000 is impossible; `coronaZtest=-1` and `resetValues()` only handles -1/0/1, so a 2 silently no-ops the patch (`:4244-4245`); `envMapSize` is silently rounded up to a power of two (`:4054-4060`). | O (comments) |

### Family C - keys and sections

| ID | Failure mode | Concrete example | Status |
|---|---|---|---|
| FM-11 | **Dead / retired keys are silently ignored**: accepted forever, consumed by nothing, still shown in a menu. | `normalBufferOffset/Scale` (retired; read and save commented out, `:4294-4298`, `:4486-4490`, `:5495-5496`), `sssPostProcessThreshold` (`:4427-4433`; `debugmenu_ui.cpp` still has a slider bound to it, `deep-audit-entities.md` C8), `ps2grassFiles` (`:4093`), `stochastic` (read-only alias), `_reserved_smaaPreset` (written by `ApplyPreset`, never read). | O |
| FM-12 | **Section duplication / stale shadow copy**: a key lives in two sections; the section-first lookup means the copy the user edits may be the one that loses. | Live INI has 7 keys in two sections: `ambientClampEnable`, `ambientFloor`, `ambientMult`, `transparencyEnable` (`[Ped]` + `[SkyGfx]`), `stateBaselineEnable`, `defaultCbShaderHygiene` (`[Core]` + `[SkyGfx]`), `texAlphaClassify` (`[Effects]` + `[SkyGfx]`). `[Ped]` wins (`iniGet2`, `:3579-3585`), but `saveConfigTo` only rewrites `[Ped]` (`:5644-5647`) - the `[SkyGfx]` copies are stale forever and become live again only if the `[Ped]` line is deleted. Same for `[GTAIV]` iv* and `[Shadows]` shadow*. | O (live INI) |
| FM-13 | **Section-fallback semantics are implicit**: `iniGet2` treats an **empty value** as absent (`v.empty()`), and the unknown-key tracker is key-name based, not section-aware. | `ambientFloor =` (blank) silently falls back to `[SkyGfx] ambientFloor` instead of the default. `TrackingIni` (`:3519-3532`) marks `foo` known if any section read `foo`, so `[Ped] typoThatIsASkyGfxKey` is never reported. | O (code comment) |
| FM-14 | **Migration freeze**: the migration writes the new key on first run, and the new key then permanently shadows the legacy key it was migrated from. | `ADD_IF_MISSING("Shadows","shadowMode", ...)` (`:5139`) materialises `[Shadows] shadowMode=1`; the `shadowContractEnable -> shadowMode` migration (`:4806-4809`) only runs when `[Shadows] shadowMode` is absent, so a later `shadowContractEnable=1` does nothing. Same for `[GTAIV] iv* = -1` materialised by `ADD_IF_MISSING` (`:5063-5070`): a later edit of the legacy `[SkyGfx] ivBuilding` is ignored. The live INI is already in this frozen state. | L (live state proves it) |
| FM-15 | **Case-sensitive section/key matching**: linb::ini uses exact `std::map` lookups, no folding anywhere. | `[skygfx]` (lowercase header) matches no `cfg.get("SkyGfx", ...)` - the whole file silently becomes defaults and every key is "unknown". `SSAOEnable` likewise. Documented in `tools/ini_map.py:55` ("Matching ... is exact and case-sensitive"). | L |
| FM-16 | **Duplicate key inside one section**: first occurrence wins silently. | `external/ini_parser.hpp:239` uses `emplace`, so a second `envFresnel = 0.1` line is ignored; the same section header appearing twice merges (`:215`) and only the first key values survive. | L |

### Family D - ownership, save and round-trip

| ID | Failure mode | Concrete example | Status |
|---|---|---|---|
| FM-17 | **Wrong target while parsing a slot**: `readIniFile(path, c)` writes/reads the global `config` instead of `c`. | `config->ps2ModulateGlobal = ...` and `config->dualPassGlobal = ...` (`:3921-3922`), then 8 reads default from `config->...` (`:3970-3971`, `:3985`, `:4090-4091`, `:4104-4105`). Loading `skygfx2.ini` overwrites slot 1's masters. DA1-01 ranks this the top issue for multi-config users. | O |
| FM-18 | **Process-global state with one-way latches instead of per-slot state**: a per-INI setting stored once per process. | `forceWindShader` only ever set true (`:4360`), `iCanHasSunGlare`/`iCanHasNeoDrops` only ever set false (`:4085-4088`, `:4218-4221`), `disableClouds`, `disableGamma`, `fixPcCarLight`, `privateHooks`, `transparentLockon`, `fixShadows`, `cloudRenderFix`, `g_noiseQuality` (`:737`). Saved back from the globals, so slot B's file gets slot A's state. DA1-02. | O |
| FM-19 | **Save/load asymmetry**: a key is read but never saved, saved but never read, or two writers disagree. | `qualityPreset` is written at `:5250` while the comment at `:5707-5713` says it is deliberately not written - one function contradicts itself. `stochastic` is read as a fallback but never saved. Retired keys are read-but-ignored and no longer written. `saveConfigTo` (linb, atomic) and `MenuWriteMissingIniKeys` (`debugmenu_ui.cpp:6139`, `WritePrivateProfileStringA`) are two writers with different mechanics for 15+ keys (`waterFresnelSplit`, `cloud*Fix`, hotkeys, `diagLevel`, `debugOverlay`). `debugOverlay`/`forwardPlusFallback` are read outside the parser (`:6732`, `forwardplus.cpp:162`). | O |
| FM-20 | **Save materialises derived state and freezes the preset**: a preset-derived value is written as if it were a user choice. | `ADD_IF_MISSING("smaaEnable", std::to_string(c->smaaEnable))` (`:5033`) and the same for `motionBlurEnable` bake the ULTRA preset into the INI on first run, so a later `qualityPreset` change can no longer affect them. The fresh-INI comment at `:4927-4930` names the same trap for `ssaoEnable` ("writing 0 froze SSAO off on every later launch") yet `saveConfigTo` writes `ssaoEnable` (`:5395`). | O |
| FM-21 | **Fresh-INI writer, `ADD_IF_MISSING`, parser and saver are four independent copies of the key list**: adding a key means editing 4+ places, forgetting one is invisible. | `smaaEnable` (fresh 0 / preset 1 / ADD effective / save effective); `[Shadows]` block repeated at `:4800-4842`, `:4993-5004` and `:5135-5147`; `[GTAIV]` at `:4349-4356`, `:5060-5070`, `:5456-5466`. `ADD_IF_MISSING` itself mixes literal defaults and effective values (compare `:5033` with `:5041`). | O |
| FM-22 | **Legacy detection by marker absence**: the whole default regime flips on a 7-key heuristic. | `legacyIni` = explicit `legacyCompat` or all of `pipeline`, `qualityPreset`, `forwardPlusEnable`, `vehEnvIntensity`, `vehPBRLayers`, `waterParallaxEnable`, `legacyCompat` absent (`:3628-3636`). Adding one marker to a legacy INI (or removing one from a modern INI) silently changes ~30 defaults (parity-matrix "Vanilla reproducibility" table). | L |
| FM-23 | **External readers outside the parser**: code reads `skygfx.ini` itself, bypassing tracking, defaults and save. | `debugmenu_ui.cpp:6732` (`debugOverlay`), `:1459-1461` (`forwardPlusFallback`), `normalmap.cpp` (`enableNormalMaps`). `kExternalKeys[]` (`:4851-4856`) is the hand-maintained list that keeps the unknown-key report quiet - it must be kept in sync by hand or every external key is reported unknown. | O |

---

## 2. Proposals, ranked by leverage

Effort: **S** ≤ 1 day, **M** 2-5 days, **L** 1-2 weeks, **XL** > 2 weeks.

### P1 - One declarative key registry (`KeyDesc`)

One table, one row per INI key:

```
struct KeyDesc {
    const char *section;   // canonical section
    const char *key;
    KeyType     type;      // Int / Bool / Float / Hex / Enum / String
    KeyTarget   target;    // offsetof(Config, field) or getter/setter fn
    double      def;       // ONE default
    double      lo, hi;    // ONE range (lo==hi==0 => unbounded)
    KeyFlags    flags;     // PERSIST | DERIVED | DEPRECATED | HIDDEN | LEGACY_ALIAS
    const char *aliasOf;   // e.g. "[SkyGfx] ivBuilding -> [GTAIV] ivBuilding"
    const char *owner;     // subsystem, for the validator report
};
```

Drives: `readIniFile`, `saveConfigTo`, `ADD_IF_MISSING`, the fresh-INI writer,
`kKeyDefaults`, `ClampMenuRanges`, the ImGui rows, the legacy menu, and
`tools/ini_map.py`'s expected map.

- **Prevents**: FM-01, FM-03, FM-04, FM-05, FM-06, FM-09 (typed accessors),
  FM-10, FM-11, FM-12, FM-13, FM-14, FM-19, FM-20, FM-21.
- **Touches**: new `src/core/configKeys.h/.cpp`; `main.cpp` (read/save/ADD/fresh
  blocks); `debugmenu_ui.cpp` (`kKeyDefaults`, `ClampMenuRanges`, row table);
  `presets.cpp`; `skygfx.h` (comments become generated); `tools/ini_map.py`.
- **Effort**: L to XL (278 reads + 318 saves + 102 ADD + menu rows). Not one
  change - see migration order.
- **Risk**: low if done as a parallel table first, high if the parser is rewritten
  in one pass. The append-only `Config` layout (`static_assert`s at
  `skygfx.h:993-995`) must not move.

### P2 - Typed read helper that cannot self-fallback

Replace `readint(cfg.get(sec, key, ""), c->field)` with
`ReadKey(cfg, K::EnvFresnel)`, where `K` is the registry id and the default is
fetched from the registry row, never from the destination. Make the old shape
impossible: keep `readint`/`readfloat` private to `configKeys.cpp` (or mark the
raw wrapper `[[deprecated]]` and fail the build on new uses), and ban
`cfg.get(` outside the registry with a lint/CI regex.

- **Prevents**: FM-01, FM-02 (default is the registry default, not a sentinel
  that clobbers a preset), FM-07/FM-08 (the helper can reject NaN/overflow and
  log once), FM-09 (typed by `KeyType`).
- **Touches**: `configKeys.*`, `main.cpp` only as a caller.
- **Effort**: M after P1 exists (mechanical per key), S for the lint.

### P3 - Startup validation report (and the same checks in CI)

A one-shot report at load (and a CI mode of `tools/ini_map.py`), driven by the
registry. Checks:

1. Unknown section; unknown key in a known section; known key in a non-canonical
   section (alias).
2. Duplicate key in a section; section header repeated.
3. Empty value where a value was intended.
4. Non-numeric / partial numeric / NaN / inf / hex-in-decimal.
5. Out of `[lo..hi]` (report the raw value, the clamp and the source line).
6. Registry default != parser default != fresh-INI default != `ADD_IF_MISSING`
   default != `kKeyDefaults` default != menu row default.
7. Read but never saved and not `DERIVED`; saved but never read.
8. Menu range != registry range; menu row with no registry key.
9. Registry key with no consumer in `src/` (dead), or with no fixture (P7).
10. `Config` field with no registry row (the 176 fields with no reference
    outside `skygfx.h` are expected - whitelist them explicitly).

- **Prevents**: catches regressions for every other FM continuously; it is the
  safety net while P1 migrates.
- **Touches**: `tools/ini_map.py` (already 80% of the static half - it already
  emits OK / NO-DEFAULT / DEAD / MISSING, `ini_map.py:48-56`),
  `main.cpp` (a `dbglog` report after `readIniFile`), CI script.
- **Effort**: S-M (the runtime half is ~1 day; CI wiring is hours).
- **Current output as baseline**: `325 keys, 303 OK, 0 DEAD, 22 NO-DEFAULT`
  and 26 code-only keys - a ready-made worklist.

### P4 - Section ownership and alias policy

Declare `[SkyGfx]` the canonical section and every other section
(`[GTAIV]`, `[Shadows]`, `[Ped]`, `[Core]`, `[Effects]`, `[General]`) either an
owned home (its keys are canonical there) or a deprecated alias. Rules:

- One key has exactly one canonical location; aliases are listed in the
  registry with `aliasOf`.
- Precedence is explicit and logged once when an alias wins or loses.
- Migration **moves** the value (writes canonical, deletes the alias) instead of
  materialising a shadow copy - the current `ADD_IF_MISSING` behaviour is what
  freezes FM-14.
- The unknown-key tracker becomes section-aware (record `(section, key)` pairs).
- Section and key lookup is normalised (case-insensitive or rejected with a
  clear log - today `[skygfx]` silently disables everything).

- **Prevents**: FM-12, FM-13, FM-14, FM-15, FM-23.
- **Touches**: `main.cpp` (`iniGet2`, `TrackingIni`, `[GTAIV]/[Shadows]/[Ped]/
  [Core]/[Effects]` blocks, `ADD_IF_MISSING`), `external/ini_parser.hpp` or a
  wrapper (case normalisation), `debugmenu_ui.cpp` (external keys).
- **Effort**: M.

### P5 - Per-key save policy and a single writer

Each registry row declares `PERSIST` (user-owned), `DERIVED` (computed: never
written), `DEPRECATED` (never written, accepted with a log) or `HIDDEN`.
`saveConfigTo` becomes the only writer; `MenuWriteMissingIniKeys` and the
`WritePrivateProfileStringA` block are deleted (their keys move into the
registry), and `debugOverlay`/`forwardPlusFallback` get `Config` fields or
registry entries read through `ReadKey`.

- **Prevents**: FM-19, FM-20, FM-11.
- **Touches**: `main.cpp:5228-5724`, `debugmenu_ui.cpp:6139-6176`,
  `forwardplus.cpp`, `normalmap.cpp`.
- **Effort**: M.

### P6 - Registry-driven clamp applied at the setter

One `SetKey(Config*, id, value)` that clamps (NaN-safe: `if(!(x >= lo)) x = lo;`
so NaN goes to `lo`, plus a one-shot log with key/raw/clamped/source) and is the
only mutation path - INI, menu, legacy menu, preset, reload, save. Delete
`ClampMenuRanges`' duplicates and the per-read `if(c->x < ...)` blocks.

- **Prevents**: FM-05, FM-06, FM-07, FM-03.
- **Touches**: `main.cpp` clamp helpers (`:362`, `:386`, `:446`, `:462`),
  `debugmenu_ui.cpp:5814`, every read site.
- **Effort**: M (after P1).

### P7 - Test INI corpus and round-trip property test

No INI fixture exists in the repo today. Proposed `tests/ini/`:

| Fixture | Purpose |
|---|---|
| `legacy_vanilla.ini` | no marker keys -> `legacyIni` path |
| `modern_full.ini` | every registry key present at its default |
| `modern_minimal.ini` | only the 7 marker keys |
| `section_drift.ini` | `[Ped]` and `[SkyGfx]` disagree; `[GTAIV]` and `[SkyGfx]` disagree |
| `gtaiv_migration.ini` | only legacy `[SkyGfx] iv*` keys |
| `shadows_migration.ini` | only `shadowContractEnable`/`pedShadows`/`stencilShadows` |
| `pathological.ini` | duplicate key, repeated section, lowercase section, empty value, `nan`, `inf`, `3000000000`, `0x10` in a decimal key, `-999` sentinels, bit-31 masks |
| `out_of_range.ini` | every key at `lo-1` and `hi+1` |

Test runner (Python, same style as `tools/ini_map.py`): parse each fixture with
the DLL's exported config loader or a small C++ harness, compare against a
golden JSON (`Config` field -> value), then `parse -> save -> parse` must be
idempotent and the second save must be a no-op (`DirtyIni`). Add
`tools/ini_map.py --check tests/ini/*.ini` to CI.

- **Prevents**: locks P1-P6 in; catches FM-14, FM-16, FM-22 regressions.
- **Touches**: new `tests/ini/`, `tools/ini_map.py` (or a new `tools/ini_test.py`),
  CI.
- **Effort**: S-M.

### P8 - Move process globals into `Config` (per-slot state)

Move `ps2ModulateGlobal`/`dualPassGlobal` writes to `c->`, and the rest of
DA1-02's globals (`forceWindShader`, `disableClouds`, `disableGamma`,
`fixPcCarLight`, `privateHooks`, `transparentLockon`, `fixShadows`,
`cloudRenderFix`, `g_noiseQuality`, `g_waterFresnelSplit`, `explicitBuildingPipe_tmp`,
`fixShadowDecalBias`, `fixShadowNearPlane`) into `Config` (append-only) or a
`GlobalSettings` array indexed like `configs[]`. Derive capability flags per
load instead of latching.

- **Prevents**: FM-17, FM-18.
- **Touches**: `main.cpp`, `extendedplg.cpp`, `waterPipe.cpp`, `forwardplus.cpp`,
  `debugmenu_ui.cpp`, `skygfx.h`.
- **Effort**: M (mechanical but wide).

---

## 3. Migration order

The order is chosen so every step is shippable and no step requires the next.

| Step | Action | Proposals | Exit criterion |
|---|---|---|---|
| 0 | Snapshot: generate `ini_map.py --json` from the live INI and keep it as the baseline. | P3 | baseline JSON committed |
| 1 | Extend `kKeyDefaults` into `KeyDesc` (same 100-ish keys, same values) and make the menu reset table consume it. No parser change. | P1 | menu reset behaviour identical, `defaults audit` clean |
| 2 | Add the validator (CI first, then the one-shot runtime log). Fix only what it reports as ERROR, one key at a time. | P3 | CI gate green with the baseline whitelist |
| 3 | Convert the 22 `NO-DEFAULT` keys (`ini_map.py` list) to `ReadKey`. Delete every `readX(..., c->field)` in that set. | P2 | `NO-DEFAULT` count = 0 |
| 4 | Move the four clamp helpers' ranges into the registry, make `ClampMenuRanges` delegate, delete the duplicate ranges in the ImGui/legacy rows. | P6 | one range per key (validator check 8) |
| 5 | Section policy: declare owners, make the tracker section-aware, replace shadow-copy materialisation with move-migration for `[Shadows]` and `[GTAIV]`. | P4 | no key in two sections in the live INI; migration re-runs when the legacy key changes |
| 6 | Save policy: mark `DERIVED` keys, delete `MenuWriteMissingIniKeys`, move external keys into the registry. | P5 | one writer; validator check 7 clean |
| 7 | Convert remaining `readIniFile` reads and `saveConfigTo` writes subsystem by subsystem (water, vehicle env/chrome, tonemap, SSAO, postfx, ped, building). | P1/P2 | registry covers all reads |
| 8 | Generate the fresh-INI writer and `ADD_IF_MISSING` from the registry; delete both hand lists. | P1 | no literal default outside the registry |
| 9 | Add the fixture corpus and the round-trip test to CI. | P7 | 8 fixtures, round-trip idempotent |
| 10 | Move process globals into `Config`. | P8 | DA1-01/DA1-02 closed |

---

## 4. Do this first

**Create `src/core/configKeys.h` with one `KeyDesc` row per key and a
`ReadKey(cfg, id)` helper, and add the validator in the same change.**

Concretely, in one PR-sized step:

1. Move `kKeyDefaults[]` (`debugmenu_ui.cpp:4022`) into `configKeys.h` as
   `KeyDesc` rows, keeping its values. The menu already proves the shape.
2. Add `section/key/type/def/lo/hi/flags/owner` to the rows for the 22
   `NO-DEFAULT` keys and the 4 helper-clamped groups (env sliders, tonemap,
   ssaoPower, chrome).
3. Add `ReadKey` and convert only those keys in `readIniFile`. No other key
   changes behaviour.
4. Wire `tools/ini_map.py` as a CI check against the same table, and log its
   summary once at startup.

Why this first: it is the smallest change that both removes the highest-risk
class (self-fallback / zero-init, FM-01) and installs the detector that keeps
every other class from growing back. It needs no section migration, no save-path
rewrite and no renderer change, and every later proposal plugs into the same
table.

---

## 5. Summary

- Failure modes catalogued: **23** (FM-01..FM-23): **16 observed** in this
  project's history and **7 latent** code facts (FM-07, 08, 09, 14, 15, 16,
  22).
- Proposals: **8** (P1..P8): registry, typed read, validator, section policy,
  save policy, setter clamp, test corpus, per-slot state.
- Root cause in one line: a key's default, range and section exist in up to ten
  independent hand-maintained places, and the destination field is used as its
  own default.
- Top recommendation: **P1 + P3 together, starting from `kKeyDefaults` and the
  22 `NO-DEFAULT` keys** - one registry, one typed read helper, one validator,
  then migrate the rest subsystem by subsystem.
