# Intro batch — water analysis

Source: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_*` (801 screenshots, Dec 20).
Every frame was scanned via labelled contact sheets; only 12 frames actually contain water
(the rest are city/interior/cutscene shots). Water-bearing frames read at 1280px:

| # | file | water body |
|---|------|-----------|
| 315 | gta_sa_NlMTRnA5X1.jpg | ocean seen over LS beach (13:12) |
| 383 | gta_sa_FRY0QthBZo.jpg | distant ocean from beach promenade (12:07) |
| 388 | gta_sa_PnQcIQgBGM.jpg | East Beach ocean, sand shelf (12:59) |
| 389 | gta_sa_NdURMPwS6e.jpg | East Beach ocean, shoreline (13:10) |
| 511 | gta_sa_KNc2AgTyD3.jpg | ocean from beach pier (13:32) |
| 571-576 | gta_sa_rDMdc3ZlB8 / fh9r3BMfmX / iZsQIVGatd / 2PiXqJvexT / VTy8mvog9y / 0yzJSmKthY | ocean at sunrise, beach slope (06:30-06:41) |

Runtime config at capture time (deployed `skygfx.ini`):
`waterStyle = V`, `waterQuality = 3 (Ultra)`, `waterReflectionMix = 0.319` (default 0.7),
`waterNormalStrength = 1.566`, `waterTileScale = 3.431`, `waterShoreFade = 2.0`,
`waterFoamThreshold = 0.5`, `waterFoamSoftness = 0.399`, `waterTranslucency = 1.446`,
`waterSpecularPower = 124.25`, `waterSpecularIntensity = 0.892`, `waterFresnelSplit = 1`,
`waterBodyClassify = 1`, `waterCaustics = 1`, `waterShoreFoam = 1`.

## Ranked findings

### 1. Giant mottled blotches instead of wave detail (SEVERE)
Visible in 388, 389, 572, 574, 576, 315. The surface reads as an oil-slick patchwork of
large grey/brown/blue cells tens of metres across, not as directional waves.
Suspect: `Water_Parallax.hlsl` `WaterV()` lines 1387-1396 — at tier 3 the two "crossed
low-frequency swell layers" `t4`/`t5` are sampled at `wuv * 0.1` / `wuv * 0.088`, where
`wuv = worldXY * tileScale * 0.02` (line 1379): with `waterTileScale = 3.431` one tile spans
~146 m of world. Both are added with `profileParams2.w` (`crossWeight`, default 0.30,
waterPipe.h case 2 line 168) and the result is multiplied by `strength = waterParams.x *
B.norm * (1 - 0.85*distFactor)` with `waterNormalStrength = 1.566` (line 1402). The
low-frequency layers dominate the normal at exactly the scale the eye reads as blotches,
and `cellMask` (line 1400, `pow(t1.w, 32)`) is the only anti-tiling mask. Secondary
suspect: the INI `waterTileScale` override.

### 2. No sky/sun reflection, flat matte sheet (SEVERE)
Visible in all water frames; worst at sunrise (574/576) where the sun is low over the water
and there is zero glint path. Water never shows the sky's colour, clouds or the sun disk.
Suspect: `waterPipe.cpp` line 1835 / INI `waterReflectionMix = 0.319` halves the lobe
(`reflAmt *= WaterReflMix(1.0)` at `Water_Parallax.hlsl` lines 1438-1439), on top of:
- `SkyReflection()` (lines 490-498) returns only a timecycle sky *tint* lerp, not a captured sky/environment;
- V damps the reflection normal `lerp(N, flatN, 5/6)` (line 1425) so wave normals barely modulate it;
- the Blinn spec is pinned to power 1118 in the V preset (`waterPipe.cpp` lines 1723-1727: `specPow = 1118`, `specInt = 0.892*0.3 = 0.268`), and `Water_Parallax.hlsl` line 1447 adds `(1 - 0.6*distFactor)` on top — the glint is a sub-pixel needle that is invisible beyond a few metres.

### 3. No shore foam, hard sand/water edge (MAJOR)
Every shoreline frame (388, 389, 315, 572-576) has a razor-straight sand/water boundary:
no foam band, no whitecaps, no wet-sand darkening.
Suspect: `Water_Parallax.hlsl` lines 1451-1457 (V foam): the height gate
`smoothstep(profileParams3.w, 0.8, (t1.w + h2) * 0.5)` needs the detail normal map's A
(height) channel to exceed `foamThresh = 0.5`; if that channel averages ~0.5 the whole foam
term collapses. `shoreFade` (line 1455) further multiplies it and comes from the depth
copy thickness (`WaterColumnSetup` lines 458-476) — worth checking `clipPlanes.z`
(depth-valid flag) in the debug log. `WaterFoamModulate` (lines 944-949) also multiplies by
`WaterFoamGate()` and the wave slope, both of which are ~1/0 on flat water.

### 4. Distant water loses all structure; horizon seam (MAJOR)
In 383 the water beyond ~100 m is a flat pale grey band that merges into the sky (no
horizon). In 389/511 there is a thin bright horizontal seam right at the horizon line.
Suspect: `Water_Parallax.hlsl` line 1402 `(1 - 0.85*distFactor)` kills normals by ~120 m
(`distFactor` range = `farClip*0.12`, line 214); `FarBlendWater()` (lines 294-299) converges
the body to `lerp(deepColor, skyBotColor, 0.22)`; `SkyReflection()` line 497 also converges
to `skyBotColor`. The seam is the water plane edge where the far blend meets the sky
gradient.

### 5. No visible refraction/transparency in the shallows (MAJOR)
At the sand shelf (388/389) the water is an opaque murky sheet; no sand or seabed shows
through 0.5-1 m of water.
Suspect: `Water_Parallax.hlsl` lines 1494-1524 (V exp depth blend `depthBlend =
exp(float2(-20, -60*|V.z|) * deepColor.w * thickness * 0.25)`) + `WaterBodyOpacity()`
(lines 372-383) with `waterTranslucency = 1.446`; if the depth copy is unavailable the
thickness is the crude estimate (lines 466-471) and `deepFactor`/`shoreFade` are wrong.
`waterPipe.cpp` `SampleWaterColumn` counterpart is the depth-copy upload path.

### 6. Colour reads grey-green/murky at sunrise, navy-grey at noon (MINOR→MAJOR)
572-576: water is grey-green-brown, not reflecting the warm sunrise; 388/389: desaturated
navy-grey. Neither matches classic SA ocean blue.
Suspect: `WaterBodyLight()` (lines 245-254) lit by timecycle ambient/directional;
`FarBlendWater()` mixing 22% of the horizon colour; INI shallow (0.335, 0.45, 0.55) and
deep (0.01, 0.03, 0.08) RGB in `waterPipe.cpp` lines ~1690-1703.

### 7. Non-water defects seen while scanning (context only)
Frames 78-81, 105-107, 125-131, 286-287, 712-720 show black/garish geometry and text
garbage (streaming/loading transitions), and 183 shows a truck floating over a bridge
night scene. Not water-related; already covered by the geometry/lighting lanes.

## Overall verdict

The unified water profile (single shader, `waterStyle` selects entry + preset) is
structurally in place and the ocean renders consistently as ONE look across bodies and
times of day: a dark, matte, opaque sheet whose normals are dominated by very
low-frequency crossed layers (blotches), with a reflection lobe capped at ~1/3, no visible
foam, no visible shallow transparency, and a hard horizon. Water is the least "finished"
material in the batch: the shoreline treatment is essentially absent and the surface
lacks both high-frequency wave detail and sky response. Highest-impact fixes: reduce/scale
the tier-3 crossed layers (or raise `crossWeight`'s frequency) before touching colours;
restore reflection (raise `waterReflectionMix`, un-damp the V reflection normal, widen the
spec); make the foam height gate independent of the normal map's A-channel average.
