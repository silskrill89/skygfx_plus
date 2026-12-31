# New Batch NB1 - single-capture dissection

Lane: **NB1**. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, `gta_sa_*` captures only.
Selection: newest-first by mtime, **1st** capture.

## Image

| Field | Value |
|---|---|
| File | `gta_sa_WuPxTxKkij.png` (1920x1080) |
| Capture time (mtime / in-frame `T`) | 2026-12-21 **01:44:39** / `T 01:44:38.397` |
| Build stamp (`B`) | `12-21 01:36` (running ASI: `DrawSMAA-hoist d0886dd+1`) |
| FPS / frame / code | `80 FPS`, `F 0`, `C 0x0000` |
| Scene | Night/dark street beside a lit beige wall; yellow taxi parked left; CJ centre; lamp-post arm; HUD clock reads `08:09`, `$350`, radar bottom-left |
| Runtime config (this session's `skygfx_dbg.log`, 01:38:55-01:44:39) | `pipeline=4` (GTAIV), `buildingPipe=2` (BUILDING_GTAIV), `vehiclePipe=9` (CAR_GTAIV), `colorFilter=7`, `shadowContractEnable=1` (3/4 sites hooked), `fixShadows=0`, `SSAO=0`, `smaa=1`, `normalBuf=0`, `pipeChain=0`, `pRasFB=2048x2048` vs `camRas=1920x1080` |

Measured (PIL, full frame): mean L **23.2**, median L **12.0**, p95 L 91, **48.5 %** of pixels <= L10, **73.0 %** <= L24, **44.9 % exactly (2,2,2)**. Scene-only (HUD/radar masked): mean L 22.8, median 13. Sky region (760,0)-(1250,200): **99 % of pixels <= L10, median (2,2,2)**. Ped region (870,470)-(1090,1080): mean RGB **(76,74,71)** - neutral grey, zero saturation.

## Defect table

Severity 1 = cosmetic, 5 = scene unreadable. "Class" refers to the fix ledger (`docs/reports/black-mass-consolidation.md`, `docs/artifacts/shot-batch-S*.md`, `docs/MASTER-TODO.md`). Status: **FIXED-EXPECTED** = a landed fix should have removed it; **STILL-OPEN** = known class, no landed fix removes it; **NEW** = not in the ledger.

| # | Defect | Class | Status | Fix |
|---|---|---|---|---|
| D1 | **Sky and upper frame flat pure black** - sky median `(2,2,2)`, no gradient, no stars; a 24x contrast stretch exposes no hidden structure. Whole frame median L 12, 45 % exactly (2,2,2). HUD clock `08:09` while the session log shows raw world ambient `(0.034,0.021,0.003)` (night-level) at the capture second (`[PedAmb] 01:44:36 in=(0.034,0.021,0.003)`), and `[PBR-Ambient] final=(0.202..) floor=0.202 raw=(0,0,0)` | Whole-scene black / unlit + sky-scene hour mismatch (S1 #2, S2 #2/#3, black-mass M3) | **STILL-OPEN** (the ambient floor landed and works on materials - `final` is pinned to the 0.202 floor - but the sky is outside its scope; the floor cannot lift a black sky) | Reconcile the hour source: `src/render/pipelinecommon.cpp:345` `GetTimecycleAmbient()` / `:417` `GetTimecycleAmbientPBR()` - log hour + weather slot in the `[PBR-Ambient]` receipt and compare with the HUD clock; if the hour is right the timecycle slot/weather is wrong. Do not raise the floor. Also check the sky draw itself (`[CloudShield] ZFUNC guard` receipts fire every frame; `IDR_CLOUDSSKYPS` 255 is RESERVED-ONLY with no CSO in `resources/resource.h`) |
| D2 | **Player ped untextured grey mannequin** - bald head with no face/hair, body with no skin, cloth or albedo variation (shading only), mean RGB (76,74,71) | AMB-PED / untextured ped (S9-D2, S10-D3, S3-D1, S4 #1, S2 #6, S1 #5) | **FIXED-EXPECTED** - `pedTexResync` (`chars_PedStage0Resync`, `src/entities/chars.cpp:924`, white-latch rewrite) runs in this very frame and repairs stage-0 (`[PedTex] 01:44:36 stage0 mismatch ... -> mat='torso' ras=1C64F7E0`), yet the ped still renders untextured: **the resync fix does not take for the player ped** | After the `:924` repair, verify the ped PS actually samples s0: log the bound PS + s0 identity at the ped draw (`chars.cpp:1658`, `:1683` call sites), and A/B `pedTexResync` / `pedOpaqueContract`. If the bind is correct but the output is grey, the defect is PS-side, not bind-side |
| D3 | **Isolated emissive dots in the black void** - 1 green dot ~(1212,352), 2 red dots ~(1872,400) and ~(1877,450), 1-2 px, no fixture, no cone, no source geometry | Corona / light-sprite artifact (S2 #5, S1 #8, light-defects) | **STILL-OPEN** (corona shield installed and `ztest=0->1` forced in this session, dots persist) | `src/render/coronaShield.cpp:405-430` (ledger anchor): depth-reject the sprite against scene depth and confirm the source light still has visible geometry; if these are distant vehicle tail lights, no fix |
| D4 | **No contact/blob shadow under CJ** - ground under the ped is uniform, no darkening at the feet | SHADOW (S8-D5, S7-D3, S6-D7, S3-D2, S1 #9) | **STILL-OPEN** - low confidence (the ground is near-black; a blob would be hard to see). `shadowContractEnable=1` and the stencil pass is hooked, but no ped blob is visible | Verify the blob draw in the ped span (`pedShadows`); the shadow contract does not draw blobs itself - check whether the ped shadow pass is skipped in this area |

Counts (visible defects): **FIXED-EXPECTED 1 - STILL-OPEN 3 - NEW 0**.

## Log-only findings (not visible in the still, same session)

| # | Finding | Status | Fix |
|---|---|---|---|
| L1 | **Eleven PS resources fail to load in the deployed ASI**: `makePS` FindResource FAILED for 121 `IDR_SMAAPS`, 125/126/128 SMAA edge PS, 130 SSAO vertex depth, 141 crossmix, 145 pipechain input, 165 modern colour filter, **200 `IDR_VEHICLEPAINT_GTAIV`**, **206 `IDR_CARPAINT_REFL`**, 269 tonemap LUT - while `smaa=1` and `vehiclePipe=9` (CAR_GTAIV) are active | **STILL-OPEN** (known L66 "deployed ASI is stale vs the working tree" class) | Redeploy a fresh build and assert every ID referenced by `CreateShaders` is in `resources/resource.h`/`resource.rc`; drop references to reserved-only IDs (269/255) |
| L2 | **Shadow contract 3/4** - `0x0053E0C3` MISMATCH (target `5F21DD00`, expected `00708300` = `CShadows::RenderStaticShadows A`) - intercept skipped | **STILL-OPEN** | Update the expected pattern for that site or verify another module owns it before hooking |
| L3 | **Device-vs-cache state desync at draws in this frame**: `[FlushDraw3L] src(rw=2 drv=2 dev=5) dst(rw=2 drv=2 dev=6)` and `zw(rw=0 drv=0 dev=1)`; `[BUILDING] alpha/blend layer-3 drift repaired ... dev d3d=7` | **STILL-OPEN** (blend/ZWRITE desync class, B1 `[FlushDraw3L]`) | Restore device state from the saved pair at the draw exit (`statecontract` / `pipeDeviceStateSet`) instead of repairing after the fact |
| L4 | `[WVP] driver projection desync (stale near window - repaired): driver far=10.00 vs camera far=1080.686` | **STILL-OPEN** (hypothesis (d) depth-range garbage) | Find the writer that leaves the 10.0 near window in the driver projection (reflection-camera sample path); the repair masks it but the source stays |

## Top 3 fixes (ranked)

1. **D1 sky/frame blackness at a daylight hour.** Sev 5, dominates the frame. Reconcile the timecycle hour/weather against the HUD clock using the `[PBR-Ambient]` receipt (`pipelinecommon.cpp:345` / `:417`), then check the sky draw. The 0.202 floor is already doing its job on materials - the sky is the remaining hole.
2. **D2 ped untextured.** Sev 4, the player is unreadable. The stage-0 resync repairs the bind in-frame and the ped is still grey - move the probe one step downstream (bound PS + s0 at the ped draw, `chars.cpp:1658`/`:1683`) before touching the model path.
3. **L1 missing embedded shaders / stale deployment.** Cheap and broad: SMAA is enabled with its PS missing, and the GTAIV car-paint PS is missing while that pipe is active. Redeploy and verify the resource map, then re-shoot to see whether D3/D4-class symptoms change.

D3/D4 are sev 1-2 and stay below these.

## Class summary

- Matches a known class: **D1** (whole-scene black / hour mismatch, black-mass M3), **D2** (AMB-PED), **D3** (corona), **D4** (SHADOW).
- New, not previously catalogued: **none**.
- This frame's pipeline is GTAIV (`buildingPipe=2`, `vehiclePipe=9`), so no `[BldBlack]` receipts exist (0 in the log) - consistent with black-mass-consolidation §1.1, and M1/darkness appears here in a non-PBR pipe, as it did in S1.

## Caveats

- One still; flicker cannot be judged. The five newest captures in the same burst (14 s apart) swing mean L 23 -> 57 -> 43, so the darkness/lit state is frame-varying (black-mask class), not a stable night look.
- Correlated with the exact session log (01:38:55-01:44:39) via the in-frame stamp and the capture second; the receipts above are from that log, not from a re-run.
- File:line anchors verified in the tree this session: `chars.cpp:924`, `:1658`, `:1683`; `pipelinecommon.cpp:193`, `:345`, `:417`; `resources/resource.h` IDs. `coronaShield.cpp:405-430` is a ledger anchor, not re-verified here.
