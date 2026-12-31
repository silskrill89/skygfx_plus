# INI audit master (consolidated)

Project: `skygfx_plus_expIV`. Scope: the live `E:/games/gtasa_skygfx_plus/skygfx.ini` (340 lines, 7 sections + one empty `[Modes]`), as audited by the four INI audit lanes and mapped by `tools/ini_map.py`. Consolidation date: 2026-12-22.

Sources (cited as codes throughout):

| Code | Source |
|---|---|
| IA1 | `docs/reports/ini-audit-1.md` — INI lines 1–46: `[Core]`, `[Effects]`, `[GTAIV]`, `[General]`, `[Modes]`, `[Ped]`, `[Shadows]` (32 keys) |
| IA2 | `docs/reports/ini-audit-2.md` — `[SkyGfx]` lines 47–140 (93 keys) |
| IA3 | `docs/reports/ini-audit-3.md` — `[SkyGfx]` lines 141–230 (90 keys) |
| IA4 | `docs/reports/ini-audit-4.md` — `[SkyGfx]` lines 231–340 (110 keys) |
| IH | `docs/reports/ini-hardening.md` — structural hardening proposals |
| IM | `tools/ini_map.py` — static key→code map generator (read-only) |

Reconciliation notes:

- The audit verdicts are **semantic**: IA1 defines DEAD as "no draw-path consumer"; IA3/IA4 define it as "read into a field no renderer consumes"; SUSPICIOUS = far from default or contradictory; WRONG-DEFAULT = code default contradicts documented intent (IA3 §Table header, IA4 §Table header).
- `ini_map.py` uses **static** verdicts instead: OK = ≥1 consumer with a literal default, NO-DEFAULT = consumer whose default is not a literal, DEAD = no consumer in `src/` at all, MISSING = read by code but absent from the INI (`IM:48-56`). So "18 audit-DEAD" and "0 ini_map-DEAD" are not in conflict: the 18 are read somewhere but consumed by no renderer.
- Up-to-date static numbers come from a live `python tools/ini_map.py` run on 2026-12-22 (the INI has changed since IH's snapshot).

---

## 1. Totals per section and verdict (325 keys)

| Section | Keys | OK | SUSPICIOUS | DEAD | WRONG-DEFAULT | Source |
|---|---:|---:|---:|---:|---:|---|
| `[Core]` | 2 | 0 | 2 | 0 | 0 | IA1 §Summary |
| `[Effects]` | 8 | 1 | 0 | 7 | 0 | IA1 §Summary |
| `[GTAIV]` | 8 | 8 | 0 | 0 | 0 | IA1 §Summary |
| `[General]` | 1 | 1 | 0 | 0 | 0 | IA1 §Summary |
| `[Modes]` | 0 | 0 | 0 | 0 | 0 | IA1 §Summary (empty section) |
| `[Ped]` | 4 | 3 | 0 | 1 | 0 | IA1 §Summary |
| `[Shadows]` | 9 | 2 | 1 | 6 | 0 | IA1 §Summary |
| `[SkyGfx]` | 293 | 266 | 22 | 4 | 1 | IA2 §Verdict counts (93: 84/9/0/0) + IA3 §Counts (90: 77/11/2/0) + IA4 §Notes (110: 105/2/2/1) |
| **Total** | **325** | **281** | **25** | **18** | **1** | sum of the four reports |

Consumed by code but **missing from the INI** (2), from the live `ini_map.py` run:

| Section | Key | Consumers | Code default |
|---|---|---|---|
| `[SkyGfx]` | `ivGradeMask` | `src/core/main.cpp:4427`, `src/core/main.cpp:5144` | `0x7F`, `std::to_string(c->ivGradeMask)` |
| `[SkyGfx]` | `stochastic` | `src/core/main.cpp:4697` | `""` (the INI carries the alias `stochasticTexturing`, IA4 §Notes) |

IH recorded **26** code-only `[SkyGfx]` fallback targets at its snapshot (IH §0, §P3), so the count has dropped to 2 as the INI/tool evolved.

Live static baseline (2026-12-22): `325 keys, 241 OK, 0 DEAD, 84 NO-DEFAULT, 271 with a literal default, 2 code-only, 4 unparsed idioms, 14 generic accessors` (IM stdout summary, `IM:615-620`). IH's recorded baseline was `325 keys, 303 OK, 0 DEAD, 22 NO-DEFAULT` (IH §P3).

---

## 2. Every SUSPICIOUS / DEAD / WRONG-DEFAULT key

Values are the audited (pre-correction) INI values. "Fix" records what happened on 2026-12-22 or what is still open; every row cites its report.

| Key | Value | Consumer file:line | Default | Verdict | Fix |
|---|---|---|---|---|---|
| defaultCbShaderHygiene (`[Core]`) | 0 | main.cpp:4656 → main.cpp:1100, entities/chars_render.cpp:618 | 1 | SUSPICIOUS | **applied**: 0→1 (live line 2) (IA1 §Per-key table) |
| stateBaselineEnable (`[Core]`) | 0 | main.cpp:4653 → main.cpp:2272, 2454, 2477 | 1 | SUSPICIOUS | **applied**: 0→1 (live lines 3 and 254) (IA1 §Per-key table) |
| effectsEnable | 0 | main.cpp:4674; menu debugmenu_ui.cpp:2713 | 0 | DEAD | no code change — documented inert; retire via P5 (IA1 §Summary) |
| emberFxEnable | 0 | main.cpp:4683 | 0 | DEAD | no code change (IA1 §Per-key table) |
| fireFxEnable | 0 | main.cpp:4677 | 0 | DEAD | no code change (IA1 §Per-key table) |
| fireFxHalfRes | 1 | main.cpp:4692 | 1 | DEAD | no code change (IA1 §Per-key table) |
| fireFxMaxPuffs | 96 | main.cpp:4689 | 96 | DEAD | no code change (IA1 §Per-key table) |
| fireFxTier | 0 | main.cpp:4686 | 0 | DEAD | no code change (IA1 §Per-key table) |
| smokeFxEnable | 0 | main.cpp:4680 | 0 | DEAD | no code change (IA1 §Per-key table) |
| ambientMult | 0.952000 | main.cpp:4619; menu debugmenu_ui.cpp:2982 | 1.0 | DEAD | no code change — nothing in `src/render` reads `config->ambientMult` (IA1 §Per-key table) |
| shadowBlendMode | 0 | main.cpp:4818; menu debugmenu_ui.cpp:2934 | 0 | DEAD | no code change (IA1 §Per-key table) |
| shadowDarkness | 50 | main.cpp:4815 | 50 | DEAD | no code change (IA1 §Per-key table) |
| shadowDecalPass | 1 | main.cpp:4824 | 1 | DEAD | no code change (IA1 §Per-key table) |
| shadowFilterQuality | 2 | main.cpp:4812; no render consumer | 0 | SUSPICIOUS | **proposed**: set 0 or implement the promised PCF path (IA1 §Top 3 #1) |
| shadowPed | 1 | main.cpp:4827 → shadows.cpp:532 → `Shadows_GetPedShadows` (no caller) | -1 | DEAD | no code change (IA1 §Per-key table) |
| shadowStatic | -1 | main.cpp:4840; no consumer | -1 | DEAD | no code change (IA1 §Per-key table) |
| shadowVehicle | 1 | main.cpp:4833 → shadows.cpp:533 → `Shadows_GetStencilShadows` (no caller) | -1 | DEAD | no code change (IA1 §Per-key table) |
| caIntensity | 0.120000 | main.cpp:4795 | 0.0f | SUSPICIOUS | no code change — CA on by design; confirm intent (IA2 §Table) |
| chromeClearcoat | 1.000000 | main.cpp:4022 | 0.6f | SUSPICIOUS | **proposed**: retune; whole chrome block sits at 1.0 (IA2 §Top 3 #1) |
| chromeF0 | 1.000000 | main.cpp:4019 | 0.56f | SUSPICIOUS | **applied**: 1.0→0.56 (live line 74) (IA2 §Top 3 #1) |
| debugOverlay | 1 | debugmenu_ui.cpp:6710 (`GetPrivateProfileInt`) | 0 | SUSPICIOUS | **proposed**: set 0 (dev overlay) (IA2 §Table) |
| defaultCbShaderHygiene (`[SkyGfx]`) | 0 | main.cpp:4656 (`[Core]` fallback) | 1 | SUSPICIOUS | **applied**: 0→1 (live line 90) (IA2 §Top 3 #3) |
| dofFocusDistance | 6.024000 | main.cpp:4764 | 20.0f | SUSPICIOUS | no code change — inert while `dofEnable=0` (IA2 §Table) |
| envMapSize | 1024 | main.cpp:4052 (clamp 1..4096) | c->envMapSize (256/512 by mode) | SUSPICIOUS | **proposed**: mode default unless 4× GPU memory is intended (IA2 §Table) |
| envPower | 128.000000 | main.cpp:3991 | 20.0f | SUSPICIOUS | **applied**: 128→20 (live line 113) (IA2 §Top 3 #2) |
| grainIntensity | 0.066000 | main.cpp:4792 | 0.0f | SUSPICIOUS | no code change — grain on by design; confirm intent (IA2 §Table) |
| ivBloomIntensity | 0.795 | main.cpp:4342 | c->ivBloomIntensity (ULTRA 0.05) | SUSPICIOUS | no code change — `ivMode=0`, inert (IA3 §Top 3 #1) |
| ivCurves | 1.53 | main.cpp:4338 | c->ivCurves (ULTRA 1.0) | DEAD | no code change — no shader stage reads it (IA3 §Notes) |
| ivExposure | 0.982 | main.cpp:4343 | 2.5 (ULTRA) | SUSPICIOUS | no code change — `ivMode=0` (IA3 §Top 3 #1) |
| ivGamma | 0.783 | main.cpp:4336 | 1.0 (ULTRA) | SUSPICIOUS | no code change — `ivMode=0` (IA3 §Top 3 #1) |
| ivSaturation | -0.116 | main.cpp:4337 | 0.3 (ULTRA) | DEAD | no code change — reserved bit only (IA3 §Notes) |
| ivVignetteContrast | 2.259 | main.cpp:4341 | 1.5 (ULTRA) | SUSPICIOUS | no code change — `ivMode=0` (IA3 §Top 3 #1) |
| ivVignetteIntensity | 0.602 | main.cpp:4339 | 0.15 (ULTRA) | SUSPICIOUS | no code change — `ivMode=0` (IA3 §Top 3 #1) |
| ivVignetteRadius | 1.411 | main.cpp:4340 | 0.70 (ULTRA) | SUSPICIOUS | **applied**: 1.411→0.7 (live line 165) (IA3 §Top 3 #1) |
| motionBlurRadial | 0.965 | main.cpp:4285 | 0.2 (ULTRA) | SUSPICIOUS | no code change — inert while `motionBlurEnable=0` (IA3 §Notes) |
| motionBlurSpeedFactor | 1.902 | main.cpp:4286 | 0.3 (ULTRA) | SUSPICIOUS | no code change — inert while MB=0; above menu range (IA3 §Notes) |
| pbrIblAmbientWeight | 1.753 | main.cpp:4368 | 0.5 | SUSPICIOUS | **applied**: 1.753→0.5 (live line 191); read-site clamp still missing (IA3 §Top 3 #2) |
| pipeChainIntensity | 0.808 | main.cpp:4302, re-read at 4493 | 0.3 | SUSPICIOUS | no code change — inert while `pipeChainEnable=0`; **proposed**: dedupe the read (IA3 §Top 3 #3) |
| skinEnhanceEnable | 0 | main.cpp:4457 | c->skinEnhanceEnable (ULTRA 1) | SUSPICIOUS | **proposed**: enable or confirm the asymmetry with hairEnhanceEnable=1 (IA3 §Table) |
| ssaoEnable | 0 | main.cpp:4264 | c->ssaoEnable (ULTRA 1) | SUSPICIOUS | **proposed**: set 1 to honour `qualityPreset=3` (IA4 §Top 3 #1) |
| vehEnvIntensity | 0.400000 | main.cpp:4010 | 1.0f (unreachable; clamped to 0.4) | WRONG-DEFAULT | **proposed (code)**: declare 0.4 as the default (IA4 §Top 3 #3) |
| vehPrelightFallback | 0.000000 | main.cpp:4374 | 0.15f | SUSPICIOUS | **applied**: 0→0.15 (live line 297) (IA4 §Top 3 #2) |
| waterReflectionFarClip | 1000.000000 | main.cpp:4514 | 1000.0f | DEAD | no code change — menu row deleted as dead (IA4 §Notes) |
| waterUnderwaterFog | 1.000000 | main.cpp:4505 | 1.0f | DEAD | no code change — menu rows only (IA4 §Notes) |

Table rows: **44** (42 distinct keys; `defaultCbShaderHygiene` is listed once per section). Not every audit-SUSPICIOUS key is corrected: 18 remain at their audited value, 18 are DEAD, 1 is WRONG-DEFAULT.

Cross-report discrepancy: the `[SkyGfx]` copy of `stateBaselineEnable` was rated **OK** by IA4 §Table ("explicit off") while IA1 rated the `[Core]` copy SUSPICIOUS; both copies now read 1 in the live INI (lines 3, 254).

---

## 3. Corrected in the INI vs needing code changes

### 3.1 Corrected in the live INI (2026-12-22): 7 keys, 9 lines

| Key | Old | New | Live line(s) |
|---|---|---|---|
| defaultCbShaderHygiene | 0 | 1 | 2 (`[Core]`), 90 (`[SkyGfx]`) |
| stateBaselineEnable | 0 | 1 | 3 (`[Core]`), 254 (`[SkyGfx]`) |
| chromeF0 | 1.0 | 0.56 | 74 |
| envPower | 128 | 20 | 113 |
| ivVignetteRadius | 1.411 | 0.7 | 165 |
| pbrIblAmbientWeight | 1.753 | 0.5 | 191 |
| vehPrelightFallback | 0 | 0.15 | 297 |

The two duplicated keys were corrected in both sections (verified in the live INI); the dispatch named "both sections" only for `defaultCbShaderHygiene`, but `stateBaselineEnable` is likewise duplicated and both copies are now 1 (IH §FM-12 lists both as `[Core]` + `[SkyGfx]` keys).

### 3.2 Needs code changes (grouped by owning file)

**`src/core/main.cpp`** (parser, defaults, clamps)
- `vehEnvIntensity`: the non-legacy default is declared `1.0f` at `main.cpp:4010`, but `clampEnvSliderRanges` (`main.cpp:371-375`, called at `:4014`) pins it to ≤0.4; the menu reset default is also 0.4 (`debugmenu_ui.cpp:4088`). The declared default is unreachable and should be 0.4 (IA4 §Top 3 #3, WRONG-DEFAULT).
- `shadowFilterQuality`: parsed at `main.cpp:4812` but no render path consumes it, while `debugmenu_ui.cpp:2901-2903` promises "1 = PCF, 2 = soft PCF" (IA1 §Top 3 #1).
- `pbrIblAmbientWeight`: no clamp at the read site `main.cpp:4368`, so hand-edited values above the menu max 2.0 pass through untouched (IA3 §Top 3 #2).
- `pipeChainIntensity`: read twice, `main.cpp:4302` and `main.cpp:4493`; changing the default at the first site does not change the effective fallback at the second (IA3 §Top 3 #3).

**`src/render/postfx.cpp`**
- `ivCurves`, `ivSaturation`: reserved grade bits only (`postfx.cpp:4489-4490`, `:4514-4515`); no shader stage consumes them (IA3 §Notes).

**`src/render/shadows.cpp`**
- `shadowPed` / `shadowVehicle`: resolve through `Shadows_GetPedShadows` / `Shadows_GetStencilShadows` (`shadows.cpp:532-533`), which have no caller (IA1 §Per-key table).
- `shadowFilterQuality` is stored in the shadow config but has no consumer (IA1 §Top 3 #1).

**`src/core/debugmenu_ui.cpp`**
- `shadowFilterQuality` row text promises filtering that never happens (IA1 §Top 3 #1).
- `ivCurves` row is already labelled "[dead]" (`debugmenu_ui.cpp:3317`) (IA3 §Notes).
- `debugOverlay` is read outside the parser (`debugmenu_ui.cpp:6710`) (IA2 §Table); IH §FM-23 tracks it as an external reader that bypasses tracking and save.

Everything else in the 44-row table is inert or a deliberate in-range value: no code change, though IH's P5 would retire the DEAD keys.

---

## 4. Structural recommendations (ini-hardening.md, ranked)

**P1 — One declarative key registry (`KeyDesc`).** A single table with one row per INI key (`section, key, type, target, def, lo, hi, flags, aliasOf, owner`) drives `readIniFile`, `saveConfigTo`, `ADD_IF_MISSING`, the fresh-INI writer, `kKeyDefaults`, `ClampMenuRanges`, the ImGui and legacy menu rows, and `ini_map.py`'s expected map. It prevents FM-01/03/04/05/06/09/10/11/12/13/14/19/20/21; touches a new `src/core/configKeys.h/.cpp` plus `main.cpp`, `debugmenu_ui.cpp`, `presets.cpp`, `skygfx.h` and `ini_map.py`; effort L–XL (278 reads + 318 saves + 102 ADD + menu rows), low risk only if introduced as a parallel table first (IH §P1).

**P2 — Typed read helper that cannot self-fallback.** Replace `readint(cfg.get(sec, key, ""), c->field)` with `ReadKey(cfg, K::EnvFresnel)`, taking the default from the registry row rather than the destination; keep the raw readers private (or `[[deprecated]]`) and ban `cfg.get(` outside the registry with a lint/CI regex. It prevents FM-01, FM-02, and lets the helper reject NaN/overflow (FM-07/08) and be typed (FM-09); touches `configKeys.*` and `main.cpp` as a caller; effort M after P1 (S for the lint) (IH §P2).

**P3 — Startup validation report, and the same checks in CI.** A one-shot report driven by the registry that checks unknown sections/keys, non-canonical sections, duplicate keys, empty values, non-numeric/NaN/inf/hex-in-decimal values, out-of-range values, default disagreements across all registries, read-but-never-saved and saved-but-never-read keys, menu-vs-registry range mismatches, and dead keys. `ini_map.py` already covers the static half (OK/NO-DEFAULT/DEAD/MISSING); the runtime half is a `dbglog` report after `readIniFile`. It is the safety net while P1 migrates every other failure mode; effort S–M (IH §P3).

**P4 — Section ownership and alias policy.** Declare `[SkyGfx]` canonical and every other section either an owned home or a deprecated alias; one canonical location per key, explicit logged precedence, migration that *moves* the value instead of materialising a shadow copy, a section-aware unknown-key tracker, and normalised case matching. It prevents FM-12/13/14/15/23; touches `main.cpp` (`iniGet2`, `TrackingIni`, the per-section blocks, `ADD_IF_MISSING`), `ini_parser.hpp` or a wrapper, and `debugmenu_ui.cpp`; effort M (IH §P4).

**P5 — Per-key save policy and a single writer.** Each registry row declares `PERSIST`, `DERIVED`, `DEPRECATED` or `HIDDEN`; `saveConfigTo` becomes the only writer and `MenuWriteMissingIniKeys` plus the `WritePrivateProfileStringA` block are deleted, with `debugOverlay`/`forwardPlusFallback` given registry entries. It prevents FM-19/20/11; touches `main.cpp:5228-5724`, `debugmenu_ui.cpp:6139-6176`, `forwardplus.cpp`, `normalmap.cpp`; effort M (IH §P5).

**P6 — Registry-driven clamp applied at the setter.** One NaN-safe `SetKey(Config*, id, value)` (`if(!(x >= lo)) x = lo;`) with a one-shot log of key/raw/clamped/source is the only mutation path for INI, menu, legacy menu, preset, reload and save; the duplicate ranges in `ClampMenuRanges` and the per-read `if(c->x < ...)` blocks are deleted. It prevents FM-05/06/07/03; touches the four clamp helpers (`main.cpp:362, 386, 446, 462`), `debugmenu_ui.cpp:5814` and every read site; effort M after P1 (IH §P6).

**P7 — Test INI corpus and round-trip property test.** There is no INI fixture in the repo today; a proposed `tests/ini/` would hold legacy, modern-full, modern-minimal, section-drift, GTAIV-migration, shadows-migration, pathological (duplicate/repeated/lowercase/nan/inf/overflow/hex/sentinels) and out-of-range fixtures, parsed against a golden JSON with `parse → save → parse` idempotence. It locks P1–P6 in and catches FM-14/16/22 regressions; touches `tests/ini/`, `ini_map.py` (or a new `tools/ini_test.py`) and CI; effort S–M (IH §P7).

**P8 — Move process globals into `Config` (per-slot state).** Move `ps2ModulateGlobal`/`dualPassGlobal` writes and the rest of DA1-02's latched globals (`forceWindShader`, `disableClouds`, `iCanHasSunGlare`, `g_noiseQuality`, …) into `Config` (append-only) or a per-slot `GlobalSettings` array, deriving capability flags per load instead of latching them. It prevents FM-17/18; touches `main.cpp`, `extendedplg.cpp`, `waterPipe.cpp`, `forwardplus.cpp`, `debugmenu_ui.cpp`, `skygfx.h`; effort M, mechanical but wide (IH §P8).

---

## 5. Re-running the audit

`tools/ini_map.py` is read-only with respect to the INI and sources; it only writes the files named by `--md` / `--json` (`IM:2-11`).

```bash
python tools/ini_map.py                        # Markdown table on stdout
python tools/ini_map.py --md docs/ini_map.md   # write the Markdown map
python tools/ini_map.py --json out.json        # machine-readable map (sections, consumers, verdicts, counts)
python tools/ini_map.py --ini OTHER.ini --src src   # audit a different INI or source tree
```

What the output contains (`IM:477-511`): a counts header (`ini_keys`, `ok`, `dead`, `no_default`, `keys_with_literal_default`, `code_only_keys`, `unparsed_idioms`, `generic_accessors`), the per-key table `section | key | ini value | consumers | code default | verdict`, the code-only ("MISSING") table, unparsed consumer idioms, and generic accessors. Verdict semantics are in §1 above (`IM:48-56`); matching is exact and case-sensitive (`IM:63-64`); `[SkyGfx]` fallbacks from `iniGet2`/`readint2`/`readfloat2` are attached to the `[SkyGfx]` row marked "(fallback)" (`IM:35-37`, `IM:428-435`).

To reproduce this consolidation: run the tool on the live INI, then re-read IA1–IA4 for the semantic verdicts and IH for the structural proposals. The tool's one-line summary goes to stderr; the full map to stdout (`IM:615-620`).
