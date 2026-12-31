# newbatch-3 - gta_sa_bJjQPC4hqM.png

Lane: NB3 (read-only apart from this file). Date: 2026-12-21.
Image: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_bJjQPC4hqM.png`
Time: file mtime 2026-12-21 01:44; in-game overlay `T 01:44:32.907`, build `B 12-21 01:36`
(146 FPS). HUD clock reads **08:03**.

Session context (live `skygfx_dbg.log`, covers this capture to the second):
`pipeline=GTAIV(4)`, `buildingPipe=GTAIV(2)`, `vehiclePipe=GTAIV(9)`, `colorFilter=GTAIV(7)`,
`ivMode=1`, `shadowContractEnable=1`, `stencilShadows=1`, `fixShadows=0`, `pedShadows=1`,
`pedTexResync=1`, `pedOpaqueContract=1`, `dualPassPed=0`, `depthPrepassEnable=0`,
SSAO off, SMAA on, normal buffer off.

Scene: night street corner. CJ stands on a pavement in front of a parked sedan, a
yellow taxi sits behind, a stone building with working texture/lighting fills the left,
a textured tree canopy hangs top-centre.

## Measured evidence

| Metric | Value |
|---|---|
| Global mean luma | 55.6 |
| Pixels < L8 outside HUD | **25.2 %** of frame |
| Dominant colour in that region | exact **(2,2,2)** (grade black floor), p99 of region ≈ 2 |
| Largest black component | ≈306k px, bbox x964-1788, y0-548; left edge follows tree/bush silhouette (x1096→1140→984→964), **not** one straight polygon line |
| Pavement patch (400x100) | mean (82.7,82.7,82.7), **std 4.3** - no texture grain |
| Road patch (600x78) | mean (73,73,73), **std 4.7** - no texture grain |
| Ped body patch | mean (129,122,110), low saturation - untextured mannequin |
| Left building wall | textured and lit normally (beige stone, window frames) |
| Taxi | textured and lit normally (checker band, plate, hood decal) |

Log receipts in the same window: `[PedAmb] ... match=1` (ambient correct) and
`[PedTex] stage0 mismatch cache=... dev=... -> mat='torso' ras=... (atomic=... mats=5)`
(throttled, fires every 10 s). `[ShadowState] bld_shadow_in` shows ZWRITE drift
`dev=0 drv=1` (`drift=0x000400`) and `[BldEntity] switch_in` shows device blend off
(`dev ... blend=0`) while the RW/driver layers say on.

## Defect table

| # | Defect | Class | Status | Fix (minimal) |
|---|---|---|---|---|
| D1 | Player ped renders as a featureless white/grey mannequin - no skin, cloth or face diffuse, shading only | Ped-white / stage-0 texture path (ledger: S1 #5, S2 D2, S3 D1, S4 #1, S9 D2, S10 D3, B2 D2, B9 D6; `pedwhite-A/B/C`) | **STILL-OPEN** - known class, no landed fix removed it | `src/entities/chars.cpp:1509` + `:1527-1534`: re-validate stage-0 sampleability after each per-material bind (resync currently runs once per atomic before the skin binds - `pedwhite-C` U9). Replace the 2 s `[PedWhite]` receipt (`chars.cpp:979-988`) with the bounded per-atomic sequence in `pedwhite-C` §3. A/B `pedTexResync=0`. |
| D2 | Upper-right ~25 % of the frame crushed to exact (2,2,2); sky/distant world gone | M1 black-mass family / M3 night crush (M1 verdict unresolved in `black-mass-consolidation.md`) | **STILL-OPEN** - known class | Run the consolidation §4 A/B at this spot: read `[BldBlack]` (tex, matCol, c24, rawAmb, floored), re-shoot with `buildingPipe=PS2`, then `stencilShadows=0`. Edge here follows silhouettes (not a straight wedge), so the night-crush branch (D4) should be excluded first. |
| D3 | Pavement and road are flat neutral grey with no texture detail (std 4.3/4.7 while mean ~73-83) | TEX / untextured world material (ledger: S6 D5, S8 D2, B8 D1) | **STILL-OPEN** - known class, partial | `src/render/buildingPipe.cpp` material path: log texdef name + raster per draw; on texdb miss bind a neutral textured fallback instead of flat grey (same fix as S8 D2). |
| D4 | Scene rendered with night lighting/ambient while the HUD clock reads 08:03 (daytime) | Timecycle day/night consistency (MASTER-TODO §2 open regression) | **STILL-OPEN** - known class, medium confidence (a tester time-freeze would also explain it) | `src/render/pipelinecommon.cpp:345` `GetTimecycleAmbient`: log the CClock hour + chosen timecyc slot + ambient in one line (the ambient values already print via `[PedAmb]`; the hour does not). If hour=8 selects a night slot, fix the slot selection in the weather path. |
| D5 | Near sedan body reads near-black (mean ≈ (11,15,11)) with no clear specular/env response | Vehicle near-black body (ledger: B9 D2) | **STILL-OPEN** - low confidence (could be dark paint at night) | `src/render/vehiclePipe.cpp:1635` `vehiclePipe_setupMaterial` + dual-pass gate (`:1858`): log paint material/mask/spec per vehicle draw before changing anything. |

Counts: **FIXED-EXPECTED 0 · STILL-OPEN 5 (1 low-confidence: D5) · NEW 0.**
Nothing here contradicts a landed fix: the shadow contract, which is now enabled in this
INI, was never a claimed fix for any of these, and the (2,2,2) region is present in
non-PBR pipes exactly as the consolidation predicts.

## Top 3 fixes ranked

1. **D1 - ped stage-0 sampleability (`chars.cpp:1509/1527-1534`).** Highest impact: the
   player is unreadable in every frame. The ambient receipt already proves lighting is
   not the cause (`match=1`), the ped-white reports give the exact invariant to enforce,
   and there is a concrete repair path (mirror the vehicle fallback idiom).
2. **D2 black region, gated on D4's hour/slot log.** Largest area (25 % of frame) and
   the M1 verdict is still open; one cheap log line (hour vs timecyc slot) can
   reclassify it as night crush before spending a run on the `[BldBlack]` /
   `stencilShadows` A/B.
3. **D3 - ground texture receipt (`buildingPipe.cpp` material path).** Large, persistent
   flat-grey area; the receipt (texdef + raster per draw) is small and decides between
   texdb miss and an intentionally plain material.

## Notes

- Not counted as defects: the taxi, the left building and the tree are correctly
  textured and lit, so this is not a global texture/material failure.
- Log-only observations for the shadow lane: `bld_shadow_in` ZWRITE drift
  (`dev=0 drv=1`, drift=0x400) and `[BldEntity] switch_in` device blend off - the first
  capture taken with `shadowContractEnable=1`, and drift is still present at building
  entry. Not visible as an image defect in this frame.
- The near car's glass/interior read plausibly (green glass, red seats); D5 is only about
  the dark body panels and is low confidence.
