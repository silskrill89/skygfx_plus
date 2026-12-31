# New Batch 9 - single-capture dissection

Lane: NB9 (read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Selection rule: `gta_sa_*` in `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`,
9th newest by mtime.

## Image

- **File:** `gta_sa_vEyieLptKp.png` (977,939 B, PNG, 1920x1080)
- **File mtime:** 2026-12-21 01:43:56 UTC
- **HUD overlay:** `B 12-21 01:36 | T 01:43:55.673 | 30 FPS | F 0 | C 0x0000`
  (build 12-21 01:36, captured 01:43:55)
- **In-game HUD clock:** `07:26`, full health, `$00000350`, radar with CJ/house icons
- **Scene:** street at night-level luminance, car from behind centre-bottom,
  road/kerb visible at the bottom, everything above the road pitch black.
- **Not already catalogued:** `vEyieLptKp` has no hit in `docs/artifacts/`
  (`screenshot-catalog-2026-12.md` stops at 2026-12-20 04:00).

## Measured pixels (this capture)

| Region | Measure |
|---|---|
| Whole frame | **67.0 %** of 4-px samples are `<= (6,6,6)` (the corpus high; B1 was 61.0 %) |
| Building mass, left-mid (400,450)-(700,650) | avg **(2,2,2)**, max **(2,2,2)** - exact black floor, zero variance |
| Building mass, right (1400,500)-(1800,700) | avg **(2,2,2)**, max **(2,2,2)** |
| Sky/top band (100,50)-(1700,400) | avg (5,5,5); the only bright pixels are HUD |
| Road, bottom (0,900)-(1920,1080) | avg (44,43,38) - lit, textured |
| Car (800,550)-(1200,850) | avg (14,14,12), max (106,105,99) - dim but textured |
| Red dot A ~(781,143) | peak **(171,15,15)** |
| Red dot B ~(1086,308) | peak **(169,5,5)** |
| Warm blob ~(300,250) | peak **(51,24,2)** |

The mass fill is the same `(2,2,2)` grade floor the black-mass consolidation
records for M1 (`docs/reports/black-mass-consolidation.md` §2.1), and it is
pipeline-invariant here (sky + buildings, one uniform fill, road and car in
front of it render normally).

## Defects

Severity 1-5 (5 = frame-destroying). Pixels are in the 1920x1080 frame.
Status is against the fix ledger (`black-mass-consolidation.md`,
`shot-batch-S*.md`, `MASTER-TODO.md`).

| # | Defect | Class | Status | Fix |
|---|---|---|---|---|
| D1 | **Giant black world mass over buildings** - uniform `(2,2,2)` fill, straight edges, blocks left and right of the car; road/car/HUD render in front of it | M1 giant world mass (consolidation §2.1; best fit (a) building PBR zero-output, alternative (b) opaque stencil volume, untested in-game) | **STILL-OPEN** | No code line can be named until the receipt decides (a) vs (b). Run consolidation §4: same camera with `buildingPipe=BUILDING_PS2` then `stencilShadows=0`; read `[BldBlack]` (`buildingPipe.cpp:3028-3055`: `tex`, `matCol`, `c24`, `rawAmb`, `floored`, `blend`, `zw`). Mass gone in A -> fix the building material path with the field that is 0; gone in B -> apply `SP_ShadowVolume` (`statecontract.cpp:250-289`) and re-test. |
| D2 | **Sky fully black, no gradient** - top band is `(2,2,2)` at a morning HUD clock (`07:26`); in B1 the sky above the mass kept its normal gradient | M1 sky-covering mass / sky state leak (`envmap.cpp:1265` leaves ZWRITE off, CULLNONE, fog off) - same family as intro `41UxR6bPwn` "spans the sky" | **STILL-OPEN** | May be the same polygon as D1 (as in B1/B6), so fix D1 first. If the mass clears and the sky is still black, log the sky pass at `envmap.cpp:1265` and restore ZWRITE/CULL/fog on exit; dump `GetDepthStencilSurface()` + `D3DVIEWPORT9` at the first world draw (hypothesis (d)). |
| D3 | **Two saturated red emissive dots with no source geometry or fixture** - ~(781,143) `(171,15,15)` and ~(1086,308) `(169,5,5)`, 189 px > (150,40,40) | Corona/light-sprite without fixture (`coronaShield.cpp`; same as S1 #8, S2 #5, S5 #3; `light-defects.md`) | **STILL-OPEN** | Force the corona shield on and re-shoot (S1 #8). Add a per-sprite log in the `CPointLights`/`CCoronas` window (`coronaShield.cpp:405-430`): source light pointer, world pos, colour before the `0xFF` factor (S5 #3), and the depth-test result. Then drop/attenuate the sprite when the source light's geometry is not drawn, or fix the intensity premultiply (`main.cpp:1568-1581` colour wrapper). ZTEST is already forced (`coronaForceDepthTest`), so this is the fixture/intensity half. |
| D4 | **Warm lamp glow painted over the black mass** - soft orange blob `(51,24,2)` at ~(300,250) with no fixture and no occlusion | Lamp/corona glow over geometry (S4 #5, S6 D3, B2 corona class) | **FIXED-EXPECTED** - the corona ZTEST force has landed (`coronaShield.cpp` `coronaForceDepthTest`: ZENABLE TRUE, ZFUNC LESSEQUAL, all three layers) but the blob still paints over the mass, so the fix failed to take | The surviving cause is the mass, not the sprite: if the mass is an opaque building it must write depth and the LESSEQUAL sprite behind it must fail. Check `zw`/`blend` at the mass draw (`[BldBlack]`, `buildingPipe.cpp:3028-3055`) and the draw order of the corona window vs the mass. `zw=1` + sprite still visible -> the corona pass runs before the mass, move it after the world; `zw=0` -> the mass is not a normal opaque building draw (supports hypothesis (b)/(d)). |
| D5 | **Morning clock, night luminance** - HUD `07:26`, road only avg L~43, sky black (low confidence: weather/timecycle could legitimately be dark, and D1/D2 may be covering the sky) | M3 / timecycle day-night consistency (`MASTER-TODO.md` §2; consolidation §2.3) | **STILL-OPEN** (low confidence) | Log `[PBR-Ambient] raw/final` and `[Tonemap] amb` plus `GetTimecycleAmbientPBR` at this hour (`pipelinecommon.cpp` ambient path) and compare with a forced 12:00 capture on the same save/weather. |

Absent in this frame: **M2 vehicle shadow skirt** (the ground under the car is
grey 34-83, not a hard-edged `(2,2,2)` decal), missing HUD (HUD and radar draw),
and the postfx block-grid overlay (S9/S10 class).

## Top 3 fixes

1. **M1 discriminator run (D1, D2).** 67 % of the frame is exact `(2,2,2)` -
   the highest measured share in the corpus - so this one run has the largest
   payoff. Two INI levers (`buildingPipe=BUILDING_PS2`, `stencilShadows=0`) and
   the existing `[BldBlack]` receipt separate (a) from (b) in one capture.
2. **Depth/draw-order receipt for the mass (D4).** The landed corona ZTEST
   force is not removing the glow over the mass; that is only possible if the
   mass writes no depth or is drawn after the sprite. Both outcomes are strong
   evidence for (b)/(d) over (a) and cost one log read.
3. **Corona fixture/intensity logging (D3).** The two red dots have no source
   geometry; one per-sprite log (source light, world pos, pre-`0xFF` colour,
   ztest result) identifies the lamp and whether the fixture or the intensity is
   missing.

## Limitations

- Read-only lane: no cropping or upscaling; sub-region analysis is at full-frame
  resolution with 4-px sampling for the black fraction.
- Single frame: no A/B, so every status above is a ledger match, not a bisect.
- The in-game clock is taken from the HUD; the dark-at-07:26 reading is
  therefore low confidence (D5).
