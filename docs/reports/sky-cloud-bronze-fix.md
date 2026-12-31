# Sky bronze/blue flash + flat grey cloud band fix

## Scope (as dispatched)
- `src/render/postfx_atmos.cpp` (GodRays path)
- `shaders/ps/CloudsPS.hlsl` (cloud sprite shader)
- `shaders/ps/GodRays.hlsl` (checked, no change needed)
- `src/core/main_scene.cpp` (cloud/sky hooks only; **no edits made** — preserved)
- No INI/menu/config/game settings edits. No build/deploy/taskkill.

## Evidence (archived log + screenshots)

### 1) Sky-only bronze/blue flash
- Screenshots (same second, 21:17:23):
  - `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_1RrGEbOdFs.png` (bronze/warm)
  - `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_Wal1mMMH1L.png` (blue/cool)
- Pixel stats (PIL): sky mean shifts warm `[174.9,162.1,120.1]` vs cool `[161.7,162.3,147.2]`; ground means essentially identical (`[66.5,48.3,35.3]` vs `[68.5,48.8,35.4]`) and horizon/ground structure unchanged. => sky-only pass, not global tonemap/grade.
- Archived log `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-26_211931.log` around 21:17:19-24:
  - `21:17:19.535 [GodRaysOut] mode=draw reason=ok sun=(0.742,0.001) c0=(0.696,0.001) vis=1.00 c1=(0.0025,0.97,0.75,1.00) c2=(20) gain=0.038 fb=2048x2048 ... dev(blend=1 src=2 dst=2) rw(blend=1 src=2 dst=2) n=15/32`
  - `21:17:13.616 [GodRaysOut] mode=skip reason=sun offscreen(margin) sun=(0.774,-0.486) ...`
  - GodRaysOut is session-capped/throttled (`kGodRaysOutMaxLines=32`, `dbglog_throttle`), so a single logged draw does not mean a single draw; the pass runs every frame when guards pass.
- Root cause: `DrawGodRays()` hard-rejected any sun outside the [0,1] screen rect (`postfx_atmos.cpp`, old `sun offscreen(margin)` guard) **after** already computing a continuous `sunVis` fade over a 0.5-UV margin. With the sun projected at the top edge (`y ~= 0.001`), sub-pixel/frame jitter pushes y across 0 => GodRays toggles ON/OFF frame-to-frame. GodRays is a fullscreen additive (ONE/ONE) pass that adds scene-colored light (warm) — most visible on bright sky, negligible on dark ground — matching the observed sky-only bronze/blue flash.

### 2) Flat grey cloud band / horizon seam
- Screenshot: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_tuMFcwbsMR.jpg` shows a flat horizontal grey cloud band across the horizon (sky_crop/tuMFcwbsMR evidence named in dispatch).
- Log (same session): cloud sprite batches are large horizon quads, e.g. `21:17:22.474 [SpriteQuad] tag=flush70CF20 count=15572 maxSize=2045px s0Bound=1 texSize=64x64 col=(0,0,0,255) ... maxWin=cloud`, `[SfFlushAddSum] cls=cloud forced=230`, `[SpriteWin] ev=open kind=clouds depth=1`. (Also 21:14 window per dispatch: count=13962 maxSize=2227px.)
- Code path: `CClouds__Render_hygiene` binds `CloudsPS` and calls `pipeBindNoise(9)` when `cloudNoiseFixOn` (`src/core/main_scene.cpp:1504-...`, unchanged). `pipeBindNoise` uploads non-zero c49-c52 (drive != 0, e.g. c51.w densityK=0.6, c49.z coverage=0.45).
- Root cause: `CloudsPS.hlsl` `CloudTileOK()` trusted the c52.w resolution signal as authoritative when present and **skipped the live s9 probe**. If s9 was unbound/black for a draw while c52.w was still signalled (size known) — or any dead-tile case masked by the signal — `tileOK` returned 1. The noise field then sampled zeros => `mask == 0`, so `fieldCov = lerp(1, mask, densityK) = 0.4` (constant) and the shader eroded every cloud sprite to a uniform flat (1-densityK) rectangle. This is exactly the failure mode the shader header warns about ("collapsed the field to mask == 0 and dimmed EVERY sprite to a flat (1 - densityK) grey"), but the hasSig branch bypassed the live probe that would have detected it.
- Note: `shaders/include/Noise.hlsl`'s `NoiseTileOK()` has the same signal-over-probe design; it was **out of scope** so not edited. The in-scope CloudsPS inline copy is fixed (and is the one used by the cloud pass).

## Changes

### `src/render/postfx_atmos.cpp`
- Replaced the hard on-screen [0,1] sun reject with a soft margin reject (`kSunMargin=0.45`, within the shader's 0.5-UV sunVis fade) and kept the `GodRaysOutSkip("sun offscreen(margin)")` reason for far-offscreen suns. This removes the binary edge toggle that flashed the additive warm rays on/off while keeping the far-offscreen pad-texel safety.
- Clamped the uploaded `c0` sun UV (`c0x/c0y`) to the same margin in the content-rect UV domain before `RwD3D9SetPixelShaderConstant(0, c0, 1)`.
- No other GodRays logic changed (gain/decay/density bounds, blend guard, PS const restore, SEH/cleanup all preserved).

### `shaders/ps/CloudsPS.hlsl`
- `CloudTileOK()`: when c52.w signals a tile size, it now ANDs the size factor with `NoiseTileLive()` (`saturate(res/64) * live`) instead of returning the size factor alone; no-signal path still uses the live probe. This makes a signalled-but-dead/unbound s9 degrade to the grain/legacy band (or safe fallback) rather than collapsing the field to a constant flat mask.

### Not changed (by design/scope)
- `shaders/ps/GodRays.hlsl` — inspected; additive ray-only output and edge fade already correct for the margin case.
- `src/core/main_scene.cpp` — not edited; cloud hook / cutscene-sticky hygiene / `CClouds__RenderBottomFromHeight_hygiene` preserved as-is.
- No INI/menu/config values.

## Validation
- `python tools/fast_build.py --check-shaders` => `113 passed, 0 failed` (CloudsPS/GodRays included).
- No C++ build/deploy performed (orchestrator owns builds). `postfx_atmos.cpp` edit is localized (margin constant + c0 clamp); runtime verification requested on next build.

## Residual / out-of-scope note
- "Pink stuff" was not reproduced from static evidence alone; the flat-grey-band root cause (dead-s9 + signalled size => constant erosion mask) is addressed. If pink persists after rebuild, capture a frame with the cloud sprite debug expanded around the pink draw (blend/src/dst/texture/ps bound) — likely a separate blend/texture binding case.
- If you want the same probe-vs-signal hardening globally, apply the same `* NoiseTileLive()` composition to `NoiseTileOK()` in `shaders/include/Noise.hlsl` (out of scope for this lane).

Fix type: code-fix (GodRays edge-margin hard-skip -> soft margin + c0 clamp; CloudsPS tileOK live-probe gating) | Duration: ~session (no build) | Files: src/render/postfx_atmos.cpp, shaders/ps/CloudsPS.hlsl, docs/reports/sky-cloud-bronze-fix.md
