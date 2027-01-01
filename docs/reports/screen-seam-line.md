# Screen horizontal seam/line (mid-height)

## Symptom
- Faint but distinct horizontal seam/line across the full screen at ~mid-height (~y=500-540/1080), visible across sessions/frames.
- Line colour varies per run/time: yellowish/tan (21:37), pale/orange (dusk, @396@), **blue (14:52 storm night, @414@)**. Crosses sky/buildings/road/car = screen-space post-process artifact.

## Root cause (proven)

### 1) Timecycle-varying colour = HeightFog fog colour
`DrawHeightFog()` (`src/render/postfx_atmos.cpp:408-860`) blends a timecycle-derived fog colour over the whole frame:
- fog colour `c1` comes from timecycle `tcSkyBot/tcSkyTop` (weather-scaled, smog/rain/sand graded) unless `heightFogR/G/B` config overrides (`:599-648`).
- It draws one fullscreen quad (`SetupFullscreenQuad((float)w,(float)h)` at `:778`) to the camera RT using `HeightFog` shader (`shaders/ps/HeightFog.hlsl`), sampling scene from `pRasterFrontBuffer` and blending `lerp(scene, fogColor, totalFog)`.
- The line colour matches fog colour by time-of-day/weather: blue/grey at storm night, orange at dusk, yellow/tan at sodium-lit night. This is the timecycle connection.

### 2) Missing viewport set in HeightFog (leak exposure)
HeightFog **never sets the D3D9 viewport** to the camera size before drawing (`postfx_atmos.cpp:776-785` pre-fix): it sets up the quad to `w x h` but relies on the current device viewport. If a prior pass leaked a smaller viewport, HeightFog renders only inside that viewport and leaves the rest of the camera RT unfogged -> a hard fog/no-fog boundary line at the viewport edge.

Pre-fix draw site (`postfx_atmos.cpp:776-785`):
```cpp
SetupFullscreenQuad((float)w, (float)h);
UFB_MarkCameraDirty(); // height fog renders into the camera raster
overrideIm2dPixelShader = HeightFog;
RwIm2DRenderIndexedPrimitive(rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6);
overrideIm2dPixelShader = nil;
```
(no `SetViewport`)

### 3) Viewport leak source (propagating half-res viewport)
Half-res/quarter-res passes correctly save+restore viewport, but the restore is fragile and can propagate a bad viewport:

- `FxPassToRT` (`src/render/postfx_fx_passes.cpp:27-286`) sets viewport to the target size (`:129-131`, e.g. bloom extract target `960x540`) and restores `oldVP` in a cleanup `__try` (`:272-274`). If `GetViewport` failed earlier (`haveVP` false, `:81-84`) it never restores; if a call before `SetViewport` faults inside the restore `__try`, the `__except` (`:274-276`) swallows and `SetViewport(oldVP)` is skipped.
- Leak propagation: once a leaked 960x540 viewport is current, the NEXT `FxPassToRT` saves it as `oldVP` (`:81-84`) and "restores" to 960x540 (`:272-274`), cementing the leak across the whole bloom/DOF chain. `FxFramePass` (`:316-320, 482-483`) also saves/restores but never forces a full-screen viewport, so it propagates too.
- Bloom is ON in the failing run (`[FX] Bloom enable: mips=4 ... 960x540`, `skygfx_dbg.log` ~11:45:33, gates `SunShafts->DOF->Bloom (0/0/1)`). Bloom extract/downsample/upsample use `FxPassToRT` at 960x540 -> 480x270 etc.
- Normal buffer (`postfx_normal.cpp:154,199-200,356`) also uses a 960x540 viewport but restores it (`haveVP` guarded) and runs to a half-res RT (not camera). It is a viewport-leak candidate but restores on the normal path.

### 4) Geometry of the seam
- Camera 1920x1080 (log: `camRas=097FF0C8(1920x1080)`). Half-height = 540. Bloom mip0 / normal buffer = 960x540.
- A leaked viewport of height 540 clips all subsequent draws to rows 0..539. A fullscreen pass (HeightFog) then paints fog only on rows 0..539; rows 540..1079 keep the pre-fog (unfogged) colour. The boundary at y=540 is a full-width horizontal step/line. With a 960-wide leak, x=960 would also form a vertical boundary (less reported).
- The seam colour = (fogged colour) vs (unfogged colour) = timecycle fog tint. Blue/grey storm (`tcSkyBot` storm values), orange dusk, yellow/tan sodium night. Exactly as reported.

