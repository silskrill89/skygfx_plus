# Pool batch P8 - `gta_sa_jtBMH6eApJ` analysis

Lane: P8 (read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`.

- **Image**: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_jtBMH6eApJ.jpg` (1920x1080 JPEG, 167,690 B, mtime 12-21 02:31) - 8th newest `gta_sa_*` capture in the folder by mtime.
- **Time**: overlay `B 12-21 02:27` (build stamp = ASI last-write), `T 02:31:10.223` wall clock; in-game time **06:30 dawn** (`[WxHour] h=6:30:00 slot=2->3 w=14 blend=0.00`, log 02:31:10.251).
- **Pipeline** [V]: `PIPELINE_GTAIV(4)`, `buildingPipe=BUILDING_GTAIV(2)` (log tag `PS2Building`, `[BldBlack] pipe=iv`), `vehiclePipe=CAR_GTAIV(9)` -> PS2 vehicle callback (`vehiclePipe.cpp:5175-5177`), `colorFilter=COLORFILTER_GTAIV(7)`; SSAO=0, SMAA=1, normalBuf=0, **17 FPS** (`[PostFX-REPORT] frame=12194`, 02:31:10.810).
- **Diag log**: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, window 02:30:40-02:31:22; capture at frame ~12180.
- **INI**: `pbrAmbientFloor = 0.202000`, `ambientFloor = 0.102000`.

Tags: **[M]** measured on the image, **[V]** verified in the log, **[INF]** inference, **[U]** unverified.

---

## 1. Measurements [M]

- Frame mean lum **49.2**, median **35.7**, p10 22.0, p25 27.7, p75 56.0, p90 108.7. No flat black mass: the mode colour `(38,34,25)` covers only **0.76 %** of the frame; 0.9 % of pixels < 8 lum, 2.7 % < 16, **37.7 % < 32**.
- This is NOT the NB10 near-black case (there: 84 % exact `(2,2,2)`). Same class, much milder member. The frame reads as "everything in shade at a fraction of the sky".
- Region means (RGB, lum): sky band y0-240 `(145,103,86)` **111.5**; house right wall `(41,33,24)` **32.6**; left fence wall `(38,29,20)` **29.2**; road lit pool **82.2**; road unlit left **36.9**; police car body **median 11.3**, p90 55.7, p99 147.7, max 254; dumpster mean **19.9**.
- **Ground-to-sky ratio** on the biggest surfaces: house/sky = 0.29, left wall/sky = 0.26, car/sky = 0.10.
- Sky rows oscillate non-monotonically (R: 136 at y40 -> 163 at y70 -> 112 at y110 -> 116 at y140 -> 95 at y180 -> 108 at y240): hard-edged horizontal cloud bands, not a smooth gradient.
- Headlight lamps: **left** mean 17.5 / max 142, **right** mean 51.8 / max 253.
- Two identical V-shaped marks on the road: bbox `x551-571 y595-605` (ring lum 50.6, dark median 32.2) and `x979-1006 y670-696` (ring 67.8, dark median 44.7); contrast 28-44 lum below the local ring; template NCC **0.874** at scale 1.0 and **exactly two** instances above 0.75 in the road area (no tiling lattice).
- Overlay watermark: `F 0 | C 0x0000`.

## 2. Where this capture sits in the ledger

Pipeline is the **GTAIV branch**: the building callback is the legacy `BUILDING_GTAIV` (log tag `PS2Building`), so the PBR building material path is not active - same "against (a)" position as S1/B1/NB10. The vehicle callback falls through to the PS2 vehicle pipe (`vehiclePipe.cpp:5175-5177`). PostFX is the GTAIV colour filter.

The ambient numbers in this window [V]:

- `[PBR-Ambient] src world=(0.048) obj=(0.737) lightsMult=1.00 interior=0 pAmbient=(0.306) -> (0.102)`
- `[PBR-Ambient] final=(0.202) floor=0.202 raw=(0.000)`
- `[WxHour] tcAmb=(0.048) tcSkyTop=(90,175,241) tcSkyBot=(193,145,100)` -> `SkyLuminance()` ~= 0.62, far above `kNightSkyEnd = 0.45`
- `[BldBlack] pipe=iv ... c4=(0.2020) rawAmb=(0.2020) tcAmb=(0.041) floored=0 zw(rw=1 dev=1) blend(dev=0 src=5 dst=6)`

So: the timecycle world ambient is 0.048, the chain yields 0.102, the opt-in PBR floor lifts it to **0.202**, and the game's own object ambient `pAmbient` for the same frame is **0.306**. The shader receives 66 % of what vanilla RW would apply. `floored=0` in the `[BldBlack]` line is not "no floor" - it is `bldAmbientBelowFloor(0.202)==false` (`buildingPipe.cpp:2855`), i.e. the value already sits exactly on the floor.

Two ledger fact-checks:

1. **NB10 #3's ZeroGuard fix has landed** (`pipelinecommon.cpp:399`, relative 0.1 trigger). It does not fire here: 0.041 > 0.1 x 0.306. The remaining shortfall is in a different stage - the **VanillaGuard is night-gated** (`pipelinecommon.cpp:266`: `if(SkyLuminance() >= kNightSkyEnd) return;`), so at dawn nothing enforces the section's own law ("Never hand PBR less ambient than vanilla would").
2. NB10 #7 (`VehExit` vtx) and #8 (`Tree` ps2 vtx) are **not reproduced** in this window: `[VehExit] VehExitSwitch | rw(vtx=1) | drv(vtx=1) | dev(vtx=1)` (02:31:10.275), `[Tree] ps2 ... rw(vtx=0) drv(vtx=0) dev(vtx=0)` (02:31:09.761). No `[Clouds]` lines exist in this log at all.

## 3. Defect table

| # | Defect (what the capture shows) | Location | Sev | Evidence | Code chain | Status | Minimal fix |
|---|---|---|---|---|---|---|---|
| 1 | Whole shaded world at a quarter to a third of sky brightness; car half-black | whole frame, worst car body / house wall | 4 | [M] p50 35.7, 37.7 % < 32; car median 11.3; house 32.6 vs sky 111.5 | `pipelinecommon.cpp:370-372` (x0.85, no Rockstar counterpart) -> `:399` ZeroGuard -> `:418` VanillaGuard -> `:471` PBR floor; consumed at `buildingPipe.cpp:705` (`buildingAmbient = GetTimecycleAmbientPBR()`) | **STILL-OPEN** (M1 family; milder than NB10) | None alone - see #2; the class needs the discriminator run (BUILDING_PS2 vs stencilShadows=0) per NB10 §4 |
| 2 | PBR ambient **0.202 < game pAmbient 0.306** (-34 %) at dawn because the VanillaGuard is night-only | ambient chain | 3 | [V] `pAmbient=(0.306)` vs `final=(0.202)`; skyL~0.62 > 0.45 | `pipelinecommon.cpp:264-267` (gate), `:418`/`:469` (callers); `GameAmbientThisFrame()` already exists at `:291` for exactly this purpose | **STILL-OPEN** (line-level successor of NB10 #3; ZeroGuard fixed, guard scope not) | In `RaiseAmbientToVanillaAtNight` drop the `SkyLuminance() >= kNightSkyEnd` early-out and max against `GameAmbientThisFrame()` instead of `CTimeCycle_GetAmbient*` - raise-only, so no frame can darken |
| 3 | Ambient is **100 % floor**: `raw=0.000`, `floor=0.202` | ambient chain | 2 | [V] `final=(0.202) floor=0.202 raw=(0.000)`; without the floor the chain gives 0.102 | `pipelinecommon.cpp:466-472`; INI `pbrAmbientFloor=0.202` | **FIXED-EXPECTED - took** (and is now the only light source; not sufficient, see #1) | None new. Do not change the floor before #2 |
| 4 | Z-write / state drift between device and caches | building + shadow + flush passes | 3 | [V] `[ShadowState] bld_shadow_in z(write=0)` vs `drv(write=1)` `drift=0x100400` (02:31:05.726) and `0x000400` (02:31:09.761); `[BUILDING] ZWRITE off/desynced on entry (rw=1 drv=1 dev=0)` (02:31:11.741); `[VEHICLE] ZWRITE ... (rw=1 cache=1 dev=0)` (02:31:10.276); `[FlushDraw3L] src(rw=2 drv=2 dev=7) dst(2/2/2) zw(0/0/1) zen(0/0/1)` (02:31:06.071) | `buildingPipe.cpp:4071` shield, handback `:4110+`; `vehiclePipe.cpp:5091-5108` / `:5180-5201`; `spriteFlushShield.cpp:746,762`; `statecontract.cpp:457` | **STILL-OPEN** (same family as NB10 #5/#6) | Re-apply divergent states through `pipeDeviceStateSet` before `orig()` and flush the RW driver cache once at `stateTxnEnd` |
| 5 | Leaks are repaired after the fact (shield works) | corona/point-light window, building/vehicle handback | 2 | [V] `[SpriteDepthFix] CoronaWindow_Close depth drift (dev zen=1 zfunc=8) - enforcing ...` (02:31:09.847); `[FlushShieldReapply] state=src layer=dev 5->2 / dst 6->2 / zw 1->0 / zen 1->0` (02:31:10.655) | `coronaShield.cpp:337-353`, `:1156-1163`; `vehiclePipe.cpp:5189-5191` | **FIXED-EXPECTED - took** (repairs run; the leak that required them is #4) | None |
| 6 | Two identical dark V marks on the road, unattributed | road at `(551-571, 595-605)` and `(979-1006, 670-696)` | 2 | [M] NCC 0.874, exactly 2 instances; contrast 28-44 below ring; dark median 32.2/44.7 vs ring 50.6/67.8 | [U]. Candidates: corona/point-light sprite (`coronaShield.cpp:1224-1227` - the file's own "BLACK QUAD" symptom note), stored shadow decal (`vehiclePipe.cpp:5196-5197`), road texture content | **NEW** (unattributed) | Re-shoot the corner with coronas off, then with stencilShadows=0; whichever removes them gets the per-atomic receipt (texture + blend at that draw) |
| 7 | Headlight lamp asymmetry: left lamp 3x dimmer, never saturates | police car front | 1 | [M] left mean 17.5 / max 142; right mean 51.8 / max 253 | `vehiclePipe.cpp:5175-5177` (PS2 vehicle cb) + `coronaShield.cpp:1156-1163` (point-light additive block) | **NEW** (unverified - may be lamp angle, not rendering) | Log both headlight atoms' world pos/texture/blend in the point-light window once; only then decide |
| 8 | Frame watermark fields are stubs | overlay top-left | 1 | [M] `F 0 | C 0x0000` on every capture | `debugmenu_ui.cpp:6008-6009` (`DebugFrameId`/`DebugFrameCode` return 0) | **NEW** | Return `RWSRCGLOBAL(renderFrame)` for F and a per-frame code, or drop the two fields from `:5567` |

Performance note (not a visual defect): 17 FPS at 1920x1080 in the GTAIV branch - the log shows SMAA on, SSAO off; the `[BldBlack]`/`[BldIblSamp]`/`[BldDedup]`/`PS2Building` probe lines alone run 88758 `[BldBlack]` lines this session, i.e. the receipt logging is itself a measurable per-frame cost.

## 4. Counts

**NEW 3** (#6, #7, #8) - **STILL-OPEN 3** (#1, #2, #4) - **FIXED-EXPECTED 2** (#3 took, #5 took).

Not reproduced from NB10: #7 VehExit vtx, #8 Tree vtx, #9 Clouds (no `[Clouds]` lines in this log).

## 5. Top 3, ranked

1. **#2 ambient guard scope** - `pipelinecommon.cpp:266`: night-only gate -> max against `GameAmbientThisFrame()`. One line, raise-only, and it is the only item with a hard numeric proof of a law violation (0.202 vs 0.306) in this capture.
2. **#4 state drift** - one cache flush at `stateTxnEnd` plus re-apply on divergence covers the building, shadow, vehicle and flush witnesses at once.
3. **#6 V marks discriminator** - cheap A/B (coronas off / shadows off) turns an unattributed dark artifact into either a corona-blend bug (already documented at `coronaShield.cpp:1224-1227`) or texture content.
