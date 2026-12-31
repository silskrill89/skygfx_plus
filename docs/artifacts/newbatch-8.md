# NewBatch 8 - Screenshot Dissection (NB8 lane)

Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`, `gta_sa_*` only.
Selection: newest-first by mtime, then the **8th** capture.
(The 7 newer ones: `WuPxTxKkij` 01:44:39, `bTbHrSgQVn` 01:44:36, `bJjQPC4hqM` 01:44:33,
`TVu1Ev7LAB` 01:44:29, `QEvl3fiEKk` 01:44:25, `0DruKFssaV` 01:43:59, `qQXVE8BqAY` 01:43:58.)

## Image under review

| Field | Value |
|---|---|
| File | `gta_sa_q16H4ROQjW.png` (1920x1080) |
| Capture time (mtime) | 2026-12-21 **01:43:57** |
| In-frame stamp | `B 12-21 01:36 \| T 01:43:56.999 \| 24 FPS \| F 0 \| C 0x0000` |
| In-game clock (HUD) | **07:27** (daytime) |
| Runtime context (log `skygfx_dbg.log`, same run) | `pipeline=GTAIV`, `buildingPipe=GTAIV` -> `PS2Building` callback + IV shader swap; `colorFilter=GTAIV` (`[PostFX-REPORT] filter=7 pipeline=4`); `shadowContractEnable=1` (enabled 2026-12-21, install 3/4); SSAO/radiosity/bloom off |

Measured (pixels, this frame):

- **95.30 %** of all pixels are exactly **(2,2,2)** - the grade's black floor; 95.74 % have max RGB < 24; p99 luminance 97; frame mean (5,5,5).
- Above y=1000, excluding the HUD band: **99.35 %** exact (2,2,2), std ~6-8 (all of it HUD/corona).
- Only non-black content: HUD top-right (fist x1499-1620 y73-179, health bar x1645-1819 y167-179, money y196-231), one green corona x1273-1328 y160-190 (core 236 green), radar ring/blips + `CJ` bottom-left, and two ground strips at y>=1023 (left x0-1060 mean (41,40,35) max (89,81,63); right x1403-1919 mean (50,49,44) max (84,83,77)).
- **No sky, no building silhouette, no polygon edge anywhere inside the frame** - the mass runs to all four borders except where the ground strips and HUD are drawn in front.

Cross-frame context (same burst, same run): the neighbouring captures are dark too but not flat
(exact-(2,2,2) fraction 0.32-0.84 at 01:43:51-59, recovering to 0.14-0.45 by 01:44:25-39).
`QEvl3fiEKk` (01:44:25) shows the same defect with structure: bright blue daytime sky at the
top-left, a lit textured building on the left, and one giant black plane covering the right
half of the frame over sky and road, with a lamp post drawn in front of it.

## Defect table

| # | Defect | Class | Status | Fix |
|---|---|---|---|---|
| D1 | **Whole 3D world at the black floor** - 95.3 % exactly (2,2,2), zero material/texture variation, no sky, no buildings, no ped; HUD and one corona survive | M1 giant world mass (`docs/reports/black-mass-consolidation.md` §2.1), intro-geometry class **E** "near-total black occlusion", catalog "near-black frame" | **STILL-OPEN** | Ambient is *not* the missing term: `[PBR-Ambient] final=(0.214,0.200,0.185) floor=0.202` and `[PedAmb] out=(0.207,0.201,0.193)` at 01:43:56, so the landed floor (`bldUploadAmbient`, `buildingPipe.cpp:537`) is live and the mass survives it - exactly as the consolidation predicted. The deciding receipt is silent: `[BldBlack]` (`buildingPipe.cpp:3147-3188`) exists only in the PBR callback, and this capture runs the GTAIV/PS2 callback (0 `BldBlack` lines in the whole log). Minimal change: call the same probe from `buildingPipe.cpp:1585` (after `bldUploadAmbient()`), then run the consolidation §4 A/B (`buildingPipe=BUILDING_PS2`; `stencilShadows=0`). |
| D2 | **Sky fully covered** - black reaches y=0 across the full width (the 01:44:25 frame has a normal blue sky above the mass) | M1; proves the plane/draw is in front of the sky pass | **STILL-OPEN** | Same as D1. If the A/B shows `stencilShadows=0` removes it, the mass is the stencil volume (hypothesis b) and `SP_ShadowVolume` (`statecontract.cpp:250-289`, no caller) becomes the fix owner. |
| D3 | **Near-ground ground strip crushed** - max 89/84 on lit ground, i.e. ~1/3 of daylight value; the rest of the ground is fully black | TONE / near-black frame family (`shadow-brightness-defects.md` TONE class, M3 in the consolidation) | **STILL-OPEN** | If the A/B proves D1 is an occluding plane, this is separate: `tonemapAutoExposure=0`, `tonemapMaxExposure=0.269`, `ivExposure=0.982` in the live INI. Minimal test: `tonemapAutoExposure=1` (or `ivExposure` up) at the same camera; code owner `[PostFX] DrawIVGrade` (`postfx.cpp`, logged values at 01:43:51.943). |
| D4 | **Radar disc has no map** - only the ring, three blips (water drop, house, N) and the `CJ` label on black | HUD/radar content class (`shot-batch-S9.md` D6 "radar corrupted" - same element, different fill; uncatalogued variant) | **STILL-OPEN** | No radar draw path exists in `src/` (only `SP_RadarAuthored` in `statecontract.h:42`), so it is a game-side texture/state issue: probe whether the radar texture is bound during the HUD pass and log NULL; if NULL, pin the game's default radar texture. Needs a probe before a code fix. |
| D5 | **`[ShadowContract] install 0x0053E0C3 ... MISMATCH`** - that call already points at a heap trampoline (`0x5F21DD00`), so `CShadows::RenderStaticShadows A` is skipped: **3/4 sites hooked** | Shadow contract (`docs/reports/shadow-contract-review.md`, consolidation §1.3 - the contract had never been active before; it is now) | **FIXED-EXPECTED (did not take)** | The 2026-12-21 enable (`shadowContractEnable=1`, `[Shadows] shadowMode=2`) should have wrapped every static/stored shadow draw; site A still runs vanilla. Fix: `shadowContract.cpp:649` - on mismatch, hook the callee `0x708300` once (call-site independent) or chain through the existing trampoline instead of skipping. |
| D6 | **`[BUILDING] ZWRITE off/desynced on entry (rw=1 drv=1 dev=0)`** - the device is one draw behind both caches (27x in the run, 4x in the capture window) | State integrity / L3 drift (MASTER-TODO §3; B1 "blend layer-3 drift" in the consolidation) | **STILL-OPEN** (hand-back is fixed at `buildingPipe.cpp:3629-3632`; the entry lag remains) | Apply the `bldSetTexture` doctrine ("cache is a hint, device is the authority", `buildingPipe.cpp:286-320`) to Z-write entry: read the device value back and force it when it differs, instead of trusting `savedZWriteRw`. |
| D7 | **`[ShadowState]` drift every building shadow span** - `bld_shadow_in` drift `0x400` (dev Z-write 0 vs drv 1), `bld_shadow_out` drift `0x800`/`0x100800` (stencil enable) | State integrity (`statecontract`) | **STILL-OPEN** | Route the stencil-enable/Z-write writes of the shadow span through `pipeDeviceStateSet` (`pipelinecommon.cpp:1418`); `stateTxnEnd` flushes per state inside the loop (`statecontract.cpp:313-327`) - move to one flush after the loop (already on MASTER-TODO). |
| D8 | **`[FlushDraw3L]` at the capture frame** (01:43:56.229): `src(rw=2 drv=2 dev=5) dst(rw=2 drv=2 dev=6) zw(rw=0 drv=0 dev=1)` - the device is SRCALPHA/INVSRCALPHA with Z-write on while both caches say ONE/ONE and Z-write off | State integrity L3 drift (same family as D6/D7) | **STILL-OPEN** | In the L2->L3 flush (`pipeDeviceStateSet`, `pipelinecommon.cpp:1418`) compare against the live device value and re-issue when it differs, so `pending==applied` can no longer preserve a wrong device value. |

Counts: **FIXED-EXPECTED 1** (D5, did not take) - **STILL-OPEN 7** (D1-D4, D6-D8) - **NEW 0**.

Extent note: no ledger entry is this extreme. The documented near-black frames measured for
comparison top out at 76 % exact-(2,2,2) (`3F0Z8dFFfo`); most are 0-2 % (`5KG4Gj2gzZ`,
`JL72AXFW4T`, `zYUWfgpIXr`, `OnR6R3j3dI`). D1 is a known class at a new maximum, not a new class.

## Top 3 fixes (ranked)

1. **Make the black mass decidable (D1/D2).** Add the `[BldBlack]` probe to the active GTAIV/PS2
   callback at `buildingPipe.cpp:1585` and re-shoot the same corner with `buildingPipe=BUILDING_PS2`
   and with `stencilShadows=0`. Why first: the ambient receipt already proves ambient is non-zero at
   the draw, so only two hypotheses survive, and this one run separates them; every other fix below
   is guesswork until then.
2. **Repair the L3 device authority (D6/D7/D8).** One change in `pipeDeviceStateSet`
   (`pipelinecommon.cpp:1418`): compare the requested value with the live device value and re-issue
   on mismatch. Why second: D8 is the only receipt-level anomaly *inside* the capture frame (device
   blend and Z-write wrong versus both caches); a wedge drawn with the wrong blend/Z-write is exactly
   how an opaque black mass appears.
3. **Finish the shadow contract install (D5).** `shadowContract.cpp:649`: hook the callee
   `0x708300` once (or chain the existing trampoline) instead of skipping site A. Why third: the
   contract was enabled for the first time today; with 3/4 sites the first enabled capture still
   cannot test hypothesis (b) at both static-shadow call sites.

## Caveats

- Single still; the classification of D1 between the consolidation's (a) material/IBL collapse and
  (b) opaque stencil volume is not decidable from one frame - the report's own verdict is medium-low
  confidence.
- D3 and D4 are lower confidence: D3 may be one mechanism with D1; D4 (radar) is persistent across the
  burst, so it is not caused by this frame's black mass.
- Log evidence is from the same run (`skygfx_dbg.log`, 01:38:55-01:44:39, deployed build
  `d0886dd+1`), not from the image alone; the capture at 01:43:57 sits inside it.
- The INI was last written 01:25, before the capture, so it reflects this run's configuration.
