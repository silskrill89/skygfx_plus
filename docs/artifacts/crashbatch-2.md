# Crash batch 2 - `gta_sa_u5O5pt7Zku` analysis

Lane: S2 (screenshot dissection, read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-21.

- **Image**: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_u5O5pt7Zku.jpg` - 1920x1080 JPEG (RGB), 233,244 bytes, mtime **2026-12-21 15:09:31.13**.
- **Selection**: 988 `gta_sa_*` captures in that folder, sorted newest-first by mtime; this is the **2nd newest** (newest: `gta_sa_S8TTCmJUnh.jpg`, 17:53:30).
- **Overlay** [M, read at 4x]: `B 12-21 14:59 | T 15:09:23.703 | 34 FPS | F 0 | C 0x0000` - build stamp 14:59, capture 10 min later.
- **Crash context** [V, file listing]: `skygfx_crash_2026-12-21_141200.dmp`, `_141213.dmp`, `_150626.dmp` exist in the game dir - this capture is **3 min 05 s after the last dump** (the session was almost certainly restarted after it).
- **Diag log**: **none covers this frame.** `skygfx_dbg.log` begins at `17:50:50` (a later session, truncated on load); `skygfx_dbg.crash` is from Jul 20. No `[BldBlack]`, `[PedAmb]`, `[AmbChain]` or `[ShadowState]` receipt exists for 15:09, so every attribution below is image-inferred.
- **Config** [U]: the nearest pre-capture INI is `skygfx.ini.bak_20261221` (01:08): `pipeline=GTAIV buildingPipe=GTAIV vehiclePipe=GTAIV colorFilter=GTAIV`, `interiorAmbientFix=1`, `pbrAmbientFloor=0.202`, `ambientFloor=0.102`, `shadowMode=1`, `shadowContractEnable=0`, `stencilShadows=1`, `shadowPed=1`, `pedShadows=1`, `pedTexResync=1`, `bloomEnable=0`, `ssaoEnable=0`, `radiosityEnable=0`, `smaaEnable=1`, `tonemapAutoExposure=0`, `ivExposure=0.982`. The live `skygfx.ini` (16:34) differs only in `shadowMode=3` and `shadowContractEnable=1`, both written **after** the capture - the shadow contract was off at 15:09.
- **Scene**: Los Santos airport arrivals hall interior (baggage carousel, arrivals board, CJ leaning over the belt in a white tank top and jeans). Only the debug overlay is drawn - no radar, clock, money or health. The pose, HUD state and close camera are consistent with a cutscene/interior state; that is [INF], not verified.

Tags: **[M]** measured on the image, **[V]** verified in a file, **[INF]** inference, **[U]** unverified.

---

## 1. Measurements [M]

Global (full frame, 1920x1080):

- Mean `(104.6, 100.1, 94.9)`, luminance `99.9 +- 43.8`; percentiles p1 12, p5 24, p50 113, p95 154, p99 182, max 221.
- **0.00 %** exact `(2,2,2)`; 0.75 % max RGB <= 10; 0.72 % luminance <= 8; 1.57 % <= 16. No grade-floor mass exists in this frame.
- Near-white (`min >= 250`): 0.00 %; exactly one pixel has a 255 channel - `(1248,166)` R=255, on a ceiling-panel edge.
- 48x48 tile scan: **107 / 900 tiles (11.9 %)** are flat fills (`std < 2.5`, `20 < mean < 190`); 5 tiles are dark (`mean < 15`, the board and the doorway); 9 are bright (`mean > 170`, the left ramp, the ceiling panel, the right wall).

Material sanity - the frame is *not* washed out and the ped is *not* white:

- CJ face `x760-830,y100-220`: `(93,61,41) +- (13,10)`. Jeans `x1480-1600,y700-820`: `(31,35,39)`. Tank top `x950-1050,y200-300`: `(158,152,135) +- 7`.
- Textured references: luggage crate `x220-780,y790-940` `(105,70,46)` with 8565 unique colours; arrivals board 8115 unique; ceiling `x400-700,y40-140` 664 unique with `+-30` luminance.

The only large near-black region - the doorway, `x1510-1654 y808-892` (9962 px with luminance < 12):

- Interior `x1530-1630,y835-880`: **`(8,8,8) +- 0.2`**, p95 8, max 10 - a perfectly uniform fill.
- Edges: left `73 -> 49 -> 8` in 3 px; bottom `8 -> 32 -> 61 -> 98` over 10 px; top is gradual (`20 -> 8` over 30 px).
- The corridor wall visible behind the opening reads ~22, the wall beside it 73-85 - so geometry exists *behind* the black, and the black is not the surrounding surface.

Shadows:

- Floor at the stanchion base `x1470-1560,y960-1020`: `102.6 +- 19.6`; open floor `x700-900,y1000-1075`: `88.5 +- 5.2`; far-left floor: `80.5 +- 10.8`; under the carousel: `81.7 +- 8.8`. No darkening beside any object.
- Belt under the crate `64.9` vs clear belt `60.1` - no shadow residual either.

Other regions:

- Pillar `x160-240,y180-380`: `(157,153,148)`, luminance `152.9 +- 2.0` (min 148, max 158, **41 unique colours over 16k px**).
- Red-orange wedge at the shoulder `x1193-1220,y176-213`: 257 px with `R-G > 60` and `R-B > 90`, mean **`(129,35,11)`**, max `(155,84,62)` - `R-G ~ 94` against `R-G ~ 32` on the face.
- Belt trough cavity `x840-1000,y890-908`: luminance `23.5 +- 15.3`, p95 27, hard rim above it (`58.5 +- 47.5`).
- Ceiling panel core `x1200-1330,y130-175`: `(211,207,169)`, p95 224. Ceiling 100 px to its left: 131; ceiling elsewhere: 122 - the emissive quad spills almost no light (expected with `bloomEnable=0` and no GI).

## 2. Log receipts

None for this capture (see the diag-log bullet above). Nothing below is claimed from a receipt.

## 3. Defect table

| # | Defect | Location | Sev | Measured evidence | Code chain (file:line) | Status |
|---|---|---|---|---|---|---|
| D1 | **Doorway aperture is a uniform near-black fill with no interior detail** - the only large dark region in the frame. Not the `(2,2,2)` grade floor. | `x1510-1654, y808-892` | 2 | Interior `(8,8,8) +- 0.2` over 100x45 px; 9962 px < 12 lum; hard left edge (3 px), 10 px bottom edge, 30 px soft top edge; corridor behind ~22, wall beside 73-85 | Interior exemption removes the sky ceiling and the base floor indoors: `src/render/pipeline_ambient.cpp:64-73` (`AmbientIsInterior`), `:153-154` (ceiling skip), `:373-374` (BaseFloor skip); the only indoor floor is the PBR-only stage 5 at `:434`, so a legacy/GTAIV building draw gets no floor. The only per-mesh probe is `[BldBlack]` on the legacy path (`src/render/buildingPipe.cpp:3314`, format `:3395`, throttled `:3362`) | **STILL-OPEN** - member of the M1/black-geometry family (`docs/reports/black-mass-consolidation.md` §2.1) at small scale. Two unexcluded causes: unlit interior material, or an opaque dark polygon |
| D2 | **Saturated red-orange wedge on the shoulder/tank-top seam** - a colour that exists nowhere in the ped's palette. | `x1193-1220, y176-213` | 2 | 257 px `R-G>60, R-B>90`; mean `(129,35,11)`; max `(155,84,62)`; neighbours: tank `(158,152,135)`, arm skin brown with `R-G ~ 32` | Ped material/stage-0 bind: `src/entities/chars.cpp:924` (`chars_PedStage0Resync`), `:991` (skin pipeline rebinds stage 0 per material), `:1107`/`:1161` (`dev->SetTexture(0, bindTex)`), `:1724-1733` (resync per leg); receipts `:1046` (`[PedWhite]`), `:1075` (`[PedTex] stage0 mismatch`) log pointers, **not** the texture name | **NEW** - not in the ledger. Most likely a UV/atlas bleed or a sub-material colour on the shoulder triangle, not a bind failure (a wrong page would recolour the whole material) |
| D3 | **Large surfaces are flat fills with no texture or shading detail** (~12 % of the frame) | Pillar `x150-260,y120-450`; wall/floor patches across the frame | 2 | 107 flat 48x48 tiles (std < 2.5) = 11.9 % of the frame; pillar `+- 2.0` with 41 unique colours in 16k px; open floor `+- 5.2` (68 unique); contrast with ceiling `+- 30`, crate 8565 unique | World material/texture path - same class as newbatch-3 D3 (flat neutral pavement). Texture authority doctrine: `src/render/buildingPipe.cpp:286-320` (`bldSetTexture`: cache is a hint, device is the authority); no per-draw texture receipt on the legacy path except `[BldBlack]` | **STILL-OPEN** (known TEX class: S6 D5, S8 D2, B8 D1, newbatch-3 D3) |
| D4 | **No measurable contact or dynamic shadow** beside any object (stanchion, carousel, crate). CJ's feet are out of frame, so the ped shadow is unverifiable. | Floor around objects | 2 | Stanchion base 102.6 vs open floor 88.5 vs far floor 80.5 - no darkening; belt under crate 64.9 vs clear 60.1 | Shadow contract was **off** in this session (`shadowContractEnable=0` in the 01:08 INI [U]); static site A is known-mismatched and skipped (`src/render/shadowContract.cpp:1263` install table, `:1307` MISMATCH log; newbatch-8 D5); decal composite `statecontract.cpp` `SP_ShadowDecal`; ped shadow pass | **STILL-OPEN** - cannot test the contract in this frame; low confidence that it is a defect at all (interiors may legitimately use baked shadows) |
| D5 | **Belt-trough cavity renders as a hard black wedge** with no interior detail | `x825-1060, y885-915` | 1 | Interior `23.5 +- 15.3`, p95 27; grey rim above it p95 133; 1-2 px edge | Same unlit-cavity family as D1; no receipt | **STILL-OPEN** - probably legitimate (deep cavity, no light); keep only to check with the D1 probe |
| D6 | **Game HUD entirely absent** - no radar, clock, money or health; only the debug overlay is drawn. | Whole frame | 1 | No HUD pixels in any corner; the only text is the overlay at `y13-27`; `F 0` in the overlay | No receipt. HUD is Im2D; same observation as poolbatch-P10 D5. Could be a cutscene state or a HUD-off config | **NEW** [U] - same item as poolbatch-P10 D5; verify before treating as a render bug |

Counts: **NEW 2** (D2, D6) - **STILL-OPEN 4** (D1, D3, D4, D5) - **FIXED-EXPECTED 0 among defects**. No defect of severity >= 3 is measurable in this frame.

## 4. Ledger reconciliation

| Ledger class | Where it lives | This frame | Verdict |
|---|---|---|---|
| Ped-white / stage-0 sampleability | newbatch-2 D1, newbatch-3 D1, newbatch-4 D1, `shot-batch-S*` ped entries | Ped fully textured: face `(93,61,41)`, jeans `(31,35,39)`, tank `(158,152,135)`, high unique-colour counts; no white mannequin | **FIXED-EXPECTED (passes in this frame)** - the ledger says the fix does not reliably take, so this is a per-frame pass, not a closure |
| M1 giant world mass | `black-mass-consolidation.md` §2.1 | No giant wedge; 0.00 % exact `(2,2,2)`; the largest dark region is the 150x85 doorway at `(8,8,8)` (D1) | **STILL-OPEN, not reproduced** - this frame neither confirms nor refutes the M1 verdict |
| M2 opaque shadow skirt | §2.2 | No vehicle, no shadow shape in frame | N/A |
| M3 night crush / timecycle day-night | §2.3, `MASTER-TODO` §2 | Interior, bright (mean lum 100), no sky | N/A |
| Sky-covering mass / sky black | newbatch-9 D2 | No sky visible | N/A |
| Vehicle near-black body | newbatch-3 D5, poolbatch-P10 D2 | No vehicle | N/A |
| Shadow contract site A mismatch | newbatch-8 D5, `shadow-contract.cpp:1263/:1307` | Contract off at capture; no shadow in frame | **STILL-OPEN** (untestable here) |
| HUD absent | poolbatch-P10 D5 | Same | **NEW** [U], repeats |

## 5. Top 3

1. **D1 - the flat `(8,8,8)` aperture (most diagnostic).** Its uniformity (`std 0.2`) plus the lit corridor behind it (~22) is the only in-frame evidence that separates "unlit/untextured surface" from "dark room". One run: call the existing `[BldBlack]` probe from the legacy/IV interior path (`buildingPipe.cpp:3314`, throttle `:3362`) and re-shoot this exact camera with `buildingPipe=BUILDING_PS2` and with `stencilShadows=0`. If the aperture changes with the pipe it is a material/ambient collapse; if it changes with stencil shadows it is an opaque volume.
2. **D3 - flat untextured surfaces (11.9 % of the frame).** Log texdef name + raster pointer per building draw and bind a neutral textured fallback on texdb miss (`buildingPipe.cpp:286-320` doctrine). This is the same class as four earlier artifacts, so one receipt here closes several entries at once.
3. **D2 - the red-orange shoulder wedge.** Extend the `[PedTex]` receipt (`chars.cpp:1075`) with the bound texture name and material index, then check that shoulder sub-material's atlas page. Cheap, and it is the only genuinely new ped defect since the ped-white fix.

What this frame does *not* support: no black-mass, no ped-white, no sky, no vehicle, no night-crush and no colour-cast defect is measurable. Do not cite it as evidence for any of those families.
