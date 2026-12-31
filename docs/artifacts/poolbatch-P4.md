# Pool batch P4 - capture dissection

Lane: P4 (read-only except this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-21.

## Image

- Folder listing newest-first (`ls -t gta_sa_*`, 20 shown): `i3mDJw8uX1`, `iURaAtGIxu`, `z1WvcWCvOa`, **`OATArotUKf`** ...
- 4th newest, read fully: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_OATArotUKf.png`
- 1920x1080 PNG, file mtime 2026-12-21 02:31:17.
- Overlay: `B 12-21 02:27 | T 02:31:15.206 | 22 FPS | F 0 | C 0x0000` (night; ~2:31 game time).
- Scene: back alley, stone/brick walls both sides, palms over a lamp, player ped standing centre-left.

## Measurements [M] (PIL/numpy over the PNG)

| Region | Mean RGB | Std | Max | Note |
|---|---|---|---|---|
| Whole frame | 35.8 / 31.2 / 24.8 | - | - | 9.82 % exactly (2,2,2) = 203,731 px, bbox x0-1025 y12-620 |
| Upper-left mass x0-700 y100-500 | 22.6 / 20.6 / 17.8 | - | - | **56.0 % exactly (2,2,2)** |
| Inside mass x200-420 y200-330 | 2.2 / 2.1 / 2.1 | 3.0/2.4/1.8 | 58 | flat black, 66 unique colours |
| Mass right edge per row | - | - | - | x = 452 (y20) → 632 (y100) → 680 (y260) → 673 (y340); follows a silhouette, not a straight line |
| Ped torso x940-1000 y470-650 | 41.7 / 40.3 / 38.6 | 5.1/4.5/6.2 | 63 | neutral grey; ped region mean saturation 3.67 (max 35) |
| Ped legs | 38.6 / 37.1 / 34.1 | 5.7/4.9/5.9 | 77 | same flat fill, no albedo |
| Ground under ped y940-1000 | 35.1 / 32.2 / 25.7 | 3.4/2.6/3.0 | 46 | vs. ground 200 px left 35.8/31.5/23.3 - **no contact darkening** |
| Ground foreground y900-1050 | 34.3 / 30.0 / 22.6 | - | 45 | near-black pavement |
| Left stone wall | 54.8 / 53.4 / 47.3 | 7.7/7.2/6.7 | 87 | lit + textured (1333 unique) |
| Right brick wall | 40.5 / 28.5 / 18.5 | - | 61 | lit + textured |
| Sky gap x1150-1280 y30-90 | 71.2 / 113.5 / 155.3 | 3.1/1.6/2.4 | 161 | bright blue sky while the world is night-dark |

## Defects

Ledger: `docs/reports/black-mass-consolidation.md`, `docs/artifacts/shot-batch-S1..S10.md`, `docs/artifacts/newbatch-*.md`, `docs/MASTER-TODO.md`.

| ID | Location | Sev | Measured pixel evidence | Code chain (file:line) | Ledger status | Minimal fix |
|---|---|---|---|---|---|---|
| D1 | Player ped, centre x830-1030 y330-950 | **4** | Featureless neutral mannequin: torso mean (41.7,40.3,38.6) std ~5, saturation 3.7, no skin/cloth/face albedo, only shading | `src/entities/chars.cpp:924` `chars_PedStage0Resync`; receipts `:1046` `[PedWhite]`, `:1075` `[PedTex] stage0 mismatch`; material bind `:1107` `dev->SetTexture(0, ...)`; resync called only around `RxPipelineExecute` `:1724`, `:1728`, `:1733`; span hand-back `:1155` | **FIXED-EXPECTED** (failed) - W4 Peds (`pedOpaqueContract`/`pedTexResync`, `skygfx.h:833`/`:836`, defaults 1 at `main.cpp:4543`/`:4552`) landed 2026-12-20 and did not take (same as newbatch-5 #2, newbatch-4 D1, newbatch-3 D1) | Enforce the invariant at the per-material bind, not only around `RxPipelineExecute`: re-check stage-0 raster vs material diffuse right after `chars.cpp:1107` (or latch `m->texture` at the bind). Log stage-0 raster identity + TAC class once per ped; A/B `pedTexResync=0` first to prove the lever is live. |
| D2 | Upper-left black world mass x0-700 y100-500 | **4** | 56.0 % exactly (2,2,2); interior (2.2,2.1,2.1) std ~3 over 220x130; no texture detail; adjacent stone wall in the same frame reaches 87. Edge follows a smooth silhouette (452→680→673 px per row) | `[BldBlack]` receipt `src/render/buildingPipe.cpp:2893` (legacy callbacks `:2812`); shadow state `bld_shadow_in` `:4056`, `bld_shadow_out` `:4128` (formatter `:4023`, core line `:3980`) | **STILL-OPEN** - M1 giant world mass family (`black-mass-consolidation.md` §2.1; verdict (a) building PBR zero-output best fit, (b) opaque stencil volume un-excluded) | No single-line fix defensible. Re-shoot this corner with `buildingPipe=BUILDING_PS2`, then `stencilShadows=0`; read `[BldBlack]` and `[ShadowState] bld_shadow_in/out`. If PS2 removes it → fix the PBR building material path; if `stencilShadows=0` removes it → apply `SP_ShadowVolume` (`src/render/statecontract.cpp`) around the stencil span via `stateTxnBegin`. |
| D3 | Whole frame, esp. pavement/road | **3** | 9.82 % exact (2,2,2); frame mean 35.8/31.2/24.8; foreground pavement max 45; walls max 50-87; sky gap reaches (71,113,155) → not exposure-only, it is geometry/material-dependent | Night floor `src/render/pipelinecommon.cpp:175` (`kNightAmbientFloor = 0.35f`), clamp `:224`, `[PBR-Ambient]` night ceiling `:237`, `GetTimecycleAmbient` `:355`, floor lift `:409-412`; `[PedAmb]` `src/entities/chars.cpp:1513` | **STILL-OPEN** - M3 night exposure/ambient (known; `black-mass-consolidation.md` §0/§2.3; also newbatch-4 D3, newbatch-2 D4) | Log hour + timecyc slot + chosen ambient in the `[PBR-Ambient]` line (`pipelinecommon.cpp:237`), then raise the night floor one step (`:175` / `:224`) or the INI `ambientFloor` - only after the D2 discriminator, per consolidation §4. |
| D4 | Ground under the ped, x850-1040 y940-1000 | **2** | Mean (35.1,32.2,25.7) vs. (35.8,31.5,23.3) 200 px left - no darkening, no blob/contact shadow | `src/render/shadowContract.cpp:753-758` (4 CShadows sites), install mismatch path `:798`, stencil prologue `:618`; `shadowContractEnable` default 0 `src/core/main.cpp:4610` | **STILL-OPEN** - SHADOW class (newbatch-5 #4, S3 D2, S6 D7, S8 D5, S9 D8) | Test with `shadowContractEnable=1`; check the ped blob draw is not skipped in the ped callback; if a site MISMATCHes, hook the callee at entry so both static callers are covered. |

Counts: **FIXED-EXPECTED 1** (D1) · **STILL-OPEN 3** (D2, D3, D4) · **NEW 0**.

## Top 3

1. **D1 ped mannequin (sev 4, FIXED-EXPECTED).** The fix is in the build yet the ped has no albedo. Highest leverage: prove whether the lever is live (`pedTexResync=0` A/B) and enforce the stage-0 invariant at each material bind (`chars.cpp:1107`), not once per pipeline execute.
2. **D2 black world mass (sev 4, STILL-OPEN).** 56 % flat (2,2,2) next to a lit wall in the same frame. Needs the two-lever discriminator (`buildingPipe=PS2`, then `stencilShadows=0`) before any change.
3. **D3 night crush (sev 3, STILL-OPEN).** Nearly the whole world at L 25-55 with a bright blue sky; raise the floor only after D2 is discriminated.

## Not counted as defects

- Street lamp glow (max 255) produces no ground pool: ground under the lamp (40.0,37.6,31.7) vs. far area (41.7,36.4,28.3) - indistinguishable. Vanilla SA street lamps do not cast dynamic light, so this is not attributed to the mod.
- 22 FPS in the overlay is a performance reading, not a visual defect.
- No radar/health/weapon HUD in frame: likely HUD disabled for the screenshot, not counted.
