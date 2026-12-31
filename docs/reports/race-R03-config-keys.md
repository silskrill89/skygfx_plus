# Race R03 — Config keys (Race/World)

Date (UTC): 2026-12-25  
Scope (write): `src/skygfx.h`, `src/core/main_config.cpp` only (+ this report).  
Plan refs: `docs/plans/mcla-sa-definitive-edition-plan.md` §8.2/§8.3, §9 P0 R03, §10, §11 locks, §15.

## Key table (16 keys)

| Field | Type | Default | Range / clamp | INI section (primary) | Fallback read | legacyFaithful |
|---|---|---:|---|---|---|---|
| `raceEnable` | int | 0 | 0/1 | `[Race]` | `[SkyGfx]` | forced 0 |
| `raceUnlockMode` | int | 0 | 0=story,1=always,2=never | `[Race]` | `[SkyGfx]` | kept (safe default) |
| `raceHudEnable` | int | 1 | 0/1 | `[Race]` | `[SkyGfx]` | kept |
| `raceRouteLineEnable` | int | 1 | 0/1 | `[Race]` | `[SkyGfx]` | kept |
| `raceUnits` | int | 0 | 0=km/h (plan §5.4), 1=mph | `[Race]` | `[SkyGfx]` | kept |
| `raceDifficulty` | int | 1 | 0=easy,1=normal,2=hard (§8.2) | `[Race]` | `[SkyGfx]` | kept |
| `raceOpponentsEnable` | int | 1 | 0/1 | `[Race]` | `[SkyGfx]` | kept |
| `raceRubberbandEnable` | int | 1 | 0/1 | `[Race]` | `[SkyGfx]` | kept |
| `raceRubberbandStrength` | float | 1.0 | 0..1 (NaN→0.0, then clamp) | `[Race]` | `[SkyGfx]` | kept |
| `raceDataDir` | char[64] | `"race"` | sanitised: strip quotes/WS; reject empty/abs(`/` `\`)/`:`/`..`; NUL-term; fallback `race` | `[Race]` | `[SkyGfx]` | kept (sanitised) |
| `raceProgress` | int | 0 | >=0 | `[Race]` | `[SkyGfx]` | kept |
| `raceGateDebug` | int | 0 | 0/1 | `[Race]` | `[SkyGfx]` | kept |
| `worldAssetPackEnable` | int | 0 | 0/1 | `[World]` | `[SkyGfx]` | forced 0 |
| `worldZoneEnable` | int | 0 | 0/1 | `[World]` | `[SkyGfx]` | forced 0 |
| `betaRestoreEnable` | int | 0 | 0/1 | `[World]` | `[SkyGfx]` | forced 0 |
| `worldDataDir` | char[64] | `"asset_packs"` | sanitised (same rules); fallback `asset_packs` | `[World]` | `[SkyGfx]` | kept (sanitised) |

Notes / plan-confirmations:
- `raceUnits` default 0 = km/h per plan §5.4 ("km/h default, mph option") and §8.2.
- `raceDifficulty` default 1 (normal) chosen as the safe middle of the plan's 0/1/2 range (§8.2 names the range; no explicit default stated). 
- `raceRubberbandStrength` default 1.0f (full configured strength) within plan-stated clamp 0..1; NaN is guarded (fails comparison -> 0.0f).
- Plan §8.2 names `[SkyGfx]` for keys; instruction requested `[Race]`/`[World]` primary with `[SkyGfx]` fallback (like `uiPreset`). Implemented that way: write/ADD_IF_MISSING/fresh-INI use `[Race]`/`[World]`; read falls back to `[SkyGfx]`. No conflict with plan (more specific sections, compatible fallback).

## Wiring (end-to-end)

- `src/skygfx.h`: appended 16 fields at end of `struct Config` (after `uiPreset[16]`), keeping existing layout/order intact. No existing offsets changed.
- `src/core/main_config.cpp`:
  - `sanitizeRaceWorldDirName()` — strips quotes/ASCII whitespace, rejects empty/absolute/`:`/`..`, bounded copy, NUL-terminates, falls back to default.
  - `clampRaceWorldConfig()` — clamps all int ranges, NaN-safe float clamp for `raceRubberbandStrength`, sanitises both dir strings. No allocations.
  - `readIniFile()`: reads from `[Race]`/`[World]` with `[SkyGfx]` fallback; defaults as above; strings bounded via `sanitizeRaceWorldDirName`; calls `clampRaceWorldConfig()`.
  - `applyLegacyFaithfulOverrides()`: forces `raceEnable=0`, `worldAssetPackEnable=0`, `worldZoneEnable=0`, `betaRestoreEnable=0` (other race/world keys keep safe defaults).
  - `refreshIni()`: calls `clampRaceWorldConfig()` and emits one-shot receipt:
    `[RaceWorldCfg] raceEnable=%d unlockMode=%d raceDir="%s" worldPacks=%d zones=%d beta=%d worldDir="%s"`
  - Fresh-INI writer: writes `[Race]`/`[World]` sections with documented defaults (quoted dir strings).
  - `ADD_IF_MISSING`: absent-only for all 16 keys; does not clobber a value present in either `[Race]`/`[World]` or `[SkyGfx]` fallback.
  - `saveConfigTo()`: clamps/sanitises then writes all 16 keys (quoted dir strings).

## Hardening

- Bounded `strncpy` + explicit NUL for all string paths (`uiPreset` pattern).
- Dir strings reject `..`, absolute (`/` or `\`), and any `:` (drive) -> fallback default.
- NaN-safe float clamp (`!(x >= 0.0f)` catches NaN) for `raceRubberbandStrength`.
- No static pointer to config slots; all helpers take `Config *c` / live config.
- No heap allocations.
- `legacyFaithful` forces the four enable gates to 0 (plan §8.2/§11/§12.13).

## Build / validation

(Pending — see command log below.)

### Command
- Pre-check (no gta_sa running):
  - `powershell.exe -NoProfile -Command "Get-Process -Name gta_sa -ErrorAction SilentlyContinue | Format-Table -AutoSize"` (exit 1, no output = no process)
- Build (retry policy: up to 3 on transient locks; 1 attempt needed):
  - `cd C:/Dev/shaisse_hub/skygfx_plus && python tools/fast_build.py --fastest 2>&1 | tail -40`

### Result (verbatim summary)
- Exit code: 0
- Errors: none (0 failed shaders; MSBuild completed; deploy completed)
- Output (tail): `0 compiled, 96 up-to-date, 0 failed` / `MSBuild Release|Win32 (incremental)` / `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,128,320 bytes) (190.34s)` / `ASI already deployed (3,128,320 bytes - post-build)` / `Build Summary (193.67s total)`

### ASI stat
- `E:\games\gtasa_skygfx_plus\skygfx.asi`
- Size: 3,128,320 bytes
- LastWriteTimeUtc: 2026-12-25 18:48:50 UTC

### Grep (key names present in deployed ASI)
All present (`True`): `raceEnable, raceUnlockMode, raceHudEnable, raceRouteLineEnable, raceUnits, raceDifficulty, raceOpponentsEnable, raceRubberbandEnable, raceRubberbandStrength, raceDataDir, raceProgress, raceGateDebug, worldAssetPackEnable, worldZoneEnable, betaRestoreEnable, worldDataDir, [RaceWorldCfg]`.

## Diff summary (my changes only)

Working tree note: repo was already dirty with many unrelated in-progress changes before this task; I did not touch them. My edits are limited to the two allowed source files.

- `src/skygfx.h`
  - Appended 16 config fields at end of `struct Config` (after `uiPreset[16]`), preserving existing layout/order. Added R03 comment block.
- `src/core/main_config.cpp`
  - Added `sanitizeRaceWorldDirName()` (quote/WS trim, reject empty/absolute/`:`/`..`, bounded NUL-term, fallback).
  - Added `clampRaceWorldConfig()` (int range clamps; NaN-safe `raceRubberbandStrength` clamp 0..1; sanitises both dir names).
  - `applyLegacyFaithfulOverrides()`: force `raceEnable/worldAssetPackEnable/worldZoneEnable/betaRestoreEnable = 0`.
  - `readIniFile()`: read 16 keys from `[Race]`/`[World]` with `[SkyGfx]` fallback; bounded defaults; sanitize dirs; `clampRaceWorldConfig()`.
  - `refreshIni()`: clamp + one-shot `[RaceWorldCfg] raceEnable=%d unlockMode=%d raceDir="%s" worldPacks=%d zones=%d beta=%d worldDir="%s"`.
  - Fresh-INI writer: new `[Race]`/`[World]` sections with documented defaults (quoted dir strings).
  - `ADD_IF_MISSING`: absent-only for all 16 keys (checks primary+SkyGfx fallback).
  - `saveConfigTo()`: clamp/sanitise then persist all 16 keys (quoted dir strings).

## Validation notes / skips
- No gta_sa.exe running at build time (checked). No live `E:\games\gtasa_skygfx_plus\skygfx.ini` touched.
- Runtime/boot receipt verification not performed (no game launch requested; build-only validation requested).
- Did not run broader tests.

