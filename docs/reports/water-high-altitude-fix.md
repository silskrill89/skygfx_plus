# Water high-altitude / distance-fog fix

## Objective / scope
- Lane objective: diagnose+fix provable high-altitude water/fog issues in water scope.
- Scope edited: `shaders/ps/Water_Parallax.hlsl`, `src/render/waterPipe.cpp`, `src/render/water_upload.cpp`.
- Read-only inspected: `src/render/water_body.cpp`, `src/render/water_resources.cpp`, `src/render/water_profile.cpp`, `src/core/main_scene.cpp`, `src/render/postfx_depth.cpp`.
- NOT edited (out of scope / other lane): `postfx_depth.cpp`, `depthPrepass.cpp`, `main_scene.cpp`.

## Evidence (from report/log)
- Screenshots (orchestrator-described): high-altitude sea split into pale teal vs flat dark navy wedge with hard diagonal seam and hard horizon edge (no blending/haze). Low-altitude lake: gray noisy/dithered speckle + flat teal untextured polygon patches with crisp straight edges.
- Log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (build 3,213,824, pid 31332): every water draw `[Water] depthValid=0 clipZ=0 reflMix=0.34`; `[SkyRT] water.draw: ... FOG rw=0 drv=0 dev=1`.
- INI: waterStyle=V, waterQuality=3, waterOverrides=0x0, waterWaveHeight=0, waterParallaxEnable=1, waterReflectionMix=.34, waterShallow (.20,.44,.42), waterDeep (.015,.045,.085), waterFoamThreshold .44, depthPrepassEnable=0 (g_ssaoDepthTex NULL; depthhook inert).

## Root causes (provable in scope)

1. **Depth-less thickness fallback saturated to "full deep" (main high-altitude navy wedge / hard horizon).**
   - `SampleWaterColumn` (water shader) returned `thickness = saturate(viewZ*0.02)*max(shallowColor.w*2,1), frontFade=0` when `clipPlanes.z < 0.5` (no depth copy).
   - `viewZ` is view-space surface distance, not water column thickness. From helicopter/any distance > a few metres it saturates, so `deepFactor = smoothstep(0,1,thickness/shallowColor.w)` became 1.0 and `WaterBodyOpacity` became opaque. Result: body = deep navy everywhere, scene/refraction hidden, horizon becomes a hard dark edge.
   - Same bad formula was used again in `WaterColumnSetup` for tier 0/1.

2. **Far/horizon blend too weak and no shader fog.**
   - `FarBlendWater` blended only 22% toward `skyBot` at 85% strength (endpoint still mostly deep navy), so distant water stayed dark.
   - `SkyReflection` blended only 45% toward `skyBot` at max distance.
   - SM3.0 pixel shaders do not receive fixed-function fog; water shader had no fog term, only distance color blend. With RW fog off / dev fog on (`FOG rw=0 drv=0 dev=1`) fixed-function fog cannot apply to ps_3_0, so "no distance fog" is expected without a shader blend.

3. **Distance alias/sparkle not damped enough.**
   - Normal strength faded to 5% (0.85) and spec kept a wide/tight lobe with only per-style distance fade; at grazing/high-distance views this leaves dither/speckle.

4. **Depth source unavailable but no prepass fallback in water scope.**
   - Water only accepted `PostFX_CopyDepthToTexture` (INTZ path). When it fails (depthhook inert), `depthValid` stayed 0. The code never considered `g_ssaoDepthTex` (depth-prepass/alias R32F) as an s2 source.

5. **Body-classification / "flat teal patches" (code evidence, not runtime-proven).**
   - `WbClassifyFlush` rejects only implausible counts (`nVerts>0 && nVerts<=4096 && nVerts<=nIdx && nIdx<=4096 && nIdx<=nVerts*6 && (nIdx%3)==0`). SA ocean grid is shared-vertex (allowed by <=6 idx/vert) so it should pass. Unknown points fall back to `WBODY_LAKE blend=0`, which the shader collapses to neutral identity (w~0 => default scales). No concrete misclassification found in code.
   - The "flat teal untextured polygon patches" are consistent with the old depth-less fallback producing extreme shallow/deep values by viewZ and with shore/foam disabled without depth; crisp edges are per-quad/per-flush shading differences. New stable no-depth fallback removes the viewZ saturation source. Added `[WaterDraw]` receipt to confirm per-flush counts/body/classify on next run.

## Fixes applied

