# Pool batch P10 - `gta_sa_KLFUcWr9u3` analysis

Lane: P10 (read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Fix-type tag: **diagnosis-only** (no code changed). Timing: end 2026-12-21 02:40 UTC, duration ~6 min.

- **Image**: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\gta_sa_KLFUcWr9u3.png` (1920x1080 PNG, RGBA; file mtime 2026-12-21 02:31:08)
- **Selection**: 978 `gta_sa_*` captures in that folder, sorted newest-first by mtime; this is the **10th newest**.
- **Overlay** [U, read at full size]: `B 12-21 02:27 | T 32:31:07.364 | 22 FPS | F 0 | C 0x0000` - `B` is the ASI build stamp, `T` the session timer, and **22 FPS** is the only in-image performance number.
- **Pipeline** [V]: `pipeline=4 buildingPipe=2 vehiclePipe=9 colorFilter=7` (`pipelineOverride=-1 colorFilterEnable=1`), i.e. `PIPELINE_GTAIV(4)` / `BUILDING_GTAIV(2)` / `CAR_GTAIV(9)` / `COLORFILTER_GTAIV(7)`; build `DrawSMAA-hoist d0886dd+1`.
- **Diag log**: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (same window: log runs 02:28:08 -> 02:31:22, capture at 02:31:08; launch at line 12, `[PostFX-REPORT] frame=12423 filter=7 pipeline=4 pRasFB=2048x2048 camRas=1920x1080 SSAO=0 smaa=1 normalBuf=0`). [INF] the log is the same process because the frame counter is continuous to the capture second; no log line names the file.
- **Scene**: night/dusk street. Warm-textured wall left, street lamp centre with a lit pool on the road, a sedan silhouette right of centre, blue-to-orange sky in a wedge on the left, everything else near-black. No HUD.

Tags: **[M]** measured on the image, **[V]** verified in the log, **[INF]** inference, **[U]** unverified.

---

## 1. Measurements [M]

- Frame mean `(28.8, 27.5, 24.5)`, median `(29, 27, 21)`.
- **38.52 %** of pixels are exactly `(2,2,2)` (the grade's black floor); 39.05 % max RGB <= 4; **40.03 %** mean luminance < 7.
- Upper-right field `x 480-1920, y 0-620`: **88.04 %** exact `(2,2,2)`; top colours `(2,2,2)` x785992, `(4,2,2)` x8984, `(5,2,2)` x4064. It is one flat field, not a shaded surface.
- **Sky wedge** `x 0-470, y 0-340`: 7122 unique colours, smooth gradient (69-140 unique colours per row -> no banding). Samples: `(100,5)=(54,91,130)`, `(100,200)=(82,98,109)`, horizon `(420,345)=(196,135,124)`, brightest horizon pixel `(245,146,131)` (the sunset sun).
- **Sky edge** (last sky column per row): x388 @ y0, x414 @ y50, x441 @ y100, x492 @ y200, x490 @ y300-400 - slanted, then vertical. It is *not* axis-aligned, which argues against a stale scissor rect (B7-style).
- Row 150 across the edge: x420 `(85,110,127)` sky -> x460 `(43,43,42)` -> x480 `(49,49,48)` -> x520..1900 exact `(2,2,2)`. A ~10x discontinuity over ~40 px.
- **Wall** `x 0-700, y 400-620`: mean `(45.7,35.3,22.9)`, max `(77,63,52)` - renders normally, so the grade is not crushing everything.
- **Road**: brightest under the lamp, `(64,58,48)` at x1000 y800; `(15,18,14)` at x500 y800 (wall side); `(34,31,26)` at both x1500 and x1800.
- **Car** `x 1050-1399, y 507-679`: body (pixels < 100 lum) mean `(6.9,6.3,5.3)`, p95 27.3; only **423** pixels > 120 (the headlight glints, max `(255,255,255)`). Road immediately under/beside it is `(58,52,43)` / `(77,70,60)` - the car is the darkest large object in the frame.
- **HUD**: bottom 20 % of the frame max `(77,73,59)`, **0 pixels > 120** - no radar, clock, money or health anywhere.

## 2. Log receipts [V]

`[BldBlack] pipe=iv why=probe probe=1 tex='craproad5_LAe' ... matCol=255,255,255,255 surfA=1.000 surfD=1.000 c4=(0.2020,0.2020,0.2020) c24=- rawAmb=(0.2020,0.2020,0.2020) tcAmb=(0.041,0.041,0.041) floored=0 vsLum=0.2741..0.7300 ... zw(rw=1 dev=1) blend(dev=0 src=5 dst=6)`

- `c4 = rawAmb = 0.2020` equals the configured ambient floor, while the raw timecycle ambient is **0.041** - the floor is active in this pipe (BaseFloor, `pipelinecommon.cpp:412`) and raises ambient ~5x.
- `floored=0` means only that the *later* `bldFloorAmbient` step changed nothing (per the receipt legend at `buildingPipe.cpp:3542`), not that no floor ran.
- `matCol=255, surfA/surfD=1.0, vsLum 0.27..0.73` - the drawn meshes are not black by material; the black field is not explained by these draws.
- Pipeline is the GTAIV/PS2 building path (`pipe=iv`), so the PBR-only stage 5 never runs here.

## 3. Where this capture sits in the ledger

Same branch as NB10 §2: `BUILDING_GTAIV` is active, so this is the **pipeline-invariant** observation of the giant-world-mass class (M1). It is a night member (tcAmb 0.041), so the M3 night framing is in play too, and the sky/sun is dusk while the ambient is night-level. It is not the postfx block grid (S9/S10), not a clip-line/stale-rect case (B7 - the edge is slanted), and I see no shadow skirt attached to the car (M2).

## 4. Defect table

| # | Defect | Location | Sev | Measured evidence | Code chain (file:line) | Status |
|---|---|---|---|---|---|---|
| D1 | **Upper frame is an unbounded black mass; the sky is cut off along a slanted edge.** No stars, no distant geometry, no haze in the mass. | x >= ~450, y 0-620 (75 % of the upper frame) | 4 | 38.52 % of frame at exact `(2,2,2)`; 88.04 % of `x480-1920,y0-620` at the floor; sky 85-127 lum at x420 -> `(2,2,2)` at x520 on row 150; edge slanted 388->492 over y0-200 | Receipt exists but only for meshes: `buildingPipe.cpp:2847` `bldLegacyReceipt`, format `:2894`, called on the IV/PS2 path `:1837`; ambient chain `pipelinecommon.cpp:355` `GetTimecycleAmbient` -> `:405` `ClampAmbientToSky` -> `:412` BaseFloor -> `:418` `RaiseAmbientToVanillaAtNight`. No receipt for the sky/cloud draw: `main.cpp:2756` `[CloudShield] restored stage-0 raster`, `:2996` `[CloudShield] ZFUNC guard`; sky colours `weather.cpp:655-660` (`skyTop` lerp) | **STILL-OPEN** (known M1 class, IV branch; the floor is active and the mass survives, exactly as the consolidation predicts) |
| D2 | **Vehicle body renders at the black floor** - a silhouette with only headlights. | car x1050-1399, y507-679 | 3 | body mean `(6.9,6.3,5.3)`, p95 27; 423 px > 120 (headlights only); road beside it `(58,52,43)`..`(77,70,60)` | `vehiclePipe.cpp:1635` `vehiclePipe_setupMaterial`; legacy ambient upload `vehiclePipe.cpp:2283` `GetTimecycleAmbient()` (no PBR stage-5 floor) | **STILL-OPEN** (known: newbatch-3 D5, newbatch-7 D3, `alpha-defects.md` #6-7) |
| D3 | **Dusk sky and a bright sunset sun while the world ambient is night-level.** The top of the sky is blue `(54,91,130)`, the sun is `(245,146,131)`, but `tcAmb=0.041`. | sky wedge + horizon | 3 | sun max `(245,146,131)`; sky zenith `(54,91,130)`; `tcAmb=(0.041,0.041,0.041)` [V]; `c4` pinned to 0.202 [V] | `pipelinecommon.cpp:355` (`CTimeCycle_GetAmbient*` read), `:405` sky ceiling, `:418` vanilla guard; sky colour `weather.cpp:655-660`; no hour/slot is logged anywhere in the receipt | **STILL-OPEN** (known M3 timecycle day/night consistency, `MASTER-TODO` §2) |
| D4 | **Ambient floor is active yet the frame is still floor-black.** | whole frame | 1 | `c4=rawAmb=0.2020` = 4.9x `tcAmb`; `floored=0` [V] | `pipelinecommon.cpp:412` `LiftAmbientToFloor(out, config->ambientFloor)`; `:175` `kNightAmbientFloor=0.35f`, `:224` clamp | **FIXED-EXPECTED** - the landed fix took effect; it does not address D1 (do not raise the floor) |
| D5 | **HUD entirely absent** - no radar, clock, money or health, unlike every other capture in the ledger. | bottom 20 % | 2 | max `(77,73,59)`, 0 px > 120 | No receipt. HUD is Im2D; this build is `guarded-Im2D VEH pass-through` (log lines 1-2), and PostFX hooks sit at `postfx.cpp` (`0x704D1E`, `0x53EBE9`) | **NEW** [U] - could be a HUD-off config or a menu state; verify before treating as a render bug |
| D6 | **22 FPS** in the overlay. | frame rate | 2 | overlay `22 FPS` [U, one still] | `[PostFX-REPORT]` carries no timing; SSAO=0, smaa=1 in this frame [V] | **NEW** - no ledger entry, no receipt to attribute it |

Counts: **NEW 2** (D5, D6), **STILL-OPEN 3** (D1, D2, D3), **FIXED-EXPECTED 1** (D4). No new defect class: D1-D3 are members of the known M1/M3/vehicle-black families.

## 5. Top 3

1. **D1 - the black mass (sev 4).** It is the dominant defect and the only one that needs a discriminator, not a fix: add one `dbglog` of the sky draw state (`m_CurrentColours.skyTop/skyBot`, cloud layer pointer/enable) next to the existing `[CloudShield]` receipts (`main.cpp:2756`, `:2996`), then re-shoot this camera with `buildingPipe=BUILDING_PS2` and with `stencilShadows=0`. The slanted edge plus the flat `(2,2,2)` field separates a cloud/sky layer from an occluding mass; nothing else can.
2. **D2 - the unlit car (sev 3).** Cheapest real code change: at `vehiclePipe.cpp:2283`, wrap the legacy ambient in `LiftAmbientToFloor(ambRaw, 0.35f)` (or call `GetTimecycleAmbientPBR()`), and log `pDirect->color` there. One line, can only brighten, and 0.202 ambient is already proven acceptable in this frame (the wall and road use it).
3. **D3 - dusk sky vs night ambient (sev 3).** Log hour + selected timecycle slot + weather in the `[BldBlack]`/`[PBR-Ambient]` line at `pipelinecommon.cpp:355`. If the hour is dusk and the slot is night (or vice versa), the slot selection in `weather.cpp` is the bug; if both agree, the sky draw is using a stale colour set.
