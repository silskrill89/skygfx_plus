# scour-1 - screenshot dissection lane 1

Lane: subagent (read-only apart from this file). Date: 2026-12-21.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.

**Image:** `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_i3mDJw8uX1.png`
(newest of the `gta_sa_*` captures in that folder, mtime 02:31:21; HUD reads
`B 12-21 02:27 | T 02:31:19.905 | 20 FPS | F 0 | C 0x0000` - same build, night).

Method: full read + nearest-neighbour zoom crops + exact pixel probes (PIL) over
fixed rectangles. Values below are measured unless marked [INF]. Severity 1 =
cosmetic, 5 = scene unreadable. Status is against the fix ledger
(`docs/reports/black-mass-consolidation.md`, `docs/artifacts/newbatch-*.md`,
`docs/artifacts/shot-batch-S*.md`, `docs/MASTER-TODO.md`):
**FIXED-EXPECTED** = a landed fix should have removed it, **STILL-OPEN** = known
class with no landed fix, **NEW** = not in the ledger.

---

## 1. Defects

| # | Defect | Location (px) | Sev | Code chain | Ledger status | Minimal fix |
|---|---|---|---|---|---|---|
| D1 | **Player ped is an untextured mannequin.** Torso/back is a perfectly flat `(33,33,33)` (p50 33, p99 36, max 37 over 350x240) with zero albedo variation; head has no face, hair or skin - only smooth shading and a jaw/ear outline. World around it is warm brown, the ped is neutral grey. | body x650-1780, y500-1080; head x1080-1460, y20-460 | 4 | Ped stage-0 white latch / per-material bind: `chars_PedStage0Resync` (`src/entities/chars.cpp`, call sites ~`:1658`/`:1683`, per-material bind loop ~`:1527-1534` - line numbers drift per build) | **FIXED-EXPECTED** - W4 Peds backport landed 2026-12-20 but does not take (newbatch-1 D2, newbatch-4 D1, newbatch-5 #2, newbatch-2 D1 all agree) | Enforce the invariant at each material bind (re-run the resync after the bind loop or latch `m->texture`), log stage-0 raster identity once per ped; A/B `pedTexResync` / `pedOpaqueContract` (`skygfx.h:832-835`). |
| D2 | **Blown-out white specular blob on the ped's face/head.** Elliptical core `(246,246,247)` ~140x90 px with a cross flare, no fixture, no occluding geometry, sits in the middle of the featureless head. | x1290-1420, y165-250 (core 1290-1360, 200-240: mean (204,208,220)) | 2 | Ped PS specular term on an untextured head (specularity / lightmult at the ped shader upload; no roughness texture to break it up). Same material family as D1 | **NEW** (variant of AMB-PED - no ledger entry describes a specular blowout on the ped) | Clamp the ped specular and require a roughness source; A/B `specularity=0` / `lightmult` at the ped draw and log the uploaded fx params. |
| D3 | **Giant black mass over the sky, upper-left.** Region x30-300, y60-240 is `(2,2,2)` on 100 % of pixels (mean = median = p99 = (2,2,2)). Hard straight edge follows the wall top; the adjacent open sky is `(9,10,5)` (p50) - i.e. the mass is darker than the night sky and is drawn over it. Whole frame: **11.5 % exactly (2,2,2)**. | x0-430, y0-285 (left field) | 5 | M1 building PBR zero-output (consolidation §3a: `[BldBlack]`, `src/render/buildingPipe.cpp:3028-3055`; ambient floor `pipelinecommon.cpp:173,222`) or M1 alternative (b) opaque stencil volume (consolidation §3b) | **STILL-OPEN** - M1 is the dominant unresolved class (consolidation §0) | Run the consolidation §4 discrimination on this corner: baseline vs `buildingPipe=BUILDING_PS2` vs `stencilShadows=0`, and read `[BldBlack]` + `[ShadowState] bld_shadow_in/out`. Do not change the ambient floor first. |
| D4 | **Building face at the street end is pure black, with a black garage interior.** Facade rectangle is `(2,2,2)`. The garage opening is `(2,2,2)` too (mean (4.6,3.2,2.0), p99 (32,19,4)) even though a warm glint is visible inside (max (62,77,7) at ~(735,425)) - the interior light lights nothing. | facade x560-760, y230-520; opening x640-740, y400-510 | 4 | Same M1 chain as D3; interior = point-light/corona inside a black interior with no ambient | **STILL-OPEN** (M1 family). Interior sub-part has no ledger entry (NEW-adjacent, low confidence: a night interior can legitimately be dark) | Same run as D3; additionally log the atomic at the facade and the interior light's `CPointLights` entry. |
| D5 | **Pure-black object/ped silhouette on the pavement.** 8494 px with lum < 15 in bbox x700-823, y480-578, mean `(5.6,3.8,2.2)`, max 28 - essentially the black floor, no texture, no cast shadow, humanoid-ish outline standing on a lit sidewalk. Identity unconfirmed [INF]. | x700-823, y480-578 | 3 | M1 family (black mass on a small object/ped); if it is a ped, also the D1 material chain | **STILL-OPEN** (M1 family; MT-C black-car-body analogue) | Same discrimination run; log the atomic bbox + `[BldBlack]`/ped draw when this object draws. |
| D6 | **Background facade emissive visible across the ped's head/neck band.** Lit window squares/dots at y330-520, x1150-1500 are as bright as the same facade row outside the silhouette (white dash row at x1450-1520, y~345). Two candidate causes: corona/emissive sprites without depth test, or a neck gap / ped alpha hole. Medium-low confidence on which [INF]. | x1150-1500, y330-520 | 2 | (i) corona/shield: `src/render/coronaShield.cpp:146-211` (`:183` forces ZWRITE only), producer gate `src/core/main.cpp:2275-2291`; or (ii) ped alpha/neck geometry (D1 family) | **FIXED-EXPECTED (did not take)** for the corona branch - newbatch-9 D4 says the ZTEST force landed yet blobs still paint over geometry; newbatch-5 #3 still calls the class STILL-OPEN because the shield had no callers | Force `ZTEST=ENABLE`, `ZFUNC=LESS`, premultiplied `ONE/INVSRCALPHA` for sprite quads; if the dots are building geometry then they must be occluded -> log the ped draw's ZWRITE/alpha test and check for a missing neck mesh. |
| D7 | **Night exposure/ambient crush.** Whole frame mean `(33,30,25)`; foreground road `(18,16,13)`; sky gap `(9,10,5)`; only the near walls are readable. Not a polygon mass - a global level. | whole frame | 2 | M3 (near-black whole frame at night) - exposure/ambient, `[PBR-Ambient]`/`[Tonemap]` path | **STILL-OPEN** (M3, consolidation §2.3) | Log hour + selected timecycle slot at `GetTimecycleAmbient` (`pipelinecommon.cpp:133-166`) and confirm the night ambient floor actually reaches this pipe. |
| D8 | **No contact/cast shadow under the player ped or the black object** (low confidence: the ped's feet are below the frame edge, so its ground contact is not judgeable). | road x600-1900, y800-1080 | 1 | `pedShadows` / stored-shadow decal path (`CShadows::RenderStoredShadows`, `statecontract.cpp`) | **STILL-OPEN** (SHADOW family) - weak evidence | Re-shoot with the ped's feet in frame and `pedShadows=1`, then check the decal under it. |

---

## 2. Coverage checklist

- **Black masses:** D3 (sky wedge, `(2,2,2)` 100 %), D4 (facade + garage interior), D5 (object).
  11.5 % of the frame is exactly `(2,2,2)`; 14.7 % has lum < 12.
- **Alpha:** no standalone alpha defect confirmed. D6 is the only alpha candidate
  (ped neck gap vs sprite depth).
- **Lights through geometry:** D6; D2 is a light/specular blowout on the ped.
- **Shadows (incl. garage interiors):** D4 (garage interior receives no light),
  D8 (missing ped shadow, low confidence).
- **Ped textures:** D1 (flat `(33,33,33)`), D2 (specular blob).
- **Colour:** D7 (night crush). No colour-filter anomaly beyond the darkness -
  the warm wall tone is consistent across the lit geometry.

## 3. Counts

| Status | Count |
|---|---|
| FIXED-EXPECTED | **2** (D1, D6) |
| STILL-OPEN | **5** (D3, D4, D5, D7, D8) |
| NEW | **1** (D2) |
| Total | 8 |

## 4. Top 3

1. **D3 - giant black sky mass (sev 5, STILL-OPEN).** The dominant M1 class, still
   unresolved; this frame is a clean specimen (100 % `(2,2,2)`, hard edge, sky
   darker than the adjacent night sky). Run the consolidation §4 matrix
   (`BUILDING_PS2` vs `stencilShadows=0`) and read `[BldBlack]`.
2. **D1 - untextured player ped (sev 4, FIXED-EXPECTED not taking).** The landed
   W4 peds fix should have removed it. Find out first why it does not take
   (lever off vs bind path bypassed), then enforce the material-diffuse invariant
   at the per-material bind.
3. **D4 - pure-black facade with an unlit garage interior (sev 4, STILL-OPEN).**
   Same M1 chain as D3, plus an interior light that illuminates nothing; the
   facade atomic receipt from the D3 run should cover it.
