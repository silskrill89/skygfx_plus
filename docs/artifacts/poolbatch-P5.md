# Pool batch P5 - single-capture dissection

Lane: P5 (read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Selection rule: `gta_sa_*` in `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`,
newest-first by mtime, **5th newest**.

## Image

- **File:** `gta_sa_FikA5pBIAm.png` (1,919,011 B, PNG, 1920x1080 RGBA)
- **File mtime:** 2026-12-21 02:31:16 UTC
- **HUD overlay:** `B 12-21 02:27 | T 02:31:14.351 | 21 FPS | F 0 | C 0x0000`
  (build 12-21 02:27, captured 02:31:14). No radar/health/money HUD is drawn.
- **Scene:** alley between a sunlit stone wall (left) and a dark wall/fence
  (right), dusk sky with a pink horizon band, one lit street lamp at the end of
  the alley, a car and a ped silhouetted in the middle distance.
- **Not already catalogued:** `FikA5pBIAm` has no hit anywhere in `docs/`.
- **No log for this capture:** statuses below are ledger matches, not bisects.

## Measured pixels (this capture)

Sampled with PIL/numpy at full resolution.

| Region | Measure |
|---|---|
| Whole frame | **39,751 px** exactly `(2,2,2)` = **1.92 %** of 1920x1080 |
| Sky triangle core (300,210)-(420,380) | **76.6 %** exactly `(2,2,2)`, p50 **2**; top colour `(2,2,2)` x18,053 |
| Sky triangle extent (exact black, per row) | y170 x433-460 · y230 x325-452 · y290 x215-445 · **y310 x207-443 (widest)** · y370 x357-436 · y390 x407-433; bbox ~(207,165)-(460,395), ~31k px = **79 % of all exact-black pixels in the frame** |
| Column x=360 | sky lum 109-110 above y~205 -> **2** from y~210 to y~380 -> wall 38-51 below: the mass floats over the sky and touches the wall roofline |
| Car body (740,600)-(890,660) | **55.2 %** exactly `(2,2,2)`; only **16 %** of body px > 60; p99 171 (tail light), max (255,155,110) |
| Car black bbox | (718,590)-(888,676), 8,197 exact-black px |
| Ped torso (930,640)-(1070,820) | mean **(45.4,43.0,40.1)**, p95 58, std (24,16,10) - flat, no albedo boundaries |
| Ped skin-like px | 820 of 32,000 (2.6 %) in (920,640)-(1080,840); most is the horizon showing between limbs |
| Ground foreground (300,900)-(900,1050) | mean (36.7,32.2,24.0), **std (2.7,2.2,2.7)** - no texture detail |
| Under ped y870-950 x900-1100 | mean (40.2,36.3,28.1), p10 27 |
| Control y870-950 x500-700 | mean (39.8,34.6,26.5), p10 26 - **no contact darkening** |
| Under car y690-740 x700-900 | mean (47.5,41.8,33.7) vs control (50.6,47.5,39.3) - 3-6 levels, no shadow |
| Clean sky (600,200)-(900,400) | mean (115,131,140) - normal gradient, the mass is foreground geometry |

## Defects

Severity 1-5 (5 = frame-destroying). Status against the fix ledger
(`docs/reports/black-mass-consolidation.md`, `shot-batch-S*.md`, `MASTER-TODO.md`).

| # | Location | Defect | Sev | Measured evidence | Code chain (file:line) | Status | Minimal fix |
|---|---|---|---|---|---|---|---|
| D1 | (207,165)-(460,395), upper-left over sky | **One planar black wedge/triangle**, hard straight edges, uniform fill | **4** | 76.6 % exact `(2,2,2)` in the core; ~31k px; row extents above; column x=360 goes 109 -> 2 -> 38 | `buildingPipe.cpp:2812` `bldLegacyReceipt` -> log `:2893`; VS colour floor `:2697`; ZWRITE save/restore `:1888-1946`; forced TRUE `:2996`; `[ShadowState]` `:3980`/`:4008`; shadow contract hooks `shadowContract.cpp:754-755` (static-site mismatch note `:30`); `SP_ShadowVolume` `statecontract.cpp:251` | **STILL-OPEN** (M1 giant world mass, consolidation §2.1 - same signature as the intro group "geometric triangle edges slice sky", candidate (b) opaque shadow volume / (a) building PBR) | Run the §4 discriminator at this corner: same camera with `buildingPipe=BUILDING_PS2`, then `stencilShadows=0`. Gone with PS2 -> fix the building material path using the `[BldBlack]` field that is zero (`tex`, `matCol`, `c24`, `rawAmb`, `floored`). Gone with `stencilShadows=0` -> apply `SP_ShadowVolume` (`statecontract.cpp:251`) via `stateTxnBegin` around the volume span instead of capture-only `shadowContract.cpp:476`. |
| D2 | (718,590)-(888,676) | **Vehicle is a flat black silhouette** - no paint, windows, or body lines | **3** | 55.2 % exact `(2,2,2)` in the body box, 8,197 exact-black px; p99 171 is the tail light only | `vehiclePipe.cpp:1635` `vehiclePipe_setupMaterial` -> dual-pass `D3D9RenderDual` `:1858` -> ambient upload `GetTimecycleAmbientPBR()` `:2283` (`[VehAmb]` receipt `:2285-2298`) | **STILL-OPEN** (vehicle black body: B9 D2, S5 #4, `alpha-defects.md` #6-7). The ambient-floor fix is already landed at `:2283` and did not lift it | Log paint material/mask/spec + `[VehAmb] raw/floored` per vehicle draw first. If floored ambient > 0 and the body is still `(2,2,2)`, the zero is downstream of ambient (paint-noise/IBL multiply or mask) - check the material-diffuse fallback bind `:1254-1285`. |
| D3 | Centre (920,590)-(1110,870) | **Ped is a featureless dark mannequin** - no skin/cloth albedo, shading only | **3** | torso mean (45,43,40), p95 58, 2.6 % skin-like px | `chars.cpp:924` `chars_PedStage0Resync` -> `[PedTex] stage0 mismatch` `:1075` -> per-leg resync `:1724`/`:1728`/`:1733` -> P7 hand-back `:1120` -> flat-ped comment `:1653-1655` | **STILL-OPEN** (ped stage-0 material: S1 #5, S3 D1, S4 #1, S9 D2, S10 D3; B3 keeps it STILL-OPEN, B4/B5 mark it FIXED-EXPECTED-failed). Low confidence: backlight could explain darkness, but not the missing albedo boundaries | A/B `pedTexResync` / `pedOpaqueContract` (`skygfx.h:832-835`); then re-validate stage-0 after each per-material bind (the skin pipeline rewrites stage 0 per material, see the `:1720-1726` comment) instead of once before each leg. |
| D4 | Foreground road/pavement | **Flat untextured ground** | **2** | mean (37,32,24), std (2.7,2.2,2.7), p5 21 / p95 39 | `buildingPipe.cpp:2812` receipt fields (`tex`, `ras`) printed at `:2893`; material bind path of the legacy callback | **STILL-OPEN** (TEX / untextured world material: S6 D5, S8 D2, B8 D1) | Log texdef name + raster per draw at the receipt; on a texdb miss bind a neutral textured fallback instead of flat grey. |
| D5 | Under ped and car | **No contact/blob shadow** | **2** | under-ped mean equals the side control (40.2 vs 39.8); under-car only 3-6 levels darker | `shadowContract.cpp:239` gate, `:476` `SP_ShadowDecal` span, install sites `:754-755`, static-site mismatch `:30` | **STILL-OPEN** (SHADOW class: S3 D2, S6 D7, S8 D5, S9 D8) | Confirm `shadowContractEnable=1` and both static sites hooked; hook the callee `0x708300` at entry so both `CShadows::RenderStaticShadows` callers are covered; verify the shadow raster has alpha. |

Absent in this frame: **M2 vehicle shadow skirt** (no hard `(2,2,2)` decal under
the car), night crush (sky keeps its gradient, sunlit left wall at mean 108),
corona dots, and the postfx block-grid overlay.

## Explained / not classified as defects

- Top-left jagged mass and the thin streaks across the sky (y~40-165,
  x~320-960): dark olive silhouettes, dark px mean **(14.8,16.2,8.5)**, 0 %
  exact `(2,2,2)` in the mass core - backlit palm foliage, not the black mass.
- The diagonal line descending from ~(1180,40) to ~(1280,440): right wall
  roofline edge (sample at x1160-1240/y40-200 is sky-blue, mean (77,120,163)).
- Lamp glow at ~(1000,320), peak (255,255,203): emissive fixture.

## Counts

| Status | Count |
|---|---|
| FIXED-EXPECTED | **0** |
| STILL-OPEN | **5** (D1-D5; D3 low confidence) |
| NEW | **0** |

FIXED-EXPECTED check: no landed fix in `MASTER-TODO.md` or the black-mass ledger
claims to remove D1/D4/D5, and the one landed fix that touches D2 (the vehicle
ambient floor, `vehiclePipe.cpp:2283`) did not lift the black body.

## Top 3

1. **D1 - run the M1 discriminator.** The wedge is 79 % of the frame's exact-black
   pixels and is the only defect with a decision procedure already written
   (consolidation §4). Two INI levers decide (a) vs (b), and the same run also
   settles D4/D5 context.
2. **D2 - find where the vehicle black survives the ambient floor.** The floor is
   already applied at `:2283`, so the next step is the per-draw `[VehAmb]` +
   material receipt, not another ambient change.
3. **D3 - A/B the ped levers.** `pedTexResync`/`pedOpaqueContract` decide in one
   run whether the landed peds backport is off or bypassed.

## Method

Read-only lane. Pixels sampled with PIL/numpy on the full 1920x1080 PNG (region
means, percentiles, exact-colour counts, row extents). Severity is visual
impact. Line anchors were re-checked in the tree this session; where the ledger
cites an older line (e.g. `vehiclePipe.cpp:2276`, `buildingPipe.cpp:1588`) the
current file has drifted and the verified anchor is given instead.
