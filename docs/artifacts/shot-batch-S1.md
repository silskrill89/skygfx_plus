# Shot Batch S1 — screenshot dissection

Lane: S1 (screenshot dissection). Date: 2026-12-20.
Source folder: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12` (`gta_sa_*` captures, newest-first by mtime).
Selected: **1st newest**.

## Image

- File: `gta_sa_TFBi0pHUMw.png` (1920x1080)
- mtime: **2026-12-20 21:45:30** (matches the in-frame stamp `T 21:45:29.995`)
- Build stamp in frame: `B 12-20 21:43`, **118 FPS**, `F 0`, `C 0x0000`
- HUD: present and intact (clock `11:27`, money, health bar, radar, area label **MARKSTAD**) — not the "HUD missing" class.
- Scene: street/garage bay. A green sedan sits in a dark garage opening (left), a ped stands on the sidewalk (centre) in a flat pale mannequin look, a corrugated shop/warehouse with a striped awning and a palm tree is at the right, sidewalk + double-yellow road in the foreground.
- Measured frame stats: mean L **22.9**, median L **2.0**, p95 L 60, max 255; 56.7 % of pixels ≤ L 10, 59.8 % ≤ L 24, 5.0 % > L 60. Scene-only (HUD/radar masked): mean 20.9, median 2.0, p95 58.
- Debug log of the same session (`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, 21:45:10–21:45:36, i.e. seconds around the capture):
  `pipeline=4` (GTAIV), `buildingPipe=2` (BUILDING_GTAIV), `vehiclePipe=9` (CAR_GTAIV), `colorFilter=7`, `ivMode=1`.

## Defect table

| # | Defect | Location in frame | Sev | Likely code chain | Minimal fix proposal |
|---|---|---|---|---|---|
| 1 | **Huge black polygon mass** covering sky + background building, razor-straight edges (apex at ~(1072,330); lower edge advances ~1.1 px per row to ~(1317,550)); every sampled pixel exactly (2,2,2) | Upper-left through centre, ≈60 % of frame | 5 | Untextured building atomics: `src/render/buildingPipe.cpp:1391` / `:3034` (BUILDING_GTAIV → PS2 callback + IV shader swap). Log receipt at capture: `[BldEntity] switch_in tex='' ps=00000000 flags=0x0031` | Log the bound texture/shader per atomic whose screen bbox contains (1200,450). If `tex=''`/`ps=NULL` is the atomic being drawn, find why the bind is skipped (dedup/cull path `[BldDedup]`) and force a fallback texture instead of drawing with none |
| 2 | **Whole scene near-black at in-game 11:27** (median L 2, sky band mean L 6.8, p95 12); only road (L 52) and grass (L 58) are readable | Full frame | 5 | Timecycle ambient + grade + tonemap: `src/render/pipelinecommon.cpp:358-374` (`GetTimecycleAmbientPBR`), `src/core/weather.cpp`, `src/render/postfx.cpp` IV grade (`gamma=0.78`) and exposure block `:2506-2554` | Log hour + weather into the `[PBR-Ambient]` receipt and compare with the HUD clock. Capture shows `src world=(0.041,0.014,0.003)` (night-level) at 11:27 → if the hour is right, the timecycle slot/weather is wrong; if the hour is wrong, fix the clock source. Do not raise the floor to hide it |
| 3 | **Garage/interior pitch black** — no lamp pool, no prelight, no bounce; mean RGB 2.2, p99 L 4.7 over the whole opening | Left, x≈150-800, y≈120-450 | 4 | Interior lighting: interior exemption `src/render/pipelinecommon.cpp:111-112`; `garageDampen=0.65` at `src/render/postfx.cpp:2516-2520`; building prelight path | `[PedAmb] interior=0` in the log while the camera is in a garage bay → the interior exemption never fires and the 0.65 garage dampen is applied on top of a night-level ambient. Log `CCullZones` sheltered + interior flags at draw time and check whether the prelight vertex colour reaches the building atomic |
| 4 | **Black blob on the ground** with straight vertical edges (x≈573 and x≈900 constant over ~160 rows), tapering at the bottom | Foreground centre-left, x≈573-900, y≈660-835 | 4 | Shadow pass: `src/render/shadowContract.cpp:216-256` (stencil pass hook 0x7113B0), CShadows hooks `:30-34`; log shows `[ShadowState] ... drift=0x400` (dev z-write 0 vs driver 1) | Re-shoot with `shadowContractEnable=0`. If the blob persists it is the shadow-map projection (bias/clamp), not the contract; if it disappears, the z-write drift in the stencil pass is the culprit |
| 5 | **Ped is a featureless pale mannequin** — neutral grey, no skin/clothing hue (head brightest pixels (152,145,143); bbox mean RGB 43,39,38) | Centre, x≈900-1040, y≈470-905 | 4 | Ped ambient owner `src/entities/chars.cpp:1465-1516`; ped diffuse texture bind (`src/extras/texdb.cpp`) | `[PedAmb] ... match=1` says ambient is correct, so this is material, not light: log the ped atomic texture pointer; if NULL the shader samples white. Bind the ped diffuse (and check the alpha-test path) |
| 6 | **Vehicle almost black**: roof panel p95 L 3, side window max RGB 4 (fully opaque), body p95 L 39 / max 81 (no specular highlight) | Left, x≈190-540, y≈470-670 | 4 | Vehicle pipe CAR_GTAIV (`src/render/vehiclePipe.cpp`), window alpha/blend handling | Log the vehicle atomic textures (diffuse/env) + blend state for this car; a window at max 4 means the glass is drawn opaque with a black texture. Same missing-bind check as #1 |
| 7 | **Hard light/shadow terminator on the car** with zero penumbra (straight diagonal across the hood/front) | Car body, x≈330-500, y≈500-620 | 3 | Same shadow chain as #4 + vehicle lighting | Confirm the shadow map filter is on for this pass (`[ShadowState]` z func=4 write toggling); if the terminator is the shadow-map edge, add the penumbra/PFC tap |
| 8 | **Two faint red emissive dots** floating in the black void with no source geometry — (267-275, 318-325) peak RGB (92,10,10) and (251-256, 345-350) peak (63,7,7) | Left-centre, over the black mass | 1 | Corona/light sprite chain: `src/render/coronaShield.cpp` | Same as S2 #5: check corona occlusion/flush for these lights; force the corona shield on and re-shoot |
| 9 | **Missing cast shadows**: palm tree (x≈1342-1360), building and ped cast nothing on the ground; only the #4 blob exists | Ground plane, full width | 2 | Shadow pass (as #4); `[SpriteDepthFix] CoronaWindow_Close depth drift` / `[CoronaShield] additive drift` show depth/blend churn in the same frames | After #4, dump how many shadow prims are submitted per frame; if 0 for these entities, the CShadows hook is dropping them |

