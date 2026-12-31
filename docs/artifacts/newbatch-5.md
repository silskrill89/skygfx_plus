# Newbatch-5 — single-capture dissection

Lane: **NB5**. Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-21.
Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, `gta_sa_*` only, newest-first.
Selection: **5th newest**.

## Image

| Field | Value |
|---|---|
| File | `gta_sa_QEvl3fiEKk.png` (1920x1080) |
| mtime | 2026-12-21 **01:44:25** |
| In-frame stamp | `B 12-21 01:36 \| T 01:44:24.853 \| 134 FPS \| F 0 \| C 0x0000` |
| HUD | present: clock `07:55`, money `$350`, fist icon, health bar, radar (map content black, icons only), `CJ` label |
| Scene | Morning street corner. Sandstone building lit and textured on the left, yellow taxi with driver, player ped centre, tall dark tower / skyline on the right |

Measured (Pillow): mean L **34.8**, median **20.7**, p95 101; 29.9 % of pixels ≤ L10, 56.6 % ≤ L24.
**575 268 px (27.7 % of frame) are exactly (2,2,2)**; the right-upper quadrant (x1200-1800, y200-400) is 90 % exact (2,2,2).
Sky above the mass edge is normal blue (55,112,161). Mass top edge is a straight diagonal: (1444,40) → (1812,60) → (1913,80); bottom edge ≈ y575-622 at x1200-1800.

## Defect table

Classes/status against the fix ledger: `docs/reports/black-mass-consolidation.md`, `docs/artifacts/shot-batch-S1..S10.md`, `docs/MASTER-TODO.md`.

| # | Defect | Class | Status | Fix |
|---|---|---|---|---|
| 1 | Giant black world mass over the right half: flat (2,2,2), hard straight diagonal top edge over normal blue sky, covers tower/buildings and the horizon band; left building in the same frame is lit | M1 giant world wedge (black-mass consolidation §2.1; same as B1/B6/B10) | **STILL-OPEN** | No landed fix exists; the consolidation verdict is still (a) vs (b). Run §4 discriminator: same camera with `buildingPipe=BUILDING_PS2` then `stencilShadows=0`, read `[BldBlack]` (`buildingPipe.cpp:3028-3055`) and `[ShadowState]`. If (a): add white-texture/ambient fallback at the `[BldBlack]` site (`buildingPipe.cpp:2430-2444`) and restore saved ZWRITE at `buildingPipe.cpp:1588` (open item). If (b): apply `SP_ShadowVolume` (`statecontract.cpp:250-289`, currently no caller) via `stateTxnBegin`. |
| 2 | Player ped is a featureless pale mannequin (torso mean RGB 115/110/104, no skin/cloth albedo); taxi driver's head is the same white blob | Ped stage-0 material bind / AMB-PED (S1 #5, S3 D1, S4 #1, S5 #1, S9 D2, S10 D3) | **FIXED-EXPECTED** — the W4 Peds backport (`pedOpaqueContract`, `pedTexResync`, DONE 2026-12-20, green build) should have covered this; it did not take (or its levers are off in this run) | `chars.cpp:1165` `chars_PedStage0Resync`: when stage 0 holds `gpWhiteTexture` but the atomic material has a real diffuse, re-bind the material texture (same park/set idiom as the vehicle fallback `vehiclePipe.cpp:1254-1285`); log stage-0 raster identity + TAC class once per ped. A/B `pedTexResync` / `pedOpaqueContract` (`skygfx.h:832-835`) before anything else. |
| 3 | Stray emissive dots floating in the black void with no source geometry: red at ≈(1300,395) (peak 177), green cluster at ≈(1800-1860, 400-450) (peak 182) | Corona / light-sprite artifact (S1 #8, S2 #5, S5 #3, S6 D3; light-defects class) | **STILL-OPEN** | `coronaShield.cpp:146-211` exists but has **no callers** (module landed 2026-12-20 unwired) — wire it into the sprite path; `:183` forces only ZWRITE, add `ZTEST=ENABLE`, `ZFUNC=LESS`; use premultiplied ONE/INVSRCALPHA for sprite quads. |
| 4 | No contact/blob shadow under the ped or the taxi; ground uniformly dark with no contact darkening | SHADOW class (S3 D2, S6 D7, S8 D5, S9 D8) | **STILL-OPEN** | Test with `shadowContractEnable=1`; check ped blob draw is not skipped in the ped callback; CShadows hooks `shadowContract.cpp:313-316`. |
| 5 | Radar content is black (34,330 px of pure black inside the ring), only the arrow, green house icon and `CJ` label draw | Radar/minimap corruption (S9 D6, S10 D6) | **STILL-OPEN** | Log the radar raster + TAC class; ensure the HUD is drawn after the colour filter (`ColourFilter_switch`, hook `0x704D1E`); if the TAC rejects the radar diffuse, fix `texalpha` classification. |
| 6 | Ground/road nearly black (foreground mean L≈31, right road mean ≈20, max 38) under a bright morning sky | Whole-scene darkness / ambient (S1 #2, S2 #2, S5 #2/#4, S10 D2) | **STILL-OPEN** | Log hour+weather into `[PBR-Ambient]` (`GetTimecycleAmbientPBR`, `pipelinecommon.cpp:358-374`); do **not** raise the ambient floor before the mass discriminator (#1) runs (consolidation §4). |

NEW defects: **0** — every defect in this frame matches a class already in the ledger.

## Top 3 fixes (ranked)

1. **Black world mass (#1)** — 27.7 % of the frame at exactly (2,2,2), the dominant class in the corpus, and still undecided between building-PBR zero-output (a) and opaque stencil volume (b). One run at this corner with `BUILDING_PS2` / `stencilShadows=0` A/B plus `[BldBlack]`/`[ShadowState]` receipts converts it into a code fix.
2. **Ped stage-0 texture (#2)** — the player is unreadable and this is FIXED-EXPECTED: W4 Peds landed 2026-12-20 yet the white mannequin persists. First find out why the landed fix did not take (lever off vs bind path bypassed), then add the material-diffuse re-bind in `chars_PedStage0Resync`.
3. **Corona depth/blend (#3)** — cheap and contained: wire the already-landed `coronaShield` (no callers today) and force ZTEST LESS + premultiplied blend; removes the floating red/green dots in this and the S1/S2/S5/S6 captures.

Runner-up: radar black content (#5) — same "texture not bound / filter order" family as the ped, one log line settles it.
