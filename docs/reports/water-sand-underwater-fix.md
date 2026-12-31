# Water: sand-coloured surface + pitch-black underwater fix

## Symptom (evidence)
- Contact sheet `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\cur_sheet.jpg`, session pid 15304:
  - **Tile 2** (`gta_sa_Bqv5NFN7rY.jpg`, 08:06 swim): the ENTIRE water surface renders as flat
    beige/sand with faint dark speckles — zero blue/teal/reflection/waves; water reads as dry sand.
  - **Tile 3** (`gta_sa_JxRHuE0Vdf.png`, 08:03, submerged): nearly pitch black — only a faint
    greenish sliver (bottom-right) + lit CJ + bubble speckles; no greenish underwater volume.
- Log (`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, pid 15304):
  `[Water] depthValid=1 src=prepass clipZ=2 reflMix=0.34` (never intz — partial quarter-res prepass),
  `[WaterDraw] ... tier=3 depth=1 dsrc=2 body=1 style=2 stages=0x17 rt=1 fog=1` (**fog=1 in EVERY
  [WaterDraw] line**, although the draw code forces fog OFF), `waterUseTimecycle = 0`,
  `waterTranslucency = 1.25`, `waterUnderwaterFog = 1.0` (INI, **no consumer anywhere**).

## Root causes (verified, not assumed)

### 1) Beige surface = near-camera soften collapsed the transmission lobe (PRIMARY)
`shaders/ps/Water_Parallax.hlsl` `WaterColumnSetup` (partial-prepass `depthSrc==2`, `trust≈0`
over all terrain/sand since the quarter-res prepass only covers PBR meshes):
the water-near-camera-fix lane (`docs/reports/water-near-camera-fix.md`) added
`fbThick = lerp(fbThick, max(shallowColor.w*0.12, 0.35), soften)` + `fbDeep -> 0.12`.
With this install's constants (`deepRange` c3.w = 20 m, `waterAlpha` = 1.0 because
`waterUseTimecycle = 0`, translucency 1.25, style V) that took the fake column from 6 m to 2.4 m
and `WaterBodyOpacity`'s bodyT from ~0.5 to ~0.2 on near-camera pixels. The fresnel-split
composite `F*env + (1-F)*[bodyT*body + (1-bodyT)*scene]` then resolved to ~70% REFRACTED SCENE —
the sand behind the sheet (V entry's `depthBlend.x = exp(-5*thickness)` is ~0 either way, so
`baseCol` stays `waterCol` and the ONLY scene-leak lever is `bodyT`). Result: dry-sand surface.
The soften was keyed on `distFactor` only (everything < ~40 m), i.e. the whole near view.

### 2) Underwater black — three contributors
- **`waterUnderwaterFog` (INI, default 1.0) was dead**: read by config/menu, never uploaded,
  never consumed. The below-path has `bodyT = 0` by design ("no layer between eye and surface"),
  so every water-covered submerged pixel passed the scene copy through UNTOUCHED — no greenish
  volume existed anywhere in the shader.
- **The water draw ran with D3DRS_FOGENABLE = TRUE on the device** despite
  `RwRenderStateSet(rwRENDERSTATEFOGENABLE, false)` in `water_upload.cpp`: an L1 (rw-cache)-only
  write no-ops when the cache already holds the value while the device has drifted — the exact
  three-layer failure class documented in `pipeline_state.cpp`/`waterPipe.cpp`. The restore
  (`waterPipe.cpp:348`) was L1-only too, so the drift was PERMANENT: every `[WaterDraw]` receipt
  proves `fog=1`. Underwater the game's dense fog then fogs the sheet along with the scene.
- Scene-side (OUT OF SCOPE, see below): the region NOT covered by the water plane (view rays
  below the horizon while submerged) is raw scene — far seabed fogged near-black by the game's
  underwater extra-colour-set fog; CJ/near seabed in the same frame are lit, so this is the
  scene/fog path (weather extra colour set 20 / postfx), not the water shader.

## Fix (in write scope)

### `shaders/ps/Water_Parallax.hlsl`
- **`WaterColumnSetup` body floor** (~lines 539-582): removed the column collapse
  (`fbThick`/`fbDeep` shrink). The untrusted partial-prepass fallback now FLOORS the fake column
  at a real open-water depth — `fbFloor = max(shallowColor.w*0.9, 15.0)` (=18 m at deepRange 20) —
  and re-derives `fbDeep` from the floored column. Near-camera bodyT returns to ~0.6-0.8
  (was ~0.2), so the split composite reads ~70-80% water body (dark navy-teal, graded) instead of
  ~70% sand. Trusted samples still win via `lerp(fbThick, col.x, trust)`; full INTZ (`depthSrc==1`)
  and the no-depth path are untouched. The near-camera junction soften is PRESERVED but reduced to
  what it was always meant to do: `C.frontFade = 0.25 * soften` (junction weights only, ~21% cost
  to bodyT/F) — it never touches the column again. SM3.0 pow() NaN guards untouched (no black quads).
- **Underwater volume** (~lines 1295-1314): new `WaterUnderwaterVolume()` — Beer-Lambert
  `fogT = saturate((1 - exp2(-dist * strength*0.06)) * below)` tinting the refracted scene toward
  the lit body colour. Applied at the four tier>=2 scene-sample sites: Xbox/IV
  (`behind = ...` after `WaterSampleBehind`, lines 1462/1602), V (line 1757), GTA5 (line 1958).
  `below == 0` → factor exactly 0 → above-water output bit-identical; strength 0 → pre-feature
  identity; `exp2` of a non-positive argument only (no NaN). Depth ~11.7 m half-vis at the INI
  default 1.0; the INI knob (0..4) is now live.
- **c7 register** (line 171 + header doc ~107-110): `underwaterParams : register(c7)` =
  (legacy camPos xyz, `waterUnderwaterFog` in .w). c7 was uploaded-but-unread since the rewrite.

### `src/render/water_upload.cpp`
- c7 upload (~line 614-626): `.w = saturate-NaN-guarded config->waterUnderwaterFog` in [0,4].
- Fog draw state (~line 865): `RwRenderStateSet(...)` (L1-only) →
  `pipeDeviceStateSet(D3DRS_FOGENABLE, FALSE)` — writes L1 + L2 (RW driver cache) + L3 (raw
  device), the project's own three-layer doctrine, so the draw actually runs fog-off as designed.

### `src/render/waterPipe.cpp`
- `WaterStateLeg` gained `fogEnable` (line 178); `s_waterAlphaStates` is now 9 states incl.
  `D3DRS_FOGENABLE` (line 215); `CaptureWaterStateLeg` snapshots it from BOTH the RW driver cache
  and the raw device (lines 235-250); `s_pendingWater` pre-seeds `TRUE`.
- Restore (lines 355-369): the L1-only `RwRenderStateSet(rwRENDERSTATEFOGENABLE, ...)` is replaced
  by `pipeDeviceStateSet(D3DRS_FOGENABLE, fogBack)` with a **device-first** resolve (L3 capture →
  L2 → L1): the frame gets back exactly the device state it had before the draw, and the
  L1/device drift that produced `fog=1` forever is healed instead of replayed.

## Not changed / preserved
- waterStyle V/IV/GTA5/Xbox entries, `waterWaveHeight=0` flat identity, legacyFaithful early-out,
  receipts `[Water]` / `[WaterDraw]` (unchanged format; `fog=` now truthful), c8 depth-source
  semantics 0/1/2, partial-prepass trust clamp (dsrc=2 still tolerated — INTZ NOT attempted),
  s2 sampler selection, alpha-blend tier behaviour, state restore pairing, no new texture fetches,
  no extra passes (helper is ~6 ALU on water pixels only). No perf path added.

## Validation
- `python tools/fast_build.py --check-shaders` → **113 passed, 0 failed** (includes
  `Water_Parallax.hlsl [main_xbox/main_iv/main_v/main_gta5]`).
- `cl /Zs` (VS2022 x86, include set from `build/skygfx.vcxproj`) on `waterPipe.cpp` +
  `water_upload.cpp` → **EXITCODE=0** (only pre-existing C4005 macro-redefinition warning).
- Did NOT run `tools/fast_build.py` (build/deploy), taskkill, or write `E:\games` (forbidden).

## Expected next-run receipts / checks
- **Surface**: swim view reads as water — dark navy/teal graded body over the sand with some
  seabed showing through (physically the steep-view path), NOT a flat beige field; no black quads;
  near shoreline still softened by `frontFade` (no hard teal slab). Receipts unchanged:
  `[Water] depthValid=1 src=prepass clipZ=2 reflMix=0.34`, `[WaterDraw] ... dsrc=2 ...`.
- **`[WaterDraw] ... fog=0`** from this build on (was `fog=1` — the drift is fixed; if `fog=1`
  reappears, another lane is moving D3DRS_FOGENABLE with a single-layer write).
- **Underwater**: water-covered pixels (surface seen from below, upper hemisphere) now tint to a
  greenish body-colour volume with distance (`waterUnderwaterFog = 1.0` default; set 0 to opt out),
  instead of passing the dark scene through untouched.
- **Known residual (out of this lane's write scope)**: submerged pixels NOT covered by the water
  plane (rays below the horizon) are raw scene. Evidence they are scene-side: CJ and the near
  seabed are lit in the same frame while the far seabed is black (game underwater fog range), and
  the water sheet cannot reach those pixels (double-sided draw, Z-test on, no full-screen quad).
  If tile-3-style blackness persists there, the follow-up belongs to the weather (extra colour
  set 20 fog colour/range) / postfx (black-crush) lanes — recommend `docs/reports/` handoff with
  this report.

Fix type: shader body-floor + underwater volume wiring + three-layer fog state integrity | Duration: single focused lane | Files: shaders/ps/Water_Parallax.hlsl, src/render/water_upload.cpp, src/render/waterPipe.cpp, docs/reports/water-sand-underwater-fix.md
