# Water near-camera break fix

## Symptom (evidence)
- Screenshot: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_dZwXLmiHU9.png` (2026-12-26 21:17:03, HUD 12:45, $401, pale sand beach; crop `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\water_crop.png`).
- Visual: flat teal-green horizontal water band across sand behind truck with perfectly uniform flat colour and hard straight top/bottom edges (no waves/shore blend/reflection); plus two long black rectangular bars and one black parallelogram sharp artifact on the sand near the truck.
- Archived log `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-26_211931.log` around 21:17:01-15:
  - `[Water] depthValid=1 src=prepass clipZ=2 reflMix=0.34`
  - `[SkyRT] water.draw: cam=... RT0=1920x1080 fmt=21 vp=1920x1080@0,0 ZT rw=1 drv=1 dev=1 ZW rw=0 drv=0 dev=0 FOG rw=0 drv=0 dev=1`
  - `[WaterDraw] ... tier=3 depth=1 dsrc=2 body=1 style=2 stages=0x17 rt=1 fog=1`
- Live INI context (from task): `waterStyle=V`, `waterWaveHeight=0`, `waterQuality=3`, `depthPrepassEnable=0`, `heightFogEnable=1` (forces quarter-res depth prepass), `waterReflectionMix/waterFresnelSplit` defaults.

## Root cause

### 1) Black rectangular/parallelogram water-quad artifacts = SM3.0 `pow(0,y)` NaN
- `shaders/ps/Water_Parallax.hlsl` used `pow()` with a base that can be exactly 0. On D3D9/SM3.0 `pow(0,y)` evaluates as `exp2(y*log2(0))` -> NaN; NaN propagates as black output in SM3.0 (project rule).
- Active style was V (`style=2`), but the unsafe pattern existed in shared/all-style paths:
  - `WaterSunSpec` (`Water_Parallax.hlsl:~1091` pre-fix): `pow(saturate(NdotH), specPow)` and the wide lobe used the same unguarded base. NdotH is 0 for many pixels (no spec lobe) -> NaN poisoned highlights / whole pixel.
  - V cell mask (`~1621`): `pow(saturate(t1.w), max(profileParams3.x,1.0))` (height channel can be 0). Exponent was floored but base was not; NaN cellMask -> NaN normal `N` -> NaN whole pixel.
  - GTA5 cell mask (`~1813`): `pow(max(cellVal.x,cellVal.y), max(profileParams3.x,1.0))` (cellVal can be 0).
  - Xbox fresnel (`~1271`): `pow(saturate(1.0-NdotV), max(waterParams.z,1.0))` (base 0 at straight-on view).
  - IV legacy opacity (`~1508`): `pow(saturate(lop), 0.25)`.
- This matches "black rectangular bars and one black parallelogram sharp artifacts..." (water-mesh quad shapes rendered as black NaN pixels).

### 2) Flat teal band / hard straight edges near camera = untrusted partial-prepass depth fallback has no shore signal
- Water took the partial quarter-res prepass depth fallback (`src=prepass`, `dsrc=2`, c8.z=2) because full INTZ copy was unavailable; `heightFogEnable=1` forces the quarter-res prepass path and the prepass covers PBR building/vehicle meshes only (terrain/sand is far-clear = 1.0). `waterPipe.cpp:742-759` selects `g_ssaoDepthTex` as fallback and classifies it as partial (src=2).
- `WaterColumnSetup` (`Water_Parallax.hlsl:~682-760`) correctly distrusts partial far-clear samples (`trust = saturate(1.0 - max(col.z - S.viewZ, 0.0) / span)` -> 0 for sand/shore pixels whose prepass depth is far-clear), then falls back to a distance-graded fake column (`fbThick/fbDeep`) with `frontFade=0`.
- For a near-camera untrusted pixel (small `distFactor`) this produced a fixed-ish shallow fake thickness (~1.5m), `deepFactor` ~0.22, `frontFade=0`, and `shoreFade` based on fake thickness. In fresnel-split mode (default, `waterFresnelSplit=1`, `qualityParams.w`=1) `WaterBodyOpacity`/`WaterSplitLobes` use `frontFade`/thickness but no shoreFade; with `frontFade=0` there is no shore/junction softening. Result: the water quad renders as a uniform teal body (distance-graded, no real shore/depth variation) with hard geometric quad edges over sand. This is the "flat teal-green horizontal water band... hard straight top/bottom edges".
- Secondary: the partial prepass is quarter-res and point/linear-sampled by screen UV (s2); the trust ramp already clamps it, but with no terrain coverage the near-camera shore has no usable real depth at all.

## Fix (minimal, in scope)

### `shaders/ps/Water_Parallax.hlsl`
- Guarded all SM3.0 `pow()` bases away from 0 (kept saturate ceiling): `max(saturate(x), 1e-4)` in `WaterSunSpec` (shared, all styles), Xbox fresnel, V cell mask, GTA5 cell mask, IV legacy opacity. Prevents NaN->black quads. (See `WaterSunSpec` ~line 1095, Xbox fresnel ~1288, V cell mask ~1631, GTA5 cell mask ~1822, IV legacy ~1518.)
- `WaterColumnSetup` partial-depth untrusted fallback: when `depthSrc==2` (partial prepass) and `trust` is low, soften only the near-camera untrusted case (`soften = untrusted * saturate(1.0 - S.distFactor*3.0)`): shrink fake `fbThick`/`fbDeep`, add a small `C.frontFade` (`0.25*soften`) so the fresnel-split body/junction does not become a solid slab and quad edges stop reading as hard bands. Trusted samples still win (`C.frontFade = max(C.frontFade, col.y*trust)`; `thickness/deepFactor` lerped by `trust`). Full INTZ (`src=intz`, depthSrc==1) and the no-depth path are unchanged. (WaterColumnSetup ~lines 718-768.)

### Not changed / preserved
- waterStyle V/IV/GTA5/Xbox entry points, `waterWaveHeight=0` flat identity, legacyFaithful bypass, SM3.0/NaN guards, existing receipts (`[Water]`, `[WaterDraw]`, `[Water] depth fallback`), c8 depth-source semantics (0/1/2), s2 sampler selection, alpha blend tier behavior, and state restore unchanged.
- No C++ behavior changed in this lane (the C++ fallback/receipt code was only inspected).

## Out-of-scope proposal (exact)
- Best real fix for shore depth is full-scene depth for water (`src=intz`, c8.z=1). The C++ already tries INTZ first (`waterPipe.cpp:703-741`, `PostFX_CopyDepthToTexture` + `WaterClassifyDepthSrc`) and falls back to prepass when INTZ copy is unavailable. The INTZ copy / depth-source availability is implemented outside write scope (`src/render/postfx_depth.cpp`, `src/render/postfx_prelude.cpp`, `src/render/postfx_colourfilter_modern.cpp`): ensure INTZ depth copy is available for the water draw (or provide a full-scene depth texture) so `g_waterDepthSrc==1` and partial-prepass clamp is not needed on shores. `heightFogEnable=1` forces quarter-res depth prepass in the colourfilter/modern prepass path (out of scope) — do not regress perf by enabling extra full-res copies globally without budgeting.

## Validation
- `python tools/fast_build.py --check-shaders` (read-only): **113 passed, 0 failed** (includes `Water_Parallax.hlsl [main_xbox/main_iv/main_v/main_gta5]`).
- No C++ files modified; `cl /Zs` not required/run for this lane.
- Did NOT run `tools/fast_build.py` (build/deploy) or taskkill/write `E:\games` (orchestrator-owned).

## Expected next-run receipts / checks
- No black water-quad artifacts near camera (NaN eliminated).
- Near-camera shore water no longer renders as a flat opaque teal slab/hard quad band when only partial prepass is available; it softens/blends through (improved prepass fallback behavior).
- Receipts remain truthful:
  - If INTZ becomes available: `[Water] depthValid=1 src=intz clipZ=1 reflMix=...` and `[WaterDraw] ... depth=1 dsrc=1 ...`.
  - If still on partial prepass (current config): `[Water] depthValid=1 src=prepass clipZ=2 reflMix=...` and `[WaterDraw] ... depth=1 dsrc=2 ...` (unchanged source), but visual artifact is mitigated; `[Water] depth fallback -> g_ssaoDepthTex ... src=prepass` may still appear as an existing throttled informational line, not an error.
- No new `[Water] ... error` receipts expected.

Fix type: shader robustness (SM3.0 pow NaN guard) + partial-prepass near-camera fallback softening | Duration: short focused lane | Files: shaders/ps/Water_Parallax.hlsl, docs/reports/water-near-camera-fix.md
