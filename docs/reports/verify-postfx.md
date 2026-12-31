# Verify: PostFX changes (VF4 lane)

Read-only verification of the claims against the current tree
(`C:\Dev\shaisse_hub\skygfx_plus`, `src/render/postfx.cpp`,
`src/render/postfx_temporal.cpp`). Path note: the spawn request named
`C:\dev-skygfx\skygfx_plus`; that path does not exist on this machine, the
working tree is `C:\Dev\shaisse_hub\skygfx_plus`.

Verdicts: VERIFIED / PARTIAL / BROKEN / MISSING.

| # | Claim | Verdict | Evidence |
|---|-------|---------|----------|
| 1 | UFB_MarkCameraDirty in FxFramePass | VERIFIED | postfx.cpp:4741 (Fn 4695-4762) |
| 2 | CaptureScreenSize RsGlobal validation | VERIFIED | postfx.cpp:964-985; authority 861-874; call sites 5292, 8268 |
| 3 | GetPipeChainTexture res-aware | VERIFIED | postfx.cpp:7765-7801 |
| 4 | Radiosity_VCS guards | VERIFIED | postfx.cpp:1753-1904, init 1643-1750 |
| 5 | SSAO history validity gate | VERIFIED | postfx.cpp:7077-7078, 7109, 7119, 7350-7353 |
| 6 | velocity/depth-history HRESULT checks + release paths | VERIFIED | postfx_temporal.cpp:49-55, 93-98, 108-111, 198-204, 287-292, 361-395, 480-485, 544-545 |
| 7 | night exposure floor | VERIFIED | postfx.cpp:2934-2990; consumed at 3063 |
| 8 | HystereticAdaptSpeed | VERIFIED | postfx.cpp:1295-1313; used 2865 |
| 9 | RenderLumaPass bool + adapt validity key | VERIFIED | postfx.cpp:1178-1247, 1390-1405 |
| 10 | [Tonemap] receipts | VERIFIED | postfx.cpp:3010-3022 (+ L1 3043-3058) |
| 11 | postgrade luma receipt | PARTIAL | postfx.cpp:3137/3140 bracket the whole tonemap draw; PostGrade runs inside it (documented 3129-3136) |

## Detail

### 1. UFB_MarkCameraDirty in FxFramePass - VERIFIED
`postfx.cpp:4741` marks the front-buffer generation right after
`guardedIm2DRender(...)` and before state cleanup, so a coalesced
`UpdateFrontBuffer` cannot skip the copy that publishes sun shafts / DOF /
bloom / CA / grain / FXAA. The early return at 4699-4700 (no device / shader /
front buffer) skips draw and mark together. The mark runs even when the
guarded draw faulted - conservative (an extra copy), not a correctness issue.

### 2. CaptureScreenSize RsGlobal validation - VERIFIED
`postfx.cpp:964-985`. Rejects a camera raster that disagrees with
`SmaaGetTrustedScreenSize` (postfx.cpp:861-874, reads `RsGlobal->MaximumWidth/
Height` at fixed address 0xC17040, bounds 64..8192) and keeps the last trusted
value; accepts when RsGlobal is not initialised yet (documented pre-init
behavior). Both capture points are on-screen postfx entries
(ColourFilter_switch 5292, DrawPipeChain 8268). Downstream readers
(`GetScreenSize`, 988-996) only ever see a validated value.

### 3. GetPipeChainTexture res-aware - VERIFIED
`postfx.cpp:7765-7801`. Per-index ping-pong texture checks
`GetLevelDesc` against the camera raster dims, releases surface + texture on
mismatch, recreates via `guardedCreateRTTexture`, and releases the texture if
`GetSurfaceLevel` fails. Cosmetic nit: when `GetLevelDesc` itself fails the
throttled log prints `0x0` from the zero-initialised desc.

### 4. Radiosity_VCS guards - VERIFIED
`postfx.cpp:1753-1904` (init 1643-1750). Guards present: `resMult` clamp
(1760-1761), NULL camera raster (1762-1767), trusted-screen mismatch skip
(1773-1782), resize/pending-init defer (1783-1796, 1800-1804), scaled camera
copy failure (1831-1836), checked RT bind in the ping-pong loop
(1851-1854), guarded black fill (1861-1864), composite gated on `radPassOk`
(1885), and unconditional state restore + `cameraScopeEnd` (1883, 1898-1903).
Init creates the replacement pair first and swaps after success (1659-1680).
Minor: the two blur dispatches at 1874/1876 ignore `guardedIm2DRender`'s
return, so a contained blur fault leaves `radPassOk` true and the composite
still runs on partially accumulated content.

### 5. SSAO history validity gate - VERIFIED
The temporal blend weight is 0 unless `ssaoTemporalEnable && g_ssaoHistoryValid
&& g_prevDepthValid` (postfx.cpp:7109); the prev-depth/prev-normal textures are
bound only when their validity flags are set (7077-7078) and the flags are
passed to the shader as c4 (7119). The history index/validity only advance when
the chain's upsample bind succeeded (`upOk`, 7350-7353), with the reset
doctrine explained in 7342-7349. Nuance: `upOk` is the RT bind + camera span,
not the content validation `aoOk` (7300); the swapped history target is the
quarter frame written by pass 1/2, so this is acceptable, but a silently
garbage pass-1 output would still become history.

