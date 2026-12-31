# Config dedupe report — main_config.cpp + skygfx.h

Scope: `src/core/main_config.cpp`, `src/skygfx.h` (plus this report).
Result: 94 repeated clamp pairs, 3 legacy-lever clamp sites, duplicate hex
wrapper, duplicate finite-check, duplicate UI-preset normalisation, and stale
header default comments consolidated. No config semantics, keys, defaults,
receipts, clamp ranges or INI layout changed.

## Duplicate / alias inventory

| Item | Sites | Canonical | Action |
|------|-------|-----------|--------|
| `if(v<lo)v=lo; if(v>hi)v=hi;` pairs | 94 across `clampUiSkinConfig`, `clampRaceWorldConfig`, `readIniFile`, `saveConfigTo` | new `clampInt` / `clampFloat` helpers (main_config.cpp:17-33) | Merged; same comparison order/NaN passthrough (`NaN` fails both, returned unchanged) |
| Q28/Q24/Q30/Q43 0/1 lever clamps (`treeAlphaMipBoost`, `bldSplatTerrainOnly`, `bldTacOpaqueAlphaGuard`, `ededWindEnable`) | 3 copies (readIniFile, refreshIni, saveConfigTo) | `clampLegacyLevers()` (main_config.cpp:43) | Merged; all 3 call sites now identical |
| `clampIvSub(v)` range check | main_config.cpp only | `clampInt(v,-1,1)` | Delegates (identical bounds) |
| Finite check: inline `readfloat` test + `ivFinite()` | 2 copies | `isFiniteFloat()` (main_config.cpp:34) | Merged; `ivFinite` removed |
| `readhex(char*)` prefix-2 wrapper | 1 definition, 0 callers anywhere in `src/` (all callers use `readhex(const char*)`) | `readhex(const char*)` | Dead wrapper deleted |
| UI preset normalize+bounded copy | `clampUiSkinConfig`, readIniFile `ui_preset`/`uiPreset`, `applyLegacyFaithfulOverrides` | `setUiPreset(out, raw)` (main_config.cpp:199) | Merged; raw text still normalized before truncation (no behavior change) |
| `ADD_IF_MISSING` macro in `readIniFile` | local macro + `#undef` | local lambda `ADD_IF_MISSING` | Same semantics; macro removed |
| `doglare` vs `sunGlare` | Config field `doglare`; INI/key `sunGlare`; preset column `doglare` | `Config::doglare` / INI `sunGlare` | No logic duplicate — single read site (readIniFile) and single write site (saveConfigTo). Documented on the field in skygfx.h |
| `stochasticTexturing` vs `stochastic` | `Config::stochastic` (INI `stochasticTexturing`) is a distinct legacy detail flag; `Config::noiseDetail` (INI `noiseDetail`) falls back `noiseDetail` → `stochasticTexturing` → `stochastic` | Two distinct fields; `stochastic` read-only fallback, never saved | Not merged (would change semantics). Documented on both fields in skygfx.h |
| `[GTAIV]` `ivBuilding/ivVehicle/ivColorFilter/ivTone` + `[SkyGfx]` fallback + legacy `ivMode`/`ivGradeEnable` | readIniFile `[GTAIV]` alias block + `ivGradeEnable`/`ivMode` block | `iniGet2` section-first fallback; new `ivGradeEnable` wins over `ivMode`; preset ownership skips both; live aliases normalised to -1 in memory | Left intact (behavioral precedence, not duplicated code) |
| `[PresetOwn]` skip + receipt | `skipPresetOwned` lambda | single helper already | No change |
| Fresh-INI default block vs existing-INI missing-key block | Shared literal defaults (water pipe keys etc.) still appear once per block | n/a | Intentionally NOT merged: fresh-INI block interleaves comment lines/order that define the emitted default file bytes; merging would change generated-file layout |

## Default/comment inconsistencies (reported, not changed in code)

| Item | Finding | Resolution |
|------|---------|------------|
| `treeAlphaMipBoost` default | Source is consistent: read default `1` (main_config.cpp:2596), fresh INI writes `"1"` (2947), existing/missing-key writes `"1"` (3021), legacyFaithful forces 0. Stale docs (`docs/plans/overnight-queue.md` Q28, `docs/MASTER-TODO.md`, `docs/reports/overnight-run-report.md`) still say default 0; deployed `skygfx.ini` already has `treeAlphaMipBoost = 1`. | Code unchanged (effective behavior 1 preserved); docs outside this lane's scope flagged only |
| Fresh INI `ivGradeEnable=0` vs maxed preset column | Fresh block writes `ivGradeEnable = "0"`; preset ownership means default `gamePreset` (Maximum, 14) owns grade=1, so effective fresh-config behavior is preset-owned. | Code unchanged (preset precedence preserved); noted. **Update 2026-12-26:** under the later modern-INI override contract the template's explicit `0` now wins from the 2nd launch on a fresh-written file (same for `smaaEnable=0`) — see `docs/reports/doc-drift-cleanup.md`. |
| `skygfx.h` stale default comments | `pbrAmbientFloor` said "default 0.12" (read default 0.0), `tonemapBlackLift` said "default 0.015" (read default 0.0), `ambientFloor` said "default 0.03" (read default 0.10) | Comment-only fixes in skygfx.h to match actual read defaults |
| `envPower` / `envFresnel` / `vehEnvIntensity` / `tonemapMaxExposure` | Already reconciled by earlier waves (defaults match clamps); verified read/clamp agree | No change |

## Compatibility preserved

- All existing INI keys still parsed and saved; unknown-key report and `[PresetOwn]`/`[IniOverride]`/`[IVMigrate]`/`[IVDeadKey]`/`[Preset] resolved` receipts untouched.
- `[GTAIV]` aliases still migrate and normalise to -1; `[SkyGfx]` fallback order unchanged.
- NaN rejection unchanged (`readfloat` still rejects NaN/±inf to caller default via `isFiniteFloat`).
- Bounded string handling unchanged (`setUiPreset` still NUL-terminates `[16]` after normalise-then-copy).
- `saveConfigTo` round-trip / `PresetDivergentField` logic, `cfEnableHeal`/latch, legacyFaithful override block untouched.
- Fresh-INI output layout untouched (only the existing-INI `ADD_IF_MISSING` helper form changed, same iteration order).

## Validation

- `tasklist //FI "IMAGENAME eq gta_sa.exe"`: initially game running (PID 12768); re-checked before build → no `gta_sa.exe` running (quiet window).
- `python tools/fast_build.py --fastest` (retry loop, 5 max, 3s sleep):
  - attempt 1: exit 1 — transient unrelated error in another lane's `src/render/postfx_depth.cpp(300)`: `C2065: 'srcIsIntz': undeclared identifier` (our `main_config.obj` compiled at 00:27:43 with no errors, warning only pre-existing `C4005 _CRT_SECURE_NO_WARNINGS` in skygfx.h:2).
  - attempt 2: exit 0 — MSBuild incremental ok (0 shader failed, 96 up-to-date), link succeeded.
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,714,624 bytes**, mtime **2026-12-26 00:27:55 UTC** (exit 0).
- Source line count after: `main_config.cpp` 3815 lines, `skygfx.h` 1746 lines.

Fix type: dedupe | Duration: 2026-12-26 00:21-00:28 UTC | Files: src/core/main_config.cpp, src/skygfx.h, docs/reports/dedupe-config.md
