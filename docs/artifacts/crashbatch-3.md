# crashbatch-3

Lane: S3 (read-only apart from this file). Date: 2026-12-21.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Screenshot: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_O9NLdecw1A.png`
(1920x1080, 3rd newest, capture time 14:42:56; in-frame debug bar `T 14:42:44.739`, `B 12-21 14:20`, `56 FPS`).

Tags as in `black-mass-consolidation.md`: **[V]** verified in source, **[M]** measured pixels, **[INF]** inference, **[U]** unverified.

---

## 0. Provenance and limits (read before the table)

- **Build age.** The in-frame bar says build `12-21 14:20`; the deployed `skygfx.asi` is now `17:18`. Line references below are from the **current tree** and may postdate the capture's build by a few commits. [V]
- **No matching log.** `skygfx_dbg.log` was restarted at 17:50:50 and covers only 17:50-17:53; it has **0** lines for the 14:42 capture. `skygfx.ini` was last written 16:34, i.e. **after** the capture, so the levers I can read now are indicative, not a record of this frame. [V]
- **Levers (current INI, use with the caveat above):** `pipeline = GTAIV`, `buildingPipe = GTAIV`, `vehiclePipe = GTAIV`, `colorFilter = GTAIV`, `stencilShadows = 1`, `shadowContractEnable = 1`, `fixShadows = 0`, `depthPrepassEnable = 0`, `pedShadows = 1`, `pedTexResync = 1`, `pedOpaqueContract = 1`, `altTimecycEnable = 0`, `pbrAmbientFloor = 0.202`, `ambientFloor = 0.102`, `ambientNightClamp = 1`. The HUD style in the frame (block clock, gothic "Ganton", blip labels) is the GTA-IV HUD, consistent with `pipeline = GTAIV`. [V/INF]
- **What one still cannot decide.** Pixels prove *what* is black and *where*; they cannot separate a zero-lit world from an opaque black polygon drawn over it (both land on the grade floor `(2,2,2)` - consolidation §1.5). The in-game discriminators are named per defect.

---

## 1. Measurements

Computed from the PNG with PIL (`Image.open(...).convert('RGB')`, full-resolution scans):

| Region | exact `(2,2,2)` | p50 | p90 | p99 | max |
|---|---|---|---|---|---|
| whole frame | **91.5 %** (1,897,496 / 2,073,600) | 2 | 2 | 39 | - |
| world mid band (y140-860) | 91.1 % | 2 | 2 | 39 | - |
| sky, top-left x100-700 y140-400 | 86.8 % | 2 | 2 | 2 | 20 |
| central silhouette x560-1130 y180-990 | 76.4 % | 2 | 21 | 26 | 27 |
| radar disc x0-230 y860-1080 | 57.5 % | 2 | 9 | - | 93 |

- **World pixels above L40:** **0 contiguous** - every 64-px block with pixels > L40 is HUD: Ganton (y960-1024), clock/money (y64-192), radar labels (y896-1024), debug bar (y0-64). The whole 3D world (sky, buildings, ground, the silhouette) is at or below **L36**, with isolated specks up to L50. [M]
- **Channel spread in the world:** <= 3 everywhere (neutral grey). The only saturated colours are HUD: "Ganton" `(179,208,243)`, money green, red health bar. [M]
- **No sky gradient anywhere:** the top band is flat `(2,2,2)`; no stars, no horizon haze. [M]
- **HUD is intact:** Ganton p90 = 210, clock/money readable, blips draw. So the blackout is **world-only**, not a dead frame. [M]

---

## 2. Defect table

| # | Defect | Location | Sev | Measured evidence | Likely code chain (file:line) | Minimal fix | Ledger |
|---|---|---|---|---|---|---|---|
| D1 | **Whole 3D world black** at a daytime clock | entire frame | **5** | 91.5 % exact `(2,2,2)`; world p90 = 2, max L36; 0 contiguous world pixels > L40; HUD bright (Ganton 210) | Dominant **M1/M3** family. Candidates in this tree: GTAIV building callback `buildingPipe.cpp:2103-2330` (`bldLegacyReceipt` :2290, `bldPSProbe` :2321); ambient choke `pipelinecommon.cpp:375` (`GetTimecycleAmbient`), night ceiling `pipelinecommon.cpp:195-238` floor :175/:224; final grade `postfx.cpp:5470` (`ColourFilter_switch`) | Do **not** touch the floor/grade. One run at this camera with `postfxDumpDebug` reads `[BldPS] px=` (a), `[BldBlack]` fields, and `[WxHour]` (D3); then A/B `buildingPipe=BUILDING_PS2` and `stencilShadows=0` | **STILL-OPEN** (M1 dominant class; no landed fix removed it) |
| D2 | **Sky renders pure black, no gradient** | top band, y140-420, full width | **4** | 86.8 % exact `(2,2,2)`; p90 = 2; max 20 | Sky drawn from `CTimeCycle::m_CurrentColours` `skyTop/skyBot` (`gta.h:309,328`, `weather.cpp:355,532`). Cloud/sky pass state: `main.cpp:2699-2900` (`cloudRenderFix`, `CClouds__Render`). `altTimecycEnable = 0` so `weather.cpp:605-614` keeps vanilla values | Log `[WxHour] tcSkyTop/tcSkyBot` unthrottled at this hour; if skyTop is bright and the frame is still black the sky draw/state is at fault (cloud shield at `main.cpp:2748-2758`), if skyTop is black it is the timecycle slot (D3) | **STILL-OPEN** |
| D3 | **Day/night inconsistency** - HUD clock `10:52`, world rendered as night | HUD top-right vs world | **4** | Clock readable `10:52`; world at grade floor; `MASTER-TODO.md:38` lists the class open | Slot math `weather.cpp:543-595` (slots 0/5/6/7/12/19/20/22h; at 10:52 slot 3->4, t = 0.774 **day**) → `Weather_Update` call `main.cpp:2130` → `GetTimecycleAmbient` `pipelinecommon.cpp:375`. The `[WxHour]` receipt already exists at `weather.cpp:532` | Capture with `[WxHour]` visible: hour, slot, tcSkyTop/tcAmb in one line; that separates "wrong slot" (fix selection) from "right slot, black output" (D1/D2) | **STILL-OPEN** (`MASTER-TODO.md:38`) |
| D4 | **Central silhouette unlit / untextured** | x ~560-1130, y ~180-950 | **3** | 280-px-wide, ~720-px-tall mass, 76.4 % exact `(2,2,2)`, peak L27, neutral grey (spread <= 3), smooth shading 14->27, no albedo | Material path of an unidentified foreground object. If ped: stage-0 resync `chars.cpp:924` (`chars_PedStage0Resync`), per-material bind `chars.cpp:1718-1733`. If building: `buildingPipe.cpp:2103-2330`. No skin tone [M] argues against a textured ped | Bind identity: log atomic/material + stage-0 raster once for this object (existing `[PedTex] stage0 mismatch` at `chars.cpp:1074-1075` or `[BldBlack]`) before changing anything | **STILL-OPEN** (untextured-material class; ped levers are on, so a ped would be FIXED-EXPECTED-failed) |
| D5 | **Radar/minimap content black** - only blips, labels, one street line draw | bottom-left, x0-230 y860-1080 | **3** | Radar disc 57.5 % exact `(2,2,2)`; NW quadrant max 2; flat 8-9 fill in SW/SE; icons up to 93 | Radar raster / texture-alpha classification, or HUD ordering vs the grade (`ColourFilter_switch`, hook `0x704D1E`, `postfx.cpp:5470`) | Log radar raster + TAC class; confirm HUD draws after the colour filter | **STILL-OPEN** (known: newbatch-5 #5, S9 D6, S10 D6) |

Counts: **FIXED-EXPECTED 0 · STILL-OPEN 5 · NEW 0.** No defect in this frame falls outside the ledger.

---

## 3. Per-defect reasoning

### D1 - whole-world blackout (sev 5, dominant)

The frame is not "dark": it is pinned to the grade's black floor. 91.5 % of all pixels are exactly `(2,2,2)`, and outside the HUD nothing exceeds L36. Consolidation §1.5 warns that `(2,2,2)` is shared by building masses, shadow skirts and backdrop quads, so colour cannot attribute it.

Two shapes argue between the M1 members:
- The central silhouette **shades** (14 -> 27 following its outline). A flat opaque fill would not produce a gradient; a lit object would. [M/INF]
- There is **no bright sky above any edge**. An opaque M1 wedge normally leaves a bright sky above its straight top edge (B1, B2, B6 in the consolidation). Here the sky is black everywhere, which is more parsimonious with a near-zero illumination or a black sky than with a wedge that happens to cover the entire sky. [INF]

That keeps both M1 (a) building/material zero-output and M1 (b) opaque stencil volume alive, and adds M3 (exposure/ambient) as a strong third for this particular frame. It is not decidable from one still.

### D2 / D3 - sky black at a daytime clock

At 10:52 the game's own slot selection is daytime (`weather.cpp:589-595`: slot 3=7h -> 4=12h, timeInterp 0.774). `altTimecycEnable = 0`, so `Weather_Update` returns early after `Weather_ApplyDirColumn` (`weather.cpp:605-614`) and does **not** overwrite the game's colour set. So the expected `skyTop` is a bright day value, yet the measured sky is `(2,2,2)`. Either the sky draw is producing nothing (state/shield in `main.cpp:2699-2900`) or the colour set actually in memory at capture time was night values (a tester time-freeze, or the 16:34 INI differing from the capture). The existing `[WxHour]` line prints hour + slot + `tcSkyTop/tcSkyBot` together and settles this in one run - no code change needed to discriminate.

### D4 - the silhouette

It is neutral grey with no skin tone and no texture variation, and it tapers to a single point at the base, so it is more likely world geometry (tree/lamp/building fragment) than a ped. I am not asserting which. The honest read: it is the only world object with visible shading, and it tops out at L27, so it is part of the D1 blackout but also independently untextured. Bind identity is logged already (`[PedTex]` / `[BldBlack]`); do that first.

### D5 - radar

The map fill is black while blips/labels draw, matching the known radar class. Low risk, low priority.

---

## 4. Not defects (checked)

- **HUD:** clock, money, Ganton, health bar, blips all draw and are readable - the frame is not dead. [M]
- **Vehicles / peds / shadows:** no vehicle or ped is identifiable in the frame, so I make **no** claim about them. Absence of a defect claim here is not evidence that they are correct.
- **No `(2,2,2)` polygon edge over a bright sky:** unlike B1/B2/B6, this frame has no wedge-over-gradient signature, which I use in D1 to down-rank the opaque-wedge reading (not to exclude it).

---

## 5. Report

- **Defect count: 5** (D1 sev 5; D2, D3 sev 4; D4, D5 sev 3). Reconciliation: FIXED-EXPECTED 0, STILL-OPEN 5, NEW 0.
- **Most diagnostic: D1 - whole-world blackout.** It is the dominant class, and this frame adds one useful fact to it: the entire sky is below L36 with no wedge-over-sky edge, which shifts weight for *this* capture toward near-zero illumination (M3 / material zero-output) rather than an opaque stencil volume. `(2,2,2)` exactness cannot attribute it; the `[BldPS]` readback can.
- **Top 3 fixes (ordered):**
  1. **Run the M1 discriminator at this camera and read existing receipts** (D1): `[BldPS] px=` (`buildingPipe.cpp:2321`), `[BldBlack]` (`buildingPipe.cpp:2290`), then A/B `buildingPipe=BUILDING_PS2` and `stencilShadows=0`. If `px` is `(2,2,2)` the PS writes black (shader/ambient/IBL); if `px` is non-black the blackness is later (blend/overwrite/grade).
  2. **Read `[WxHour]` to split D2/D3**: one unthrottled line (`weather.cpp:532`) already prints hour, slot and `tcSkyTop/tcSkyBot`; bright skyTop + black frame means the sky draw/state is at fault, not the timecycle.
  3. **Bind-identity log for the silhouette (D4)**: one material/stage-0 line decides ped vs building and whether the untextured read is real, before any material code changes.
