# New batch 10 - `gta_sa_8enyIFgqUa` analysis

Lane: NB10 (read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`.

- **Image**: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_8enyIFgqUa.png` (1920x1080 PNG)
- **Time**: `T 01:43:54.344` wall clock; in-game HUD clock **07:25**; timecyc hour 6:30 (slot 2, weather 14) logged at 01:40:20 in the same run
- **Build**: `B 12-21 01:36` (ASI last-write stamp in the overlay)
- **Pipeline** [V]: `PIPELINE_GTAIV(4)`, `buildingPipe=BUILDING_GTAIV(2)`, `vehiclePipe=CAR_GTAIV(9)`, `colorFilter=COLORFILTER_GTAIV(7)`, `ivMode=1` (`[PostFX] CF-SRC` / `IVGrade GATE` at 01:43:46.521), 52 FPS
- **Diag log**: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, same window

Tags: **[M]** measured on the image, **[V]** verified in the log, **[INF]** inference, **[U]** unverified.

---

## 1. Measurements [M]

- **84.29 %** of pixels are exactly `(2,2,2)` - the grade's black floor (consolidation §1.5); 85.42 % max RGB <= 4; **87.12 %** mean luminance < 7; median colour `(2,2,2)`.
- Largest connected component of exact `(2,2,2)` (4 px blocks): **83.0 % of the frame**, bbox `x 0-1919, y 0-1079` - one unbounded field, not a bounded wedge.
- Region stats: top half 96.2 % <= `(2,2,2)`; sky rows 0-400 94.9 % <= 2; tower region 57.5 % <= 2 (the building silhouette itself sits at 5-15, not flat 0); pavement strip mean `(40,38,33)` max 92; yellow car mean `(28,22,12)` max 73; HUD clock/money region max 236.
- What survives: HUD (radar, fist, clock 07:25, `$00000350`), corona sprites (3 red orbs, 2 green glows), the yellow vehicle bottom-right, the pavement, and a faint domed building silhouette with orange window strips.

## 2. Where this capture sits in the ledger

**M1 (giant world mass), pipeline-invariant branch.** The building callback running here is `BUILDING_GTAIV` (log tag `PS2Building`), so the PBR building material path is not active - the same "against (a)" observation the consolidation records for S1/B1. Not M2 (no shadow skirt attached to the car), not the night-only M3 framing (clock is 07:25), not (d) (no clip lines or stale rect like B7), not the S9/S10 postfx block grid.

Two fact-checks made while reading the ledger:

1. The consolidation's M3 evidence **`[PBR-Ambient] raw=0` is vacuous**: `raw` prints `s_tcAmbient` (`pipelinecommon.cpp:477`), a static the code deliberately never updates ("UpdateTimecycleLighting() is deliberately never called"). It is 0 in every frame, night or day.
2. The **sky state leak cited as `envmap.cpp:1265` is fixed in the tree**: `SkyDrawStateSave`/restore now brackets the env capture (`envmap.cpp:1269-1273`, "Lane G2"). The main-frame sky path is therefore the remaining suspect, not the env capture.

## 3. Defect table

| # | Defect (what the capture shows) | Class | Status | Fix (file:line + change) |
|---|---|---|---|---|
| 1 | Whole frame near-black in daylight: 84.3 % exact `(2,2,2)`, one unbounded field; building surfaces 5-15; HUD/coronas intact | M1 black-mass, dominant (consolidation §2.1) | **STILL-OPEN** | No single-line fix is defensible yet. Minimal decisive change: run the consolidation §4 discriminator (re-shoot this corner with `buildingPipe=BUILDING_PS2`, then `stencilShadows=0`) and extend the `[BldBlack]` probe (`buildingPipe.cpp:3028-3055`, PBR-only today) to the PS2/GTAIV callback at `buildingPipe.cpp:3611` so the receipt exists in this path. |
| 2 | Sky fully black at 07:25, no gradient at all (B1 kept a normal `(63,171,251)` sky above its mass; this is the most extreme M1 member measured: 84 % vs B1's 61 %) | M1 sub-case / sky draw | **NEW** (variant of the known class, not a new class) | No sky receipt exists. Add one `dbglog` of `m_CurrentColours.skyTop/skyBot` + sky draw state per frame, then A/B skip-sky per §3 (d). With the env-capture leak fixed (`envmap.cpp:1269-1273`), check the main-frame sky draw path. |
| 3 | Timecycle world ambient **0.021** while `ambientObj=0.753` and `pAmbient=0.420` in the same run | Timecycle day/night consistency (`MASTER-TODO` §2) | **STILL-OPEN** | `pipelinecommon.cpp:379`: the ZeroGuard only fires below 0.004, so a 0.018 ambient bypasses the pAmbient rescue. Change the condition to always raise to vanilla: `if(AmbientLuminance(out) < AmbientLuminance(GameAmbientThisFrame()))` - the section's own stated law ("Never hand PBR less ambient than vanilla would"). |
| 4 | Ambient floor applied yet frame still black: `[PBR-Ambient] final=(0.202) floor=0.202 raw=(0.000)` | `pbrAmbientFloor` landed fix | **FIXED-EXPECTED - failed to take**: the floor pins the ambient term but the frame is still 84 % black, exactly as the consolidation predicts ("M1 survives every ambient fix") | None new. Do not change the floor before the §4 run. |
| 5 | `[BUILDING] ZWRITE off/desynced on entry (rw=1 drv=1 dev=0)` every second | State drift - legacy pipes lost the state-shield wrappers (`MASTER-TODO` §3, 24d911a) | **STILL-OPEN** | The shield (`buildingPipe.cpp:3585-3593`) repairs only after the device is already behind. In the hand-back block (`buildingPipe.cpp:3629-3632`), read the device back and, when `dev != savedZWriteRw`, re-apply through `pipeDeviceStateSet` so the `applied[]` cache updates; flush the RW driver cache once at `stateTxnEnd` (`statecontract.cpp:457`). |
| 6 | `[FlushDraw3L] src(rw=2 drv=2 dev=5) dst(rw=2 drv=2 dev=6) zw(rw=0 drv=0 dev=1)` | State cache/device drift - the enabling condition for M1 hypothesis (b), opaque stencil volume | **STILL-OPEN** | `spriteFlushShield.cpp:746` only logs. Before `orig()` at `:762`, when any layer diverges, re-issue `RwD3D9SetRenderState` for the divergent states or call `_rwD3D9RenderStateFlushCache` (0x7FC200). |
| 7 | `[VehExit] dev(vtx=0)` while rw/drv `vtx=1` (alpha test) | Same drift family | **STILL-OPEN** | Same cache flush at the vehicle exit path (`VehExitSwitch`). |
| 8 | `[Tree] ps2 dev(vtx=0)` while rw `vtx=1` (alpha test) | Same drift family | **STILL-OPEN** | Same cache flush. |
| 9 | `[Clouds] layer drift BEFORE repair: dev(fn=7 ref=1)` vs rw `(fn=5 ref=2)` | W5-L2 cloud hygiene | **FIXED-EXPECTED - took**: the repair runs immediately after, which is the landed fix doing its job | None. |

Counts: **NEW 1** (#2, variant), **STILL-OPEN 6** (#1, #3, #5, #6, #7, #8), **FIXED-EXPECTED 2** (#4 failed to take, #9 took).

## 4. Top 3 fixes, ranked

1. **#3 ambient guard** - `pipelinecommon.cpp:379`, threshold -> compare against `GameAmbientThisFrame()`. Cheapest change, directly addresses the measured 20x ambient shortfall, and can only raise (never darken) any frame.
2. **#5-#8 state drift** - `spriteFlushShield.cpp:746` (re-apply on divergence before `orig()`) + one RW driver-cache flush at `stateTxnEnd` (`statecontract.cpp:457`). One fix clears four rows, appears in every capture, and is the never-tested enabling condition for hypothesis (b).
3. **#1/#2 discriminator** - the §4 A/B run (`BUILDING_PS2` vs `stencilShadows=0`) with the `[BldBlack]` probe extended to `buildingPipe.cpp:3611` and a sky receipt. Not a code fix, but the only change that can actually close the dominant class instead of masking it.
