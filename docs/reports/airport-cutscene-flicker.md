# Airport cutscene flicker (CJ/suitcase 0.5x toggle) — diagnosis/fix

## Repro / evidence (from user + video dissection, 2026-12-25 21:14 run)
- Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\opencode-desktop_wMn6IAQSCf.mp4` (21:14), frames `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\vid\wmn\low.rgb` 320x172@30fps, `fr/air_01..08.png`, `fr/air_pair_compare.png`.
- Symptom: during airport interior cutscene t≈9.0–13.6s (start 21:14:40.814, CJ handing bag to woman) CJ whole body AND suitcase toggle uniformly to ~0.5x brightness on sporadic single frames (~every 3rd video frame, ~10 Hz). CJ pixels bright=(157,160,175) vs dark=(76,77,86); jeans (140,143,156)->(69,70,77); skin (114,81,71)->(58,44,39); ratio q10-90 = 0.44-0.71 median 0.50 (multiplicative, all channels). Background walls/sign letters unchanged (122 vs 122) => only CCutsceneObject (FFP default/skin pipeline) lighting toggles; PBR/IV building draws unaffected. CJ model = MODEL_CSPLAY (1). Suitcase also CCutsceneObject.
- Log (21:14, archive `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-25_215337.log` ~930-1600): `[CutsceneHook] skinPipe=082B6088 pAmbient=082C4374 dualPassDefault=0 dualPassPed=0 pedTexResync=1 defaultCbShaderHygiene=1 zwriteThresholdPed=128`; `[CutsceneObj] ... model=3973/2794/3972/1572(...) ps=NULL vs=0CE143A8 on first one then NULL`; `[InteriorSun] active=1 reason=interior`; `[SunBasis] ... constant`; `[PBR-Ambient] raw=(0,0,0) final=(0.360,0.360,0.360) game=(0.103,0.103,0.103) frozen=(0.103...) floor=0.360` constant; `[PedAmbientSum] n=5184 out=(0.360) flips=0 src=tc`; `[PedOwnerOrder] open/close 4 clumps/frame pAmb=0.360/0.103`; `[PipeLights] col0=(0.498,0.498,0.498)` constant; `[PedStage0] ... ok=1` x8.
- Still reported on build 2,729,984 (21:53) after envmap/vehicle_specular taxi sun fix (vehicles only).

## Which value toggled (analysis)
- pAmbient is forced constant by our ped span (`chars_PedAmbientEnter` -> out 0.360, flips=0 in receipt). Building/PBR ambient also constant. So ambient override is NOT the toggling value.
- The 0.44-0.71 multiplicative ratio across lit+shadowed skin/cloth matches the FFP diffuse term dropping out while ambient stays: with pAmbient=0.360 and pDirect frame color ~(0.498,0.498,0.498), bright = 0.360 + 0.498*NdotL, dark (directional missing/zeroed) = 0.360 + ~0*NdotL => ratio ~0.42-0.71 depending on NdotL. That fits the measured median 0.50.
- `CCutsceneObject::SetupLighting()` does `ActivateDirectional(); CRenderer::SetupLightingForEntity(this);` and `SetLightColoursForPedsCarsAndObjects()` sets `pDirect->color = fMult*DirectionalLightColourForFrame` and pAmbient (we override pAmbient only). Our ped path (`chars_PedFillEnter`) was a no-op when pedLight knobs were zero, so it never saved/restored/stabilized `pDirect` flags/color. On some frames pDirect ended up deactivated (missing `rpLIGHTLIGHTATOMICS`) or at near-zero/stale color for cutscene actors, producing the uniform dark toggle. Building PBR/IV paths do not rely on this FFP light the same way, matching "background unchanged".

## Fix (in-scope)
- `src/entities/chars_ambient.cpp` (`chars_PedFillEnter/Leave`):
  - Save pDirect flags as well as color/dir; restore flags on leave (bounded to span; fault-safe via existing `s_pedFillApplied` debt).
  - During `CCutsceneMgr__ms_running` cutscenes, stabilize pDirect even when pedLight knobs are zero: ensure `rpLIGHTLIGHTATOMICS` is set; if directional color is significantly below frame `DirectionalLightColourForFrame` (`curMax < dcMax*0.75`), raise to frame directional color. Never darken a brighter valid color; no-op outside cutscenes (legacyFaithful/normal path unchanged except cutscene stabilisation).
  - Added bounded diagnostic `[CutsceneLight]` (first 64 lines/cutscene span hits): logs saved flags->flags, saved color, frameDir, out color, area. Also added `extern RwRGBAReal &DirectionalLightColourForFrame;` declaration for this TU.
- No menu/water/fog/vehicle files touched. No manual c22/c23 uploads. No NaN sources added (finite knob filter retained; comparisons ordered).

## What this does NOT cover / risk
- Stabilization runs only where `chars_PedAmbientEnter()` is called (skinPipe ped span / main_ped skinPipe path). A cutscene CCutsceneObject drawn as non-skinPipe default pipeline through `main_ped.cpp`'s default callback does not enter this span; if such an object is the one toggling, the `[CutsceneLight]` receipt will be absent for it and a follow-up should add a local save/restore around the default-pipe execute in `src/core/main_ped.cpp` (outside this minimal fix). CJ (CSPLAY) is skinPipe and is covered.
- We raise dark/disabled directional to frame `DirectionalLightColourForFrame` (not per-entity `fMult`); this may slightly over-brighten an intentionally darkened cutscene actor on a bad frame, but only when the light was already missing/dark (the reported defect). Confirm on the airport bag-handover stretch.

## Receipts to grep next run
- `[CutsceneLight] n=... flags=...->... saved=(...) frameDir=(...) out=(...) area=...` (new, bounded 64) — confirms pDirect flag/color on cutscene spans and whether stabilization fired.
- Existing: `[CutsceneHook] ...`, `[PedOwnerOrder] ...`, `[PedAmbientSum] ... flips=...`, `[PedAmbient] ...`, `[CutsceneObj] ...`.
- Expected good: no visible CJ/suitcase brightness toggle on airport opening through bag handover; `[CutsceneLight]` shows stable/activated flags and out >= saved when previously dark.

## Build
- `python tools/fast_build.py --fastest` (gta_sa.exe was running; first attempt killed it and then failed compile due missing extern declaration; fixed, rebuilt).
- Final result: exit 0. `MSBuild Release|Win32 (incremental)` OK. Output: `E:\games\gtasa_skygfx_plus\skygfx.asi` (2,731,008 bytes, deployed post-build). Shaders 0 compiled/96 up-to-date/0 failed.
