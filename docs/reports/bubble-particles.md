# Bubble / droplet particles (2026-12 screenshot)

## Scope / constraints
- Game NOT running; no build/taskkill/INI writes.
- Write scope honored: no code edits. Inspected `src/render/waterPipe.cpp`, `src/render/water_upload.cpp`, `src/render/water_resources.cpp`, `shaders/ps/Water_Parallax.hlsl` (all unrelated to this effect) and traced the actual owner.
- Evidence: `docs/reports/live-capture.md`, `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`.

## Screenshot / capture
- Target: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_gpY8dENDlB.jpg` (2026-12-26 20:20:13.672, capture row in `docs/reports/live-capture.md:54`).
- Scene per task: residential street, 07:41, damaged gray car, tutorial "Walk into the red marker to continue". Capture flags: `GLOBAL_JUMP ratio=1.436 dGlobal=+30.63; GAMEPLAY_JUMP dGameplay=+26.80` (`live-capture.md:94-95`).
- Weather/log state around shot (not rainy): `SysDump` `wx=14/2@0.69` (SA weather 14 = SUNNY_COUNTRYSIDE, interpolating to 2), `w` not 8/16 rain (`skygfx_dbg.log:6604` = `[20:20:13.212] ... wx=14/2@0.69 ...`). Earlier same window: `wx=14/2@0.64` (`:6458`), `wx=14/2@0.67` (`:6473`). Live-capture latest state also shows clear `WxHour ... w=0->0 ...` at a later sample (`live-capture.md:121`).

## What the bubbles are (root cause)
**Neo screen water-drops overlay** (`src/render/neoWaterdrops.cpp`), NOT water surface (`waterPipe`/`Water_Parallax`), NOT corona/particle sprite world renderer.

Direct receipt (same second as screenshot):
- `skygfx_dbg.log:6605` `[20:20:13.288] [WATERDROPS] overlay drew 700 quads, frontBuffer raster=07570B40 2048x2048`
- `skygfx_dbg.log:6469` `[20:20:11.264] [WATERDROPS] overlay drew 956 quads, frontBuffer raster=07570B40 2048x2048`

How it renders (matches "circular gray translucent bubble/droplet particles with highlight rings"):
- `WaterDrops::Render` (`neoWaterdrops.cpp:803+`, log emit at `:903`) draws screen-space quads (`DROPFVF` XYZRHWTEX2, `:90`) using frontbuffer raster sampled via `ms_tex` (`:893-904` sets `ms_tex->raster = CPostEffects::pRasterFrontBuffer; CPostEffects::UpdateFrontBuffer()`; draws at `:897`).
- Stage 0 = drop mask texture, stage 1 = screen/frontbuffer (`:882-892`), alpha blended SRCALPHA/INVSRCALPHA (`:891-892`). Mask-shaped refraction quads look like translucent droplets/rings; when over bright/washed sky+scene they read as gray/bubbly highlights.
- Enabled/gated by `config->neoWaterDrops` in the hook (`neoWaterdrops.cpp:227-230`) and preset-owned config.

Why it fires (sources present in code):
- Rain spray only when `!NoRain() && CWeather__Rain != 0.0f && ms_enabled` (`neoWaterdrops.cpp:622-640`, `NoRain/NoDrops` `:520-536`) — **not** the trigger here (sunny wx=14, no rain).
- Water splash/audio/particle hooks (active regardless of rain): hydrant/fountain/fnt_tme audio `RegisterSplash` resets `ms_splashDuration` to 20/10 (`:236-256`, `RegisterSplash` `:359-368`, spray drains at `:638-657`); `FxSystem` water splash callsites (`:268-285`); `AddParticle` hook for `prt_watersplash/prt_boatsplash/prt_wake/prt_blood` at multiple callsites (`:293-335`, distance-scaled `FillScreenMoving` amount clamped to 50 => can place many drops per event). `sprayWater/sprayBlood` static bools are never set true (`:97-98`).
- `FillScreenMoving` places moving drops with 2000ms ttl (`:579-620`); splash path places 10000ms drops (`:647-651`). This explains persistence/accumulation (700-956 quads).

Most plausible trigger for this exact scene: damaged car / nearby fire-hydrant or water-splash/wake particle source near camera (Grove Street/residential). Hydrant/fountain audio events reset `ms_splashDuration` repeatedly (`RegisterSplash` has no cooldown) so splash spray can run continuously while in range; watersplash/wake AddParticle hooks can also burst-fill. (No per-trigger log exists, so trigger source is inferred from code paths + scene; the overlay identity is confirmed by log.)

## Not the cause (checked)
- `src/render/waterPipe.cpp`, `src/render/water_resources.cpp`, `src/render/water_upload.cpp`, `shaders/ps/Water_Parallax.hlsl`: no neoWaterDrops/screen-drop logic; they handle water surface mesh rendering only.
- Corona/particle world renderers (`src/render/corona*`) not edited/owned here; log shows normal corona/pointlight state, no bubble sprite evidence.

## Config / ownership
- Enabled by preset 14 "Maximum (Default)": `src/core/presets_table.cpp:132` sets `neo water drops ON` (`1`) for preset `Maximum (Default)` (`:98-137`, format doc `:27-30`).
- Config plumbing: `src/core/main_config.cpp:1370/1421/1889-1893/3309`, `src/core/presets.cpp:67/131`, `src/skygfx.h:319/380`, menu `src/core/menu_settings.cpp:190`.
- `docs/reports/live-capture.md` confirms active preset `Maximum (Default)(14)`.

## Fix (out of write scope)
No in-scope code fix (water pipe/shader not responsible). Minimal fix options (needs owner of the target file):

1. **Config/preset (smallest):** set preset 14 `neoWaterDrops` to `0` in `src/core/presets_table.cpp:132` (and audit other presets that intentionally want it). User/another lane owns INI/preset edits; do not apply here.
2. **Code (correct behavior, in `src/render/neoWaterdrops.cpp`, OUT OF SCOPE):** prevent spurious continuous spraying on dry gameplay. Minimal proposal: add cooldown/rate-limit to `RegisterSplash` (don't reset `ms_splashDuration` every audio tick; e.g. only if expired/near-expired), and/or cap per-frame `FillScreenMoving` burst / require stronger evidence of actual water contact; optionally gate screen-splash spray by `CWeather__Rain > 0 || active water-contact source` instead of unconditional `ms_splashDuration` drain from hydrant spam. Keep blood gating intact (`neoBloodDrops` already checked). Also consider logging trigger source once when `dbglog_throttle("neodrops_src")` to make future diagnosis deterministic.
3. **Alternative quick runtime workaround:** set `neoWaterDrops=0` in the active INI/profile (owned elsewhere).

## Validation
- No C++/shader edits performed, so no `cl /Zs` / shader check run (per instructions).

Fix type: root-cause only (out-of-scope; config/code fix proposal documented) | Duration: ~session | Files: docs/reports/bubble-particles.md
