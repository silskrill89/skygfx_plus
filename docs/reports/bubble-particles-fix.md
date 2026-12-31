# Bubble Particles / Water-Drop Overlay Fix

## Root cause (recap)

Lane C root cause (`gta_sa_gpY8dENDlB.jpg`): the neo screen water-drop overlay in `src/render/neoWaterdrops.cpp` was being fed continuously by non-rain splash sources. `RegisterSplash()` unconditionally reset `ms_splashDuration` on every call (no cooldown/cap). Hydrant/fountain audio hooks (`CAEFireAudioEntityAddAudioEvent`, 20-frame duration) and water-splash Fx hooks (`CreateFxSystem`, 1-frame duration) fire repeatedly near camera, so `ms_splashDuration` never drained. `SprayDrops()` then spawned `FillScreenMoving(1.0f)` every frame while duration >= 0 (~30 moving drops/frame, 2000ms TTL), accumulating 700+ active quads in sunny weather (`[WATERDROPS] overlay drew 700/956 quads`, wx=14/2@0.69). `AddParticle` water hooks could also directly fill moving drops without rate limiting.

Rain path (`CWeather__Rain`-driven in `SprayDrops()`) was separate and is preserved.

## Changes

### `src/render/neoWaterdrops.cpp`

1. **File-static splash rate-limit state/helpers** (lines ~128-147): added wrap-safe tick helpers and counters (`s_lastSplashAcceptMs`, `s_lastSplashSpawnMs`, `s_splashBurstWindowMs`, `s_splashDropsThisBurst`, `s_waterDropsSuppressed`, `s_splashSpawnContext`, `NeoDropsLegacyFaithful()`, `NeoDropsTickDelta()`). No header/API changes (no `neoWaterdrops.h` exists; class decl lives in `src/render/neo.h` which is out of scope).

2. **`WaterDrops::RegisterSplash()` cooldown/cap** (lines ~399-438): when not `legacyFaithful`, accepts a splash reset at most once per 800ms (`GetTickCount()` wrap-safe unsigned delta), caps dwell to 8 frames, and refuses to extend an already-active longer splash. Suppressed resets emit bounded throttled receipt `[WaterDrops] suppressed splash reset (cooldown 800ms suppressed=%d)` (capped to 16 logs, also behind `dbglog_throttle`). Null point guard preserved; `legacyFaithful` takes original path.

3. **`SprayDrops()` splash spawn throttle** (lines ~707-769): rain path unchanged (`!NoRain() && CWeather__Rain != 0.0f && ms_enabled -> FillScreenMoving(weather amount)`). For the splash-duration path in non-legacy mode, spawns only every 120ms, only while `ms_numDropsMoving < 120` and burst < 80 drops/window (1s window reset), marks `s_splashSpawnContext` so only splash spawns are capped. `legacyFaithful` preserves original splash behavior (including commented III path).

4. **`FillScreenMoving()` moving-drop burst cap** (lines ~663-685): for non-legacy, non-blood, splash-context fills, returns when `ms_numDropsMoving > 120`; emits bounded receipt `[WaterDrops] moving-drop cap hit (moving=%d total=%d) throttling splash` (max 16 logs, min 2s interval, wrap-safe). Rain fills are not marked as splash context so rain is unaffected.

5. **`AddParticle` hook direct-fill rate limit** (lines ~312-359): non-blood water particle splash fills are rate-limited (150ms, wrap-safe) and skipped when moving drops already > 120; allowed fills set/restore `s_splashSpawnContext`. Blood path unchanged. Original `AddParticle.fun` is always called.

6. **`Reset()` cleanup** (lines ~1085-1094): resets splash cooldown/burst/suppression/context counters alongside existing `Clear()` + `ms_splashDuration = -1` so state does not leak across resets.

Safety/behavior notes: no per-frame log spam (throttled/bounded receipts only), no new heap allocations/leaks, no SEH added (no risky new SEH-needed deref patterns introduced; existing null guards preserved), no signature/API changes, `legacyFaithful` preserves old behavior.

### `src/core/presets_table.cpp`

- **Row 14 / `Maximum (Default)`** (line 128): changed `neoWaterDrops` from `1` to `0` (`// neo water drops OFF ... rain still works when enabled`). Other columns/presets untouched (IV rows already 0, others -1/unchanged).

## Expected receipts / visual (next run)

- Sunny/non-rainy weather (e.g. wx=14/2, rain 0): no continuous splash reset loop; overlay does not accumulate. `[WATERDROPS] overlay drew ...` should be absent or show small/zero transient counts (Render returns early when `ms_numDrops <= 0`), not `700/956 quads`. No floating bubble/droplet overlay in sunny weather.
- If splash hooks still fire near camera, bounded receipt may appear (cap 16): `[WaterDrops] suppressed splash reset (cooldown 800ms suppressed=N)`.
- If burst cap triggers: `[WaterDrops] moving-drop cap hit (moving=... total=...) throttling splash` (cap 16, >=2s apart).
- Normal rain: unchanged (rain spawn path still runs from `CWeather__Rain`/`ms_rainStrength` when enabled; not gated by splash context/cooldown).
- `legacyFaithful`: original splash acceptance/spawn behavior preserved.

## Validation

- `cl /nologo /Zs /EHsc` (VS2022 Enterprise x86, vcvars32) syntax check:
  - `src\render\neoWaterdrops.cpp` — **PASS** (exit 0; only pre-existing `skygfx.h(2)` `_CRT_SECURE_NO_WARNINGS` macro-redefinition warning).
  - `src\core\presets_table.cpp` — **PASS** (exit 0; same pre-existing warning).
- Not run (per instruction): `tools/fast_build.py`, no taskkill, no `E:\games` writes.

Fix type: targeted runtime rate-limit/cap + preset default flip (no refactor) | Duration: ~session | Files: src/render/neoWaterdrops.cpp, src/core/presets_table.cpp, docs/reports/bubble-particles-fix.md
