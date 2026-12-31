# crashbatch-4

Image: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_G734wtQ3sE.jpg`
(4th newest GTA shot, 03:53:52). Session line burned into the frame:
`8-12-21 03:13 | T 03:53:46.745 | 95 FPS | F 0 | C 0x0000`.

Scene: Los Santos airport arrivals hall interior (interior colour set), CJ leaning over the
luggage carousel, queue-barrier rope on the right, arrivals board centre.

## Method and limits

- Pixel measurements run directly on the 1920x1080 JPEG (PIL/numpy): region means/stds,
  percentiles, connected components of thresholded masks, 64x64 block flatness map and a
  9x9 high-pass energy per region. No file was written except this report.
- **No runtime receipts for this frame.** `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` now
  starts at 17:50 the same day (rotated/overwritten); nothing from the 03:53 run survives
  (`grep -c "03:53"` = 0). Every code chain below is therefore a static path, not a logged one.
- JPEG compression adds ~1-2 levels of noise; no measurement below depends on less than that.
- Severity 1 = cosmetic, 5 = scene unreadable. Status: **FIXED-EXPECTED** = a landed fix should
  have removed it; **STILL-OPEN** = known class, no landed fix removes it; **NEW** = not in the
  ledger. Ledger = `docs/reports/black-mass-consolidation.md`, `docs/MASTER-TODO.md`, the
  `shot-batch-S*/newbatch-*/poolbatch-*` docs.

## Defects

| ID | Defect | Location | Sev | Measured pixel evidence | Likely code chain (file:line) | Ledger status | Minimal fix |
|----|--------|----------|-----|-------------------------|-------------------------------|---------------|-------------|
| D1 | **Hard-edged black wedge at the base of the right-hand doorway** - uniform fill, vertical left edge, diagonal right edge | bbox x1496-1673, y814-889 | **2** (low confidence, identity unconfirmed [INF]) | Largest connected component with maxRGB<10 = **8119 px**; interior p50 = **exactly (8,8,8)** (p95 40 at the edge only); row y=855 goes (75,74,70) at x1470 -> **(8,8,8) from x1500** (hard edge, no falloff); per-row left edge pinned at x1496-1498 while the right edge grows 1598->1673 downward; it sits on hall floor of mean **(111,107,104)** and beside the blue-lit doorway (18,24,36). Whole frame: only 0.17 % black pixels (3572), mean (105,100,95) - this is the only black mass in the frame | If it is a world draw: legacy/PBR building material path - stage-0 bind `src/render/buildingPipe.cpp:2564` (also :2196, :2748), `bldSetTexture` :481, ambient `bldSanitizeAmbient(GetTimecycleAmbientPBR())` :826 -> `src/render/pipeline_ambient.cpp:401`, floor receipt :471; `[BldBlack]` receipts :3395 (legacy) / :4142 (PBR). If it is a shadow: decal spans `src/render/shadowContract.cpp:541` / :548 | **NEW** (M1/M2-adjacent; no ledger entry matches a 143x71 interior wedge). Alternative non-defect reading: it is the genuinely unlit corridor floor behind the doorway - a dark room at 03:53, which would make it sev 0 | Do not change code. Extend the `[BldBlack]` line with the atomic screen-space bbox (already requested in poolbatch-P6) and re-shoot this corner; if the receipt shows a doorway-interior atomic, close as WONTFIX |
| D2 | **No contact or cast shadow under any prop in the interior** (crate on the belt, board stand, tyre stack, queue posts) | crate base x230-430 y900-935; belt x430-900 y940-1010; left post base x1430-1490 y860-930 | **2** (low confidence - interiors can be shadowless in vanilla; CJ's feet are below frame so his blob cannot be judged) | Belt directly under the crate = (84,52,30) - the crate's own rust colour, **no dark band**; open belt in front = (75,72,68). Floor next to the left post (80,76,73) vs floor 250 px away (78,74,71) - **no contact darkening**. No prop in the frame has a shadow footprint. Config (deployed INI): `shadowPed=1`, `pedShadows=1`, `stencilShadows=1`, `shadowContractEnable=1`, `shadowMode=3`, but `fixShadows=0` | `src/render/shadowContract.cpp:1263-1266` (four hook sites), :541/:548 decal spans, :1251 skip when disabled; `docs/MASTER-TODO.md:188` (contract default off, "stabilise then default on"), :115 (one texture ref leaked per stencil pass) | **STILL-OPEN** (SHADOW family: S3-D2, S6-D7, S8-D5, S9-D8, NB1-D4, NB5 #4, P9-D3) | Add the `[ShadowState] bld_shadow_in/out` receipt for one interior span before touching code; confirm the CShadows hooks fire indoors at all |
| D3 | **Flat, untextured wall patches** - essentially a constant colour over large areas | right wall x1792-1856 y320-384; left wall x256-320 y256-320, y576-640; x576-640 y448-512 | **1** | 64x64 blocks with std **0.90-1.36** (mean 137-151); high-pass energy on x1800-1900 y300-420 = **hf 0.4** vs ceiling 4.3-5.0, ped jeans 6.1, ped skin 6.7. A 10-level gradient exists, no albedo detail | Stage-0 bind `src/render/buildingPipe.cpp:2196/:2564/:2748/:3795`, `bldSetTexture` :481 (white fallback :303) | **STILL-OPEN** (TEX / untextured world material: S6-D5, S8-D2, P7-D2, B8-D1, P5-D4) - but a plain painted interior wall is legitimate, hence sev 1 | Log texdef name + raster + live sampler tuple once per distinct material at this draw; if it is a texdb miss, bind a neutral textured fallback |
| D4 | **Ped material - no defect found** (negative finding) | CJ, whole body | 0 | Skin (86,63,49), hf 6.7; jeans (54,59,62) blue-dominant, hf 6.1; tank top (110,106,97), hf 4.8 with fold shading; face shows eyes and mouth; p95 of the torso 182 - not clipped | `src/entities/chars.cpp:924` `chars_PedStage0Resync`, gate :926, per-material resync :1718-1733, stage-0 bind :1107/:1161, interior flag :1476, `[PedAmb]` :1513; INI `pedTexResync=1`, `pedOpaqueContract=1`, `interiorAmbientFix=1` | **FIXED-EXPECTED - took in this frame.** The white-mannequin class is NOT reproduced here despite being reported failing in S1#5, S2-D2, S3-D1, S4#1, S9-D2, S10-D3, B2-D2, B9-D6, P1-D1, P5-D3, NB1-D2, NB2-D1, NB4-D1, NB5#2 | None. Keep this frame as the *control*: diff a failing exterior frame's `[PedTex]/[PedWhite]/[PedAmb]` receipts against this interior frame to isolate the trigger (the class is conditional, not global) |

Also checked, no defect: sky (**N/A** - interior, zero sky pixels, the ceiling fills the top),
vehicles (**N/A** - none in frame), alpha (rope belt, ped and crate silhouettes are clean; no
fringe or hole found), colour cast (white column (150,147,143), dR-B = 7 - neutral; the warm
ceiling (143,130,111) is consistent with the warm ceiling light; whole-frame mean (105,100,95)),
exposure (interior properly lit - the "interior pitch black" failure mode of
`pipeline_ambient.cpp:148-160` is absent), performance (95 FPS in the overlay vs 16 FPS in the
02:31 batch).

## Counts

**FIXED-EXPECTED 1** (D4, took) - **STILL-OPEN 2** (D2, D3) - **NEW 1** (D1, low confidence).

## Most diagnostic

**D4.** This interior frame runs the same levers (`pedTexResync=1`, `pedOpaqueContract=1`,
`interiorAmbientFix=1`) as the frames where the ped renders as a white mannequin, yet the ped
here is fully textured. That rules out "the lever is off" and "the resync never runs" as the
cause of the ped-white class and points at a scene-dependent trigger (interior colour set,
timecycle slot/weather, or a particular model/material set). It also shows the interior
ambient path (`pipeline_ambient.cpp:62-67`, :148-160) working, so the M3 darkness class is not
active in interiors either.

## Top 3 fixes

1. **D2 - make shadows observable indoors (sev 2, STILL-OPEN).** One `[ShadowState]` in/out
   receipt for an interior span (`shadowContract.cpp:541/:548`, hooks :1263-1266). Today the
   deployed INI turns everything on (`shadowPed/pedShadows/stencilShadows/shadowContractEnable`)
   and the frame shows no footprint at all - a receipt decides whether the hooks fire indoors
   before any blend/depth code is touched (`MASTER-TODO.md:188`).
2. **D1 - attribute the doorway wedge (sev 2, NEW).** Extend `[BldBlack]`
   (`buildingPipe.cpp:3395/:4142`) with the atomic screen-space bbox, re-shoot this corner. It
   is the only black mass in an otherwise clean frame; one receipt either closes it as a dark
   corridor or promotes it into the M1 family.
3. **D3 - identify the flat wall material (sev 1, STILL-OPEN).** Log texdef + raster + sampler
   tuple per distinct material at `bldSetTexture` (`buildingPipe.cpp:481`); a texdb miss gets a
   neutral textured fallback, a genuinely plain wall gets closed.
