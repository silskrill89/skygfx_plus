# poolbatch-P2 - capture dissection

**Image:** `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_iURaAtGIxu.png`
(2nd newest `gta_sa_*` in `2026-12`, mtime 2026-12-21 02:31:20; newest is `gta_sa_i3mDJw8uX1.png`)
**Frame:** 1920x1080 PNG. Debug strip: `B 12-21 02:27 | T 02:31:18.499 | 15 FPS | F 0 | C 0x0000`
(no in-game clock is drawn in this frame - the strip's `02:27` is a build/date stamp, not the game hour).

**Ledger sources used:** `docs/artifacts/newbatch-3..10.md`, `docs/artifacts/shot-batch-S1..S10.md`,
`docs/reports/black-mass-consolidation.md`, `docs/MASTER-TODO.md`.

## Measurements (PIL, whole image)

| Region | mean RGB | lum p50 / p90 / p99 | std | exact (2,2,2) |
|---|---|---|---|---|
| whole frame | 35.9, 31.1, 25.1 | 31.3 / 45.7 / 105.7 | 18.1 | **11.58 %** (240,178 px) |
| upper-left quadrant (0-960, 16-540) | - | - | - | **46.1 %** |
| upper-right quadrant (960-1920, 16-540) | - | - | - | **0.0 %** |
| ped head (950-1120, 280-430) | 36.9, 36.8, 36.7 | 37 / 38 / 39 | **1.00** | 0 % |
| ped torso (750-1300, 650-950) | 35.5, 35.3, 35.0 | 35 / 37 / 43 | **2.93** | 0 % |
| ped arm (620-750, 830-1000) | 34.6, 33.9, 32.3 | 33 / 35 / 50 | 4.16 | 0 % |
| wall stone, textured reference (60-420, 470-600) | 55.1, 52.0, 45.0 | 50.7 / 60 / 68.3 | **7.81** | 0 % |
| ground left of ped (250-650, 900-1060) | 34.1, 30.5, 25.2 | 30 / 33 / 35 | 2.23 | 0 % |
| ground right of ped (1400-1850, 900-1060) | 32.7, 24.6, 18.0 | 24 / 32 / 37 | 3.67 | 0 % |
| sky top-right (1360-1420, y0) | 117, 157, 186 | - | - | 0 % |

Exact-black mass geometry (rows, longest contiguous run): y60-260 `x0..478`; y300-380 `x496..853`;
y420 `x542..721`; y540 only 45 px. Bbox of all exact-black: x0-1551, y16-563 - it follows building /
alley silhouettes, not a straight wedge.

## Defects

### D1 - Player ped renders as a featureless flat silhouette (no albedo at all)

- **Location:** centre frame, head (950-1120, 280-430) and torso (750-1300, 650-950).
- **Severity: 4** - the player character, the closest and largest object in frame, is unreadable.
- **Measured evidence:** head std **1.00**, 92.4 % of head pixels within +-2 of the median, only
  **14 distinct luminance values** over a 170x150 px region; torso std **2.93**, p99 43 (35 distinct
  values). Every surface is flatter than the far wall stone (std 7.81) even though the ped is
  5-10x closer and should carry the most texel detail. No face, cloth or skin variation exists;
  colour is neutral grey (36.9, 36.8, 36.7) consistent with `gpWhiteTexture` x low ambient.
- **Code chain:**
  - `src/entities/chars.cpp:924` `chars_PedStage0Resync` (entry), `:926` lever guard
    (`config->pedTexResync`), `:1075` `[PedTex] stage0 mismatch cache=... dev=... -> mat='...'` receipt
  - `src/entities/chars.cpp:1724`, `:1728`, `:1733` - resync runs before each `RxPipelineExecute`
    (dual-pass legs), i.e. per execute, **not** after the per-material bind loop inside it
  - `src/entities/chars.cpp:1215` `s_contractOn = config->pedOpaqueContract != 0`; `:1204` gating
  - `src/skygfx.h:833` `pedOpaqueContract`, `:836` `pedTexResync`
  - `src/core/main.cpp:4543`, `:4552` - both default **1**; persisted at `:5530`, `:5533`
- **Status: FIXED-EXPECTED (fix did not take).** The W4 Peds backport (`pedOpaqueContract` /
  `pedTexResync`, DONE 2026-12-20) is enabled by default and this frame still shows zero albedo.
  Note `newbatch-3` recorded the same class as STILL-OPEN before W4; the latest entry
  (`newbatch-5` D2) already re-classified it as FIXED-EXPECTED-failed, which this frame confirms.
- **Minimal fix:** enforce the invariant at each material bind instead of once per atomic - re-run
  `chars_PedStage0Resync(atomic)` after the per-material bind loop (the span that ends at
  `chars.cpp:1728`), or latch `m->texture` at the bind itself. A/B `pedTexResync=0` first to confirm
  the lever is actually reaching the ped pipe in this session.

### D2 - Large exact-black mass over the upper-left (buildings + alley void)

- **Location:** x0-1551, y16-563; upper-left quadrant (0-960, 16-540).
- **Severity: 3** - a third of the frame's upper half is pure black while the right half of the sky is lit.
- **Measured evidence:** **240,178 px = 11.58 %** of the frame is exactly `(2,2,2)`; **46.1 %** of
  the upper-left quadrant vs **0.0 %** of the upper-right. Edges follow geometry silhouettes
  (run width 402->459 px from y60 to y260, then a separate mass `x496..853` at y300-380), which
  rules out a screen-aligned wedge and points at unlit faces / the alley interior.
- **Code chain:**
  - `src/render/pipelinecommon.cpp:355` `GetTimecycleAmbient`, `:438` `GetTimecycleAmbientPBR`
  - `src/render/pipelinecommon.cpp:175` `kNightAmbientFloor = 0.35f`, `:224` clamp, `:237` `[PBR-Ambient] night ceiling` log
  - `src/render/buildingPipe.cpp:666` `bldUploadAmbient`; legacy callback uploads at `:1753` (PS2/GTAIV), `:2083` (Xbox), `:2261` (sphere)
  - `src/render/buildingPipe.cpp:2847` `bldLegacyReceipt` `[BldBlack]` (now covers the legacy callbacks, called at `:1837`, `:2137`, `:2278`), fields logged at `:2893`
- **Status: STILL-OPEN** (M1 black-mass family; consolidation §2.1 verdict still (a) ambient vs (b) opaque stencil volume).
- **Minimal fix:** no single-line fix is defensible yet. Run the consolidation §4 discriminator on this
  corner: re-shoot with `stencilShadows=0`, then `buildingPipe=BUILDING_PS2`, and read the now-existing
  legacy `[BldBlack]` line (`buildingPipe.cpp:1837`). If the stencil volume owns it, route the shadow
  span through `SP_ShadowVolume` (`src/render/statecontract.cpp:251`, wired via `src/render/shadows.cpp:407`)
  inside a `stateTxnBegin` span.

### D3 - Dark world under a bright sky (unlit ground / walls)

- **Location:** near ground (250-650, 900-1060) and (1400-1850, 900-1060), walls at 24-50 lum.
- **Severity: 2** - low contrast but the scene is still readable; confidence medium-low (a night/dusk
  scene would legitimately look like this - there is no in-game clock in this frame to prove a mismatch).
- **Measured evidence:** ground mean lum 30 (std 2.23, p99 35) and 24 (std 3.67, p99 37) while the sky
  directly above reads 92-120 and 15.99 % of the frame is below lum 16. The lit stone wall reaches 50.7
  median - the ground gets roughly half that with no texture contrast.
- **Code chain:** `src/render/pipelinecommon.cpp:355` `GetTimecycleAmbient` (hour/slot selected here),
  `:412` `LiftAmbientToFloor(config->ambientFloor)`, `src/core/main.cpp:4524` `ambientFloor` default 0.10.
- **Status: STILL-OPEN** (M3 night-crush / timecycle class).
- **Minimal fix:** log the CClock hour + chosen timecycle slot + final ambient in one line inside
  `GetTimecycleAmbient` (`pipelinecommon.cpp:355`) so this frame can be attributed before any floor is
  raised. Do not touch `kNightAmbientFloor` until the D2 discriminator has run (consolidation §4).

## Not scored (observations)

- **Ped apparent size / camera:** longest neutral run across the torso is 710-751 px at y700-900
  (~39 % of screen width); model spans roughly y250-1080. Most likely the vanilla wall-collision
  camera push in a narrow alley, so not counted as a NEW defect. To settle it, log camera distance/FOV
  in the ped callback and compare with a vanilla frame.
- **15 FPS** in the debug strip - performance, not a visual defect; outside this lane.
- No contact/blob shadow can be measured under the ped: the feet are off-screen at y1080, so any
  claim about the ped shadow would be unproven.

## Counts

| Status | Count |
|---|---|
| FIXED-EXPECTED (did not take) | 1 (D1) |
| STILL-OPEN | 2 (D2, D3) |
| NEW | 0 |

## Top 3

1. **D1 (sev 4)** - ped has zero albedo (head std 1.00, 14 distinct luminance values). Fix at the
   per-material bind, not per atomic; A/B `pedTexResync` first.
2. **D2 (sev 3)** - 11.58 % exact-black mass, 46.1 % of the upper-left quadrant, silhouette-following.
   Run the §4 discriminator and read the legacy `[BldBlack]` receipt that now exists.
3. **D3 (sev 2)** - ground at half the wall luminance under a 100+ sky. Log hour/slot before raising
   any floor.
