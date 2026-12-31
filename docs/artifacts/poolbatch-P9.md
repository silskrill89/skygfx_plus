# Pool batch P9 - capture dissection

## 0. Capture

- Source pool: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, 978 `gta_sa_*` captures, ordered newest-first by mtime.
- P9 = **9th newest**: `gta_sa_j4FxJ5CC0i.png`, mtime **2026-12-21 02:31:10**, 1920x1080.
- Overlay (top-left): `B 12-21 02:27 | T 02:31:08.769 | 16 FPS | F 0 | C 0x0000`
  - `B` = ASI build stamp (`debugmenu_ui.cpp:5510-5531`), `T` = wall clock (`:5534-5540`), FPS = 500 ms rolling average (`:5544-5558`).
- Scene: dusk street, one parked sports car in the middle of the frame, no ped, no shadow bands.
- Deployed config read at dissection time (`E:\games\gtasa_skygfx_plus\skygfx.ini`, mtime 02:20:37 - *before* the shot):
  `pipeline = GTAIV`, `vehiclePipe = GTAIV`, `buildingPipe = GTAIV`, `shadowVehicle = 1`, `stencilShadows = 1`,
  `vehPrelightFallback = 0.000000`, `pbrAmbientFloor = 0.202`, `ssaoEnable = 0`, `normalBufferEnable = 0`.
- **Assumption**: the INI was unchanged between 02:20 and 02:31. The ASI in the shot was built 02:27 and rebuilt again at 02:33, so code anchors below are from the working tree and may differ by a few lines from the capture build.

## 1. Method

Pixel measurements with PIL on the PNG (RGB, 0-255), mean / p99 / max over fixed boxes and 24x24 patches; a vertical profile through the car centre. Severity 1 = cosmetic, 5 = scene unreadable.

## 2. Defects