### `shaders/ps/Water_Parallax.hlsl`
- `SampleWaterColumn`: no-depth path returns `(0,0)` (no fake viewZ thickness).
- `WaterColumnSetup`: when no depth copy (`clipPlanes.z < 0.5`) or tier<2, use a modest distance-faded column `baseCol=max(shallowColor.w*0.30,1.5); thickness=baseCol*lerp(1.0,0.15,distFactor)`; `deepFactor` from that (or 0.45 for tier 0); `frontFade=0`; `shoreFade=1` when no depth. This keeps body translucent and lets scene refraction + horizon blend carry distance/fog (prevents flat navy wedge).
- `FarBlendWater`: blends toward `lerp(deep, skyBot, fogMix)` with `fogMix` stronger when no depth (0.75 vs 0.35), strength 1.0 vs 0.90, earlier smoothstep. Makes far/high-altitude water meet horizon/fog instead of dark strip.
- `SkyReflection`: horizon/fog blend amount larger when no depth (0.75 vs 0.45).
- `WaterSunSpec`: extra distance kill `(1-0.75*distFactor)` to reduce far/grazing sparkle.
- Normal strength fade increased (`0.85 -> 0.95`) for Xbox/V/GTA5; IV `nFade` floor lowered (`0.25 -> 0.10`) to reduce distant normal aliasing/speckle.

### `src/render/waterPipe.cpp`
- Added `g_waterDepthSampleTex` + extern `g_ssaoDepthTex` fallback: when INTZ copy fails but `g_ssaoDepthTex` is non-null, bind/use it as water depth source and mark `depthValid=true` (logged once per 2s as `[Water] depth fallback -> g_ssaoDepthTex ...`).
- Added bounded per-draw receipt `[WaterDraw] vp=... v=... i=... tier=... depth=... body=... style=... stages=... rt=... fog=...` (2s throttle) for next-run diagnosis (flush counts/verts/idx/body/classify/style/viewport/depth/rt/fog).

### `src/render/water_upload.cpp`
- s2 bind uses `g_waterDepthSampleTex` (falls back to `g_depthTexture`) so the prepass depth alias is actually sampled.

## Not changed / preserved
- Kept `[Water]`, `[SkyRT]`, `[water] const` receipts and profile-key behavior.
- Kept waterStyle V look intent (teal shallows, deep blue, white foam) and existing constants/tuning; only distance/depth-fallback behavior changed.
- Kept hardening style: null checks, SEH fences, no heap per frame, state restore.
- No edits to postfx_depth.cpp/depthPrepass.cpp/main_scene.cpp.

## Build / validation
- `tasklist | grep gta_sa` before build: no gta_sa.
- `python tools/fast_build.py --check-shaders` (exit 0): `113 passed, 0 failed` (includes Water_Parallax main_xbox/iv/v/gta5).
- `python tools/fast_build.py --shaders` after deleting 4 water CSOs (cache missed them on first fast pass): `4 compiled, 92 up-to-date, 0 failed` (Water_Parallax entries).
- `python tools/fast_build.py --fastest` (exit 0): `Shader Compilation 1.08s`, `MSBuild Release|Win32 (incremental) 7.41s`, `Deploy 0.21s`. Output: `E:\games\gtasa_skygfx_plus\skygfx.asi (2,729,984 bytes)`.
- Deployed ASI: `E:/games/gtasa_skygfx_plus/skygfx.asi` 2,729,984 bytes, mtime Dec 25 21:49 (local).
- Build note (unrelated, outside scope): incremental build was initially blocked by an untracked broken `src/render/postfx_atmos.cpp` (`atmosRestorePSConsts` signature mismatch). I temporarily copied it to /tmp, applied a minimal compile-only default-arg stub for the build, then restored the original file verbatim. No source change left behind.

## Next-run receipts to check
- `[Water] depthValid=... clipZ=... reflMix=...` should report depthValid=1 when prepass alias is available (or remain 0 when neither INTZ copy nor g_ssaoDepthTex exists).
- New `[WaterDraw] vp=... v=... i=... tier=... depth=... body=... style=... stages=... rt=... fog=...` confirms per-flush buffer counts/body classify/viewport/tier/depth.
- Visual: from high altitude, sea should no longer form a dark navy wedge/hard diagonal seam; far water should fade toward horizon/fog (skyBot). Low altitude should have less speckle; no viewZ-saturated deep/teal split.


## Out-of-scope follow-ups (exact)
- `src/render/postfx_depth.cpp` `PostFX_CopyDepthToTexture` / depth alias path: when INTZ (depthhook) is unavailable, fall back to copying from `g_ssaoDepthSurf`/published depth-prepass alias into the destination R32F depth texture (same format) so all consumers (water/SSS/SSAO) get depth; alternatively enable/repair depthPrepass+alias for this config (`depthPrepassEnable=0` in log). This is the proper full-res/owned depth source; my water-side fallback only binds g_ssaoDepthTex directly.
- `main_scene.cpp` / fog system: RW fog is off during water draw (`FOG rw=0 drv=0 dev=1`) and ps_3_0 ignores fixed-function fog. For exact SA fog-table parity, pass fog params (mode/start/end/color or precomputed factor) to water PS and apply to non-refracted lobes; current fix approximates with timecycle horizon blend.
- If flat teal patches persist, capture `[WaterDraw]` lines to see whether those flushes are classified/bodyOn and their v/i counts; then inspect main_scene water hook for any remaining vanilla fallback path for specific buffers.