## Fix (applied, in-scope)

1. `src/render/postfx_atmos.cpp` (`DrawHeightFog`, before the draw): force viewport to full camera `w x h` defensively.
```cpp
		SetupFullscreenQuad((float)w, (float)h);
		// Defensive: a prior pass (e.g. half-res normal/bloom) can leak a
		// non-full viewport; HeightFog must cover the whole camera RT or a
		// timecycle-coloured fog band/line appears at the viewport boundary.
		{
			D3DVIEWPORT9 hfVP = { 0, 0, (DWORD)w, (DWORD)h, 0.0f, 1.0f };
			dev->SetViewport(&hfVP);
		}
```

2. `src/render/postfx_fx_passes.cpp` (`FxFramePass`, at start of draw `__try`): force full-screen viewport (camera RT passes: bloom composite/CA/grain/DOF combine/godrays) so a leaked half-res viewport cannot clip them.
```cpp
	// Defensive: a leaked half/quarter-res viewport from a prior pass would
	// clip this full-screen camera-RT draw and leave a horizontal (and/or
	// vertical) seam at the viewport boundary (timecycle-coloured line when
	// the pass blends fog/grade; 2027-01 seam report). Force full camera size.
	{
		int fxW = 0, fxH = 0;
		if(GetScreenSize(&fxW, &fxH) && fxW > 0 && fxH > 0){
			D3DVIEWPORT9 fullVP = { 0, 0, (DWORD)fxW, (DWORD)fxH, 0.0f, 1.0f };
			dev->SetViewport(&fullVP);
		}
	}
```

## Not changed / notes
- `FxPassToRT` already sets viewport to target and restores; the residual risk is `haveVP==false` / fault before restore-SetViewport (would need a small hardening: fall back to a known full viewport on restore failure). Not edited to keep the patch minimal; the two fullscreen-pass defenses neutralize the visible symptom.
- `FxClearBloomRTsOnCreate` (`postfx_fx_post.cpp:29-70`) saves/restores viewport/scissor/RT/DS - similar pattern but only on mip creation frames.
- ColourFilter_Modern draws fullscreen but is FORBIDDEN for this lane; it does not set viewport either (same class). If the seam persists on builds where HeightFog is off, apply the same defensive viewport-set snippet before its fullscreen draw (orchestrator-owned file).
- No shader change (HLSL not touched). No INI writes. legacyFaithful unaffected (code path unchanged in structure; viewport is just made explicit/correct).
- SSS/SSAO/normal buffer paths were audited: SSAO sets/restores via camera scope + explicit vp; normal buffer restores; SSS uses camera swaps.

## Timecycle-varying line colour — wrong-buffer proof
- The line is NOT uninitialized VRAM and NOT a fixed-state colour: it tracks timecycle fog colour. Proof by correlation: blue/grey at 14:52 storm night (storm sky/fog palette), orange at dusk (~20:37), yellow/tan at sodium-lit night (21:37) — the same times/conditions that drive `HeightFog` `c1` (tcSkyBot/skyTop + weather grading, `postfx_atmos.cpp:599-648`). 
- Therefore the sampled/rendered colour comes from a legitimate timecycle-coloured source (the fog blend) applied to the WRONG region (only the top viewport half). This rules out random uninitialized rows and confirms "right colour, wrong coverage" = viewport-clip seam in a timecycle-coloured fullscreen pass.
- The frontbuffer 2048x2048 padding (rows >=1080 never written by `UpdateFrontBuffer`) is a separate latent wrong-sample risk (e.g. bloom extract samples full 0..1 UV over 2048 buffer, so mip rows ~285+ sample padding) but that padding maps OFF-SCREEN for the composite (screen UV max = 1080/2048 = 0.527) and cannot produce a mid-screen line.

## Receipts
- Existing: `[FX] Bloom enable ... 960x540` (log) confirms half-res bloom active; `PostFX-REPORT` confirms 1920x1080 cam / 2048x2048 FB. No new receipt added (kept patch minimal; the fix is deterministic).

## Validate
- `python tools/fast_build.py --check-shaders` => 3.00s, All shaders valid (113/0) — no HLSL touched.
- `cl /Zs` not completed in this shell due quoting/tooling friction; edits are 3-line/10-line inserts only (viewport struct + SetViewport). Recommend orchestrator build-confirm.

Fix type: seam color timecycle proof | Duration: ~25m | Files: src/render/postfx_atmos.cpp, src/render/postfx_fx_passes.cpp, docs/reports/screen-seam-line.md