### 6. velocity/depth-history HRESULT checks + release paths - VERIFIED
`postfx_temporal.cpp`: prev-depth `GetSurfaceLevel` checked with texture
release on failure (93-98), old pair released only after the new pair is
created (108-111), `SetRenderTarget(prevDepth)` checked and history validity
kept false on failure (198-204), restore + release of old RT/DS (252-257),
velocity recreate releases surf then tex and bails on create failure
(361-372), `GetSurfaceLevel` failure clears the size key so the create retries
(377-385), velocity `SetRenderTarget` checked (480-485), restore/release
(544-545), normal-history `StretchRect` HRESULT stored as validity with
`srcSurf` released on every exit (287-292), and `ReleaseVelocityBufferResources`
(49-55). Device-reset releases in postfx.cpp:6045-6050, 6088, 6110.
Minor: restore-side calls (`SetRenderTarget(0, oldRT/origRT)`,
`SetDepthStencilSurface`) and the `GetRenderTarget(0, &oldRT/origRT)` calls
themselves are unchecked (179-180, 251-253, 480, 544); if a GetRenderTarget
ever failed, the restore would bind NULL.

### 7. Night exposure floor - VERIFIED
`postfx.cpp:2934-2990`. `nightFactor` fades over sceneLuma 0.04..0.30 (matching
TonemapPass's PostGrade window), zeroed for cutscenes (2963) and the
identity-grade bypass (2979). Target is `1/minExpCfg` when auto-exposure is on
and `1/sceneExpMin` on the legacy path (2980-2982), lerped into `exposure`
(2985). Receipt at 2986-2988; the final exposure is packed into c5 at 3063.
Observation (not a verdict change): interiors are not excluded from the lift,
only cutscenes are.

### 8. HystereticAdaptSpeed - VERIFIED
`postfx.cpp:1295-1313`, used at 2865. Clamps speed to [0.01,1], keeps the
direction inside a 2% deadband (hysteresis), halves the speed while darkening.
Nuance: `s_adaptRef` is updated to the estimate every frame (1310-1311), so
the deadband is a PER-FRAME delta - a smooth multi-frame ramp never exceeds 2%
per frame and never flips `s_adaptDir`, so the dark-adaptation half-speed cap
can stay from an old direction (or never engage).

### 9. RenderLumaPass bool + adapt validity key - VERIFIED
`postfx.cpp:1178-1247` returns true only when the guarded draw dispatched
(1231, 1246); `SetRenderTarget` HRESULT is checked and both saved surfaces
released on the failure path (1197-1204); RT/viewport/DS restored at
1241-1245. The adapt ping-pong only rotates on a confirmed write:
`RunFrameExposure` returns NULL without `g_lumaAdaptFlip ^= 1` when the adapt
pass fails (1401-1405), and returns NULL immediately when the measure pass
fails (1360-1367), so the tonemap falls back to the timecyc path. Minor:
`EnsureLuminanceTargets` ignores `GetSurfaceLevel` HRESULT (1130, 1148, 1161);
mitigated because a NULL surface makes RenderLumaPass return false (graceful
auto-off), and the restore-side `SetRenderTarget(0, oldRT)` is unchecked.

### 10. [Tonemap] receipts - VERIFIED
`postfx.cpp:3010-3022`: throttled (every 3600 calls) TC line
(sceneLuma/ambient/dir/shadow/fog/cloud/sun/street/hour/weather/cutscene/
interior) and VAL line (exposure/toe/blackLift/contrast/brightness/lift/curve/
night/nfloor), plus the L1 geometry+exposure-factor line at 3043-3058.

### 11. Postgrade luma receipt - PARTIAL
`PostFX_ShadowLumaReceipt` (postfx.cpp:604-692) is a real, SEH-guarded,
debug-gated readback (p1/p5/p50/nearBlack) and it is called as
`tonemap_pre`/`tonemap_post` around the tonemap draw (3137/3140). But PostGrade
runs inside that same draw (TonemapPass.hlsl, after the sRGB encode), so the
receipt pair measures tonemap + PostGrade + encode together - there is no
PostGrade-specific receipt. The code comment (3129-3136) explicitly documents
that isolation requires re-running with `colorFilterEnable=0`, which is a
manual procedure, not a receipt. Hence PARTIAL: bracketing exists, attribution
to PostGrade alone does not.

## Other suspicious items seen while verifying

- `postfx.cpp:1874/1876` - Radiosity_VCS blur dispatches ignore the guarded
  return (see #4).
- `postfx_temporal.cpp:169-171` - `CopyDepthToPrev` sizes the history texture
  from the LIVE camera raster, not the trusted screen-size cache; a transient
  non-screen raster costs one recreate (the create is res-aware), inconsistent
  with the CaptureScreenSize doctrine.
- `postfx_temporal.cpp:179-180, 480, 544` and `postfx.cpp:1242-1243` -
  unchecked `GetRenderTarget` / restore calls on the RT save-restore idiom.
- `postfx.cpp:1130/1148/1161` - unchecked `GetSurfaceLevel` in
  `EnsureLuminanceTargets` (degrades to auto-off, no crash).
- `postfx_temporal.cpp:63` - `s_prevDepthLogDone` one-shot log flag is not
  reset on device reset, so a post-reset failure is silent.
- Build wiring: `postfx_temporal.cpp` is picked up by the premake glob
  `src/render/*.*` (premake5.lua:60) and is present in
  `build/skygfx.vcxproj:186`; no duplicate definitions with postfx.cpp
  (seam declared in postfx_temporal.h, definitions stay single).