| # | Defect | Location | Sev | Measured pixel evidence | Code chain (file:line) | Status | Minimal fix |
|---|---|---|---|---|---|---|---|
| D1 | **Car body and glass render pure black** - the whole vehicle is a flat silhouette: no paint colour, no specular, no environment reflection, windows indistinguishable from bodywork. | Car silhouette, approx. x[590..1840] y[330..710]; interior points listed at right | 4 | Interior patches (mean RGB / max): front fender (680,600) **(2,2,2)/2**; roof (1250,400) **(2,2,2)/2**; rear side (1500,550) **(2,2,2)/2**; window area (1150,420) **(2,2,2)/2**; door (1050,580) (7.4,5.7,2.0)/10; hood (800,500) (15.9,14.4,8.5)/28. Vertical profile x=1200: y390-690 is exactly **(2,2,2)** every 20 px, ground at y710 = (45,43,38). Same-frame lit references (mean lum): pavement below car **39.7**, pavement left **33.8**, building wall right **36.5**, concrete wall left **45.6**, sky top **112.6**. The car is ~10x darker than the pavement it stands on, and its brightest interior pixel is 68. | Dispatch `CAR_GTAIV -> PS2 cb`: `src/render/vehiclePipe.cpp:5175-5177`. IV branch: binds `vehiclePBRVS` + `gtaivVehiclePS`, `c21 = 0` (kills the PS env term), matCol halved: `vehiclePipe.cpp:1781-1825` (halving `:1822-1825`). Frozen IV PS behaviour (source deleted in d2faefa): `out = 2*diff*lit*matCol`, documented `vehiclePipe.cpp:1758-1776`. VS lit colour: `shaders/vehiclePipeVS.hlsl:87-96` (`ambient*surfAmb` + 7 directional), floor `:110-111` (only when `surfPrelight <= 0.5`), `* matCol` `:112`. Floor value uploaded from `config->vehPrelightFallback`: `vehiclePipe.cpp:1746-1748`. Ambient source (PBR-floored): `vehiclePipe.cpp:1068-1092`. Default 0.15: `src/core/main.cpp:4285`; deployed INI sets it to **0**. | **FIXED-EXPECTED** - the prelight floor at `vehiclePipeVS.hlsl:110-111` was added for exactly this "dark silhouette box" symptom (comment `:97-108`), and the PBR ambient floor also landed (`:1076`), yet the deployed config disables the only shade-side lift. Downgrade to STILL-OPEN (known class: `alpha-defects.md` #6-7, `shot-batch-S6.md` D1, `newbatch-7.md` D3, MASTER-TODO §2 "Vehicles still visually wrong") if the capture config differed from the INI on disk. | Restore `vehPrelightFallback = 0.15` in `[SkyGfx]` of `skygfx.ini` and re-shoot; optionally clamp in the IV branch: `float lf = max(config->vehPrelightFallback, 0.15f)` at `vehiclePipe.cpp:1747`. If the shade side stays black with the floor on, move the floor after the matCol multiply (`vehiclePipeVS.hlsl:112`), since a near-black paint colour zeroes a pre-matCol floor by construction. |
| D2 | **Low frame rate** - 16 FPS in the overlay, HUD-visible stutter. | Overlay text, top-left | 3 | Overlay reads `16 FPS` (500 ms average, `debugmenu_ui.cpp:5544-5558`); the known-good reference in the same family is 23.8 fps (`docs/MASTER-TODO.md:32`). | `src/core/debugmenu_ui.cpp:5544-5558` (estimator), `:5567-5568` (format). Regression family and bisect order: `docs/MASTER-TODO.md:32` (normal-maps + postfx, "root cause not found"). Note `normalBufferEnable = 0` / `ssaoEnable = 0` in the deployed INI, so the classic normal-buffer coupling is not the obvious cause here. | **STILL-OPEN** - known family, root cause not found. | No fix known; bisect per MASTER-TODO §2: `enableNormalMaps` alone (pipeChain off) -> `normalBufferEnable` -> radiosity toggles. |
| D3 | **No vehicle contact shadow** (low confidence) - the car sits on the pavement with no darkening or blob under it. | Pavement under/around the car, y > 700 | 2 | Ground below the car y690-710: mean lum **39.7** (max 45.8); pavement 5 m away: **33.8** and **42.1** - no dark band, the ground under the car is if anything brighter than the left pavement. `shadowVehicle = 1`, `stencilShadows = 1` in the deployed INI. | Stored decal span: `src/render/shadowContract.cpp:476` (`RenderStaticShadows`), `:483` (`RenderStoredShadows`); profile pick `src/render/shadows.cpp:402-407`; `SP_ShadowDecal` / `SP_ShadowVolume` `src/render/statecontract.cpp:214-237` / `:251-300`; config override `src/core/main.cpp:4745-4750`. | **STILL-OPEN** - vehicle shadow class (DP-1 "vehicle black skirt" is the known variant; here *missing*, not black). Low confidence: the sun is low and the shadow may be hidden behind the car from this camera. | Add the `[ShadowState]` in/out receipt for this vehicle span before changing code; if the decal pass runs but is invisible, check the depth/reject path (`SP_ShadowDecal`), not the blend. |

## 3. Not defects (checked)

- Sky: real dusk gradient, top (74,119,169), horizon (128,126,119) - not the black-sky class.
- Buildings: lit (wall mean lum 36.5, roof slopes distinct) - no flat untextured slab in this frame.
- No stray emissive dots, no black wedge/quad beyond the car silhouette.

## 4. Counts

| Status | Count |
|---|---|
| FIXED-EXPECTED | **1** (D1) |
| STILL-OPEN | **2** (D2, D3) |
| NEW | **0** |

## 5. Top 3

1. **D1 car black (sev 4, FIXED-EXPECTED).** Cheapest test in the whole batch: flip `vehPrelightFallback` back to 0.15 and re-shoot - one INI value decides whether this is a config regression or a deeper IV-branch problem.
2. **D2 16 FPS (sev 3, STILL-OPEN).** Needs a bisect, no code change is justified from one frame.
3. **D3 missing vehicle shadow (sev 2, STILL-OPEN, low confidence).** Only a receipt will tell whether the stored-shadow span runs at all; do not touch the blend path yet.
