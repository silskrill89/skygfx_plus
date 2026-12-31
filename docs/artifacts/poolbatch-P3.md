# Pool batch P3 - `gta_sa_z1WvcWCvOa`

Lane: **P3** (read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, `gta_sa_*` captures only.
Selection: newest-first by mtime (sub-second), **3rd capture**: `i3mDJw8uX1` 02:31:21.72, `iURaAtGIxu` 02:31:20.21, **`z1WvcWCvOa` 02:31:18.42** (same order as `ls -t`).

## Image

| Field | Value |
|---|---|
| File | `gta_sa_z1WvcWCvOa.png` (1920x1080) |
| Capture time (mtime / in-frame `T`) | 2026-12-21 **02:31:18.42** / `T 02:31:16.539` |
| Build stamp (`B`) | `12-21 02:27`; running ASI: `DrawSMAA-hoist d0886dd+1` (log 02:28:08) |
| FPS / frame / code | `21 FPS`, `F 0`, `C 0x0000` |
| Scene | Dawn alley behind CJ: concrete wall left + tall wall right, palm/street lamp at the horizon, HUD hidden (no radar/clock), player back centre |
| In-game time [V] | `[WxHour] h=6:30:26 slot=2->3 w=14 tcSkyTop=(90,175,241) tcSkyBot=(193,145,100)` - bright dawn sky expected |
| Runtime config [V] (`skygfx_dbg.log` 02:28:08-02:31:22) | `pipeline=4` (GTAIV), `buildingPipe=2` (BUILDING_GTAIV, legacy), `vehiclePipe=9` (CAR_GTAIV), `colorFilter=7`, `ivMode=1`, `shadowContractEnable=1` (3/4 sites, `shadowContract.cpp:815`), `fixShadows=0`, `SSAO=0`, `smaa=1`, `normalBuf=0`, `pRasFB=2048x2048` vs `camRas=1920x1080` |

## Measurements [M] (PIL, full frame)

- Frame: mean L **30.4**, median 30.7, p95 53.3, 13.9 % <= L10, 22.5 % <= L24 - **not** an M3 whole-frame blackout.
- Exact `(2,2,2)` (the grade's black floor): **11.27 % = 233,771 px**. Dominant components (4 px blocks): **A `x0-559, y0-435`** (sky upper-left), **B `x560-859, y280-555`** (band behind the player).
- Quadrants: top-left **45.0 %** exact black, top-right **0.0 %**, bottom-left 0.1 %, bottom-right 0.0 %.
- Sky box `x0-560,y0-440`: **75.2 %** exact black; band box `x560-860,y280-560`: **57.7 %**.
- Same-altitude sky samples: left `x50-200,y120-180` = exactly `(2,2,2)`, std **0.0** (n=9000 px); right `x1150-1250,y10-60` = mean `(67,97,120)`, max `(82,112,141)`.
- Band top edge at `x=700`: `y278 (152,132,125)` -> `y280 (114,95,84)` -> `y282 (10,7,5)` -> `y284 (2,2,2)`: 4-6 px hard edge, perfectly horizontal.
- Ped torso `(860-960,450-560)`: mean **`(38.8,38.8,38.8)`**, std **0.42**, range 37-40; head `(880-940,270-330)`: mean 35.9, std 0.54; body box `(780-1040,430-700)`: mean |max-min| = **1.05**, 717 distinct colours, **no albedo structure** (no face, hair, cloth seams).
- Ped material receipts [V]: `[SkinMat] 02:31:16.348 mat=1D89DE00 tex=1C64BF40 ras=1C608300 dev=1AB931C8 d3d=1AB98C40 -> cache=1C608148`; `[PedTex] 02:31:13.166 stage0 mismatch ... mat='torso' ras=1C608148 (atomic=1DBE4FC8 mats=5)`; `[PedAmb] 02:31:13.166 in=(0.250) out=(0.202) world=(0.202) bld=(0.202) match=1`.
- Ground at the feet `x820-980,y980-1060`: mean `(30.6,30.1,28.8)`; adjacent left `(33.8,29.8,22.2)`, right `(34.4,30.4,23.8)` - no contact darkening (ped legs end ~`y1055` at `x=900`: `y1040 (31,31,31)` -> `y1060 (35,33,28)`).

## Defect table

Severity 1 = cosmetic, 5 = scene unreadable. "Class" refers to the fix ledger (`docs/reports/black-mass-consolidation.md`, `docs/artifacts/shot-batch-S*.md`, `docs/artifacts/newbatch-*.md`, `docs/MASTER-TODO.md`). Status: **FIXED-EXPECTED** = a landed fix should have removed it; **STILL-OPEN** = known class, no landed fix removes it; **NEW** = not in the ledger.

| # | Defect | Sev | Class | Status | Code chain (file:line) | Minimal fix |
|---|---|---|---|---|---|---|
| D1 | **Giant flat `(2,2,2)` mass over the sky and behind the player** - component A `x0-559,y0-435` plus band B `x560-859,y280-555`; 11.3 % of frame exact black; TL quadrant 45 % black vs TR 0 %; left sky patch exactly `(2,2,2)` std 0.0 while same-altitude right sky is `(67,97,120)`; band top edge a 4-6 px perfectly horizontal cut. In-game hour 06:30 with `skyTop=(90,175,241)` [V], so the sky should be bright dawn | 3 | M1 giant world mass (consolidation §2.1) | **STILL-OPEN** | `buildingPipe.cpp:2847` `bldLegacyReceipt` (`[BldBlack] pipe=iv` fires in this window, every line tex valid, `matCol=255`, `c4=0.202`, no anomaly) -> sky `envmap.cpp:768` `CClouds__RenderSkyPolys` with `SkyDrawStateSave/Restore` `envmap.cpp:1272`/`:1392` -> grade `main.cpp:6229` `ColourFilter_switch` -> `(2,2,2)` floor (consolidation §1.5) | No single-line fix is defensible. Decisive: add one sky receipt (actual `skyTop/skyBot` consumed + draw state) then re-shoot this corner with `buildingPipe=BUILDING_PS2` and `stencilShadows=0` (consolidation §4). The `[BldBlack]` probe already covers the IV path in this build; the missing receipt is the sky side |
| D2 | **Player ped untextured grey mannequin** - torso flat `(38.8,38.8,38.8)` std 0.42, head 35.9 std 0.54, mean saturation 1.05, no face/hair/cloth | 4 | AMB-PED / untextured ped (newbatch-1 D2; S1 #5, S2 #6, S3-D1, S4 #1, S9-D2, S10-D3) | **FIXED-EXPECTED - fix failed to take**: `pedTexResync` is enabled, `chars_PedStage0Resync` repairs the torso bind in-frame, the material texture+raster are valid and bound (`[SkinMat]`), yet the ped still renders grey | `chars.cpp:924` `chars_PedStage0Resync` (lever guard `:926`, mismatch receipt `:1075`) at the draw boundary `chars.cpp:1724`/`:1728`/`:1733`; shader hygiene `chars.cpp:1666-1698` (`[PedShader]` `:1680`); `[SkinMat]` `skinNodeHook.cpp:244` | Bind side is proven good, so probe one step downstream: log the bound PS + s0 at the ped draw, then A/B `pedOpaqueContract` / force the vanilla ped PS for one frame. If the PS is correct, the flat grey is the vertex-colour/ambient path (`[PedAmb] out=0.202`) |
| D3 | **No contact/blob shadow under the player** - ground at the feet not darker than adjacent ground (30.6 vs 31.9 / 32.9 mean L), no ellipse | 1 (low confidence) | SHADOW (S8-D5, S7-D3, S6-D7, S3-D2, S1 #9) | **STILL-OPEN** - low confidence: feet sit at the frame bottom, a blob may be clipped | `shadowContract.cpp:756-757` hook table (`CShadows::RenderStoredShadows`), `:476-483` `SP_ShadowDecal` run, `:815` install 3/4; `SP_ShadowDecal` `statecontract.cpp:214`/`:378`; `fixShadows=0` [V] | Receipt the blob draw in the ped span; if absent, check whether the ped stored-shadow decal is skipped in this area |

Counts (visible defects): **FIXED-EXPECTED 1 - STILL-OPEN 2 - NEW 0**.

## Log-only findings (same session, not separable in the still)

| # | Finding | Status | Fix |
|---|---|---|---|
| L1 | `[BUILDING] ZWRITE off/desynced on entry (rw=1 drv=1 dev=0) - forcing TRUE for cb`, repeating every ~1.5 s (02:31:11.741 / :13.748 / :21.760) | **STILL-OPEN** (state-drift family) | Re-apply through `pipeDeviceStateSet` in the hand-back block so the `applied[]` cache updates (same as newbatch-10 #5) |
| L2 | `[BUILDING] alpha/blend layer-3 drift repaired (rw fn=5 ref=2, dev fn=5)` at 02:31:15.749 | **STILL-OPEN** (repair runs after the drift) | Same single cache resync at span exit |
| L3 | `[ShadowState] bld_shadow_in ... drift=0x000400` (dev ZWRITE=0 vs drv=1) at 02:31:11.792 / :13.794 | **STILL-OPEN** - the enabling condition for M1 hypothesis (b) | Enable the shadow contract on the remaining site / force ZWRITE at the volume draw (consolidation §4) |
| L4 | `[PBR-Ambient] src world=(0.044) obj=(0.737) pAmbient=(0.184) -> (0.102)` then `final=(0.202) floor=0.202 raw=(0.000)` at 02:31:19.880 | **FIXED-EXPECTED - took** for the ambient term (floor holds), but it cannot lift D1 (consolidation: "M1 survives every ambient fix") | None new; do not change the floor before the §4 run |
| L5 | `[SpriteDepthFix] CoronaWindow_Close depth drift (dev zen=1 zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL` at 02:31:11.879 | **STILL-OPEN** (corona family; repair fires) | Depth-reject the sprite against scene depth (corona ledger anchor) |
| L6 | **Not reproduced** in this window: `[FlushDraw3L]` is fully in sync (blend/src/dst/zw/zen all `rw=drv=dev`), `[VehExit]` and `[Tree]` alpha test agree (`vtx rw=drv=dev`) | - | The blend/ZWRITE desyncs recorded in newbatch-10 #6-#8 do not reproduce at this second |

## Top 3 (ranked)

1. **D2 ped untextured** (sev 4, the player is unreadable). The bind-side fix already runs and is proven not to be the failure - add the PS + s0 receipt at the ped draw (`chars.cpp:1724-1733`) and A/B the ped PS before touching the model path.
2. **D1 black mass** (sev 3, 45 % of the top-left quadrant). The only change that can close the dominant class instead of masking it: sky receipt + the §4 A/B (`BUILDING_PS2`, then `stencilShadows=0`) at this corner.
3. **L1-L3 state drift** (log, every frame): one RW driver-cache flush at the span exit clears the class and is the never-tested enabling condition for D1 hypothesis (b).

## Class summary

- Matches a known class: **D1** (M1), **D2** (AMB-PED), **D3** (SHADOW), **L1-L3** (state drift).
- New, not previously catalogued: **none**.

## Caveats

- One still; flicker cannot be judged.
- Receipts are from the same session (`skygfx_dbg.log`, 02:28:08-02:31:22) within seconds of the in-frame `T 02:31:16.539`, not from a re-run.
- HUD is hidden in this shot, so the HUD-clock cross-check used by earlier batches is unavailable; the in-game hour comes from `[WxHour]`.
- The `(2,2,2)` mask is the grade floor; components were labelled on 4-px blocks, so bboxes are +/-4 px.
- The warm glow near `(314,374)` (peak `(63,51,39)`, brightest in the black mass) is a dim lamp/lit surface behind the wall, not counted as a defect.
- File:line anchors verified in the tree this session: `chars.cpp:924/:926/:1075/:1680/:1724/:1728/:1733`; `skinNodeHook.cpp:244`; `buildingPipe.cpp:2847`; `envmap.cpp:768/:1272/:1392`; `main.cpp:6229/:1581`; `statecontract.cpp:214/:378`; `shadowContract.cpp:476/:483/:756/:757/:815`; `pipelinecommon.cpp:353/:399/:412/:428`.