Defect count: **9**.

Flicker-prone states:
- #1 and #6 are both "atomic drawn with a NULL texture" states → they can alternate frame-to-frame with the bind-dedup path (`[BldDedup] bind_skips/tex_skips`). The `[BUILDING] alpha/blend layer-3 drift repaired ... dev d3d=7` receipt shows the blend state is being repaired every frame in this scene.
- #4/#7: `[ShadowState] drift=0x400` (z-write) → shadow output can toggle.
- #8: corona depth drift (`[CoronaShield] ... ztest=0->1`, `[SpriteDepthFix] ... zfunc=8`) → the dots can blink.

## Top 3 fixes

1. **Black polygon mass (#1)** — the single largest defect (≈60 % of the frame at exactly 2/255) and it has a direct receipt: a `[BldEntity]` drawn with `tex='' ps=00000000`. Fix the missing bind/fallback in the building path.
2. **Hour/ambient/grade darkness (#2)** — world ambient is night-level `(0.041,0.014,0.003)` while the HUD reads 11:27, then the IV grade (`gamma=0.78`) and vignette darken it further. Reconcile the hour source before touching any floor.
3. **Ped mannequin (#5)** — ambient is verified correct (`match=1`), so the flat neutral-grey look is a missing/white diffuse texture. Cheap, asset-level, and it repeats across lanes (S2 saw the same ped).

Runner-up: #4 (ground shadow blob) because it has the `drift=0x400` receipt and is cheap to bisect (`shadowContractEnable=0`).

## Known-class match

Classes from `docs/artifacts/screenshot-catalog-2026-12.md`, `docs/artifacts/shadow-brightness-defects.md`, `docs/artifacts/alpha-defects.md`, `docs/artifacts/light-defects.md`.

| Defect | Known class | Match |
|---|---|---|
| #1 | Black untextured geometry (wedge/triangle masses) — the dominant catalog class (16/30) | **Yes** |
| #2 | Whole-scene black / unlit (night darkness) | **Yes** |
| #3 | Appendix "very dark interior (CJ house)" + night-darkness | Partial — garage bay variant, not catalogued as such |
| #4 | Ground shadow blotches (patchy black shadow fields) | **Yes** |
| #5 | Ped mannequin / CJ brightness (S2 #6, shadow-brightness-defects §1) | Partial — here ambient is correct, so it is a texture defect, a new sub-case |
| #6 | Car paint banding / washed-out lighting | Partial — this is opaque-black windows + black roof, not banding |
| #7 | Not catalogued | New (minor) |
| #8 | Red emissive dot (S2 #5) / light-fixture artifact | **Yes** (minor) |
| #9 | Not catalogued | New (minor) |
