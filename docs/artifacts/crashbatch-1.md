# Crash Batch 1 - single-capture dissection

Lane: S1 (read-only). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Source dir: `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`.
Selection: newest `gta_sa_*` capture (`ls -t`), mtime 2026-12-21 17:53.

## Image

| Field | Value |
|---|---|
| File | `gta_sa_S8TTCmJUnh.jpg` (1920x1080, 233 486 B, JPEG) |
| mtime | 2026-12-21 17:53 (task stamp 17:53:30) |
| Overlay | `8-12-21 17:18 | T 17:53:23.546 | 140 FPS | F 0 | C 0x0000` |
| Scene | LS airport arrivals hall interior. CJ close-up in a leaning/carry pose, hand on a rusty crate on the ticket counter. Arrivals board, queue stanchions, ceiling light panel. HUD hidden. |
| Session log | `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` is LIVE and ends at `17:53:23.626`, i.e. it contains the capture frame (frames 5887-5936). Receipts below are from that window. |

Session config at capture (from `[PostFX] CF-SRC` at 17:53:22.247 and `[PostFX-REPORT]` at 17:53:23.562):
`pipeline=4` (GTAIV), `bp=2` (buildingPipe GTAIV), `vp=9` (vehiclePipe GTAIV), `ivMode=1`, `colorFilter=7`,
`SSAO=0`, `smaa=1`, `motionBlur=0`, `pRasFB=2048x2048`, `camRas=1920x1080`.

> Consequence: this frame runs the **GTAIV building pipe**, so the PBR ambient floor does not reach its
> building draws, and SSAO is off by config (no AO is expected here, not a bug).

## Measured references (mean RGB of 8-bit crops, Pillow)

wall behind sign `(150,147,142)` - pillar `(143,139,135)` - ceiling tile `(123,115,108)` - ceiling light panel `(127,117,95)` (max 235) -
floor mid `(79,79,79)` - floor right `(65,69,72)` - CJ face `(87,56,37)` p50 L 65 - CJ tank `(123,120,109)` -
jeans `(42,48,54)` - crate `(99,69,50)` - dark doorway core `(11,11,12)` p50 L 8.

## Defect table

Severity 1-5 (5 = frame unreadable). Status against the fix ledger
(`docs/reports/black-mass-consolidation.md`, `docs/artifacts/shot-batch-S*.md`, `newbatch-*`, `poolbatch-*`, `docs/MASTER-TODO.md`).
**FIXED-EXPECTED** = a landed fix should have removed it; **STILL-OPEN** = known class, no landed fix removes it; **NEW** = not in the ledger.
`[V]` = verified receipt/pixel this session; `[M]` = measured pixels; `[DOC]` = anchor taken from the ledger; `[INF]` = inference.

| # | Defect | Location in frame | Sev | Measured evidence | Likely code chain | Status | Minimal fix |
|---|---|---|---|---|---|---|---|
| 1 | **Near-black recess mass** - featureless flat plane behind the queue barrier | core x1496-1638, y817-889 (8501 px < L12); continuation x1645-1684, y857-890 (664 px); dark gap between CJ's legs x1310-1460, y700-770 | 2 | [M] row y=850: wall 76 -> 60 -> **8 for 140 px** -> 11/23; core mean `(11,11,12)`, p50 8, p95 37; bottom edge 8->39->60 within 5 px, top gradient 28->8 over 60 px; no interior detail. Adjacent wall 76-80 | IV building draw: `src/render/buildingPipe.cpp:3395` (`[BldBlack]` receipt, active every frame); log shows untextured large draws e.g. `tex='(none)' ras=00000000 matCol=150,150,150 vsLum=0.1211..0.4877 geom=1854/1416` (17:53:23.615) | **STILL-OPEN** (dark recess mass, S8 D1; black-mass family) | Log texdef + ambient + vertex colour for the polys behind that barrier; on a texdb miss fall back to a neutral textured material; if the cell is genuinely unlit, add an interior ambient floor for the IV pipe (the PBR floor is PBR-only, newbatch-7 D1) |
| 2 | **Ceiling light fixture**: dark quad over the right end of the panel + panel no brighter than the ceiling | fixture x1140-1420, y105-190; dark quad x1350-1420, y110-185 | 2 | [M] dark quad RGB `(57,35,21)`, `(79,52,31)`, `(64,41,25)` with a hard diagonal edge; panel mean L 107 vs ceiling around 116; p99 219, max 235; the lit part is warm-white `(216,211,173)` | Light-card / corona blend + alpha test: `src/core/main.cpp:2021-2074`, `src/render/coronaShield.cpp:424-430`, blend leak `src/render/postfx.cpp:4042-4049` [DOC]. In-frame gate: `[FxAlphaGate] DEFER tag=PostFx.exit corona=1` (17:53:22.884) [V] | **STILL-OPEN** (light-defects.md `zJ634uJb3C` = black rotated rectangle + glow blob; S7 D2 dim panel) | Set blend + alpha test from the light material's own blend function for that draw and exempt additive light cards from the forced ALPHATEST; enforce the sprite depth/blend contract at flush entry (poolbatch-P1 D2) |
| 3 | **Shadow volume state never applied; no contact/blob shadow** under CJ, crate or props | floor under crate x300-800, y995-1060; floor near CJ x1330-1500, y1000-1080 | 2 | [M] floor under crate 84.7 vs floor left of crate 75.3 (BRIGHTER - zero darkening); no blob under CJ. [V] `[SV-IN] #1 ... cfg=1 active=0 auto=0 ... enter=0`; `[SV-PROF] #1 applied=0 ... dev/want: zw=1/0 at=1/0 cw=15/0 sf=4/8 szf=1/7 czf=1/8`; `[SV-SUM] ... sessOff=1 entered=0 ... cmp=1` (17:53:23.609-616) | `src/render/shadowContract.cpp:997` `StencilPass_hook` -> `:1045` `StateContract_ApplyShadowProfile(SPID_VOLUME)`, receipts `:757`/`:769`/`:892`, apply `src/render/statecontract.cpp:391`, active flag `src/render/shadows.cpp:357` | **FIXED-EXPECTED - did not take** (contract landed, `cfg=1`, yet `active=0`/`entered=0`; same as newbatch-2 D3, newbatch-8 D5) | Make the stencil pass actually enter the span so SP_ShadowVolume is applied (z-write off, cull none, alpha test off, ONE/ZERO), then verify ped blob shadows in interiors; a `[WVP] ortho projection repaired` fires in the same frame (see receipts) - confirm it is not rewriting the shadow camera's projection |
| 4 | **Ped albedo (mannequin class) - NOT reproduced** | CJ x620-1700, y0-1080 | - | [M] face mean `(87,56,37)`, saturation 0.58, 1638 unique colours; torso 6094 unique; jeans show denim seam/stripe detail. [V] `[PedTex] stage0 mismatch cache=1C3DE368 dev=1B0BBC40 -> mat='CJ_CASE_BROWN' ras=1C3DD600` repaired at 17:53:21.863 (1.7 s before capture) | `src/entities/chars.cpp:1075` (mismatch receipt), resync around `:1658`/`:1683` [DOC], per-material bind `:1527-1534` [DOC] | **FIXED-EXPECTED - took in this frame** (low confidence: no A/B; the ledger's failed-to-take frames are other peds/scenes) | None for the texture. Keep the per-material invariant check (newbatch-4 D1) as a regression guard |
| 5 | **Ped shading gradient**: tank top shifts warm -> cool across the back; face/hands much darker than the room | tank x900 `(157,152,136)` -> x1250 `(143,146,150)`; face p50 65 vs wall 148 | 1 | [M] above. [V] `[PedAmb] frame=1506 interior=1 in=(0.000,0.000,0.000) out=(0.202,0.202,0.202) world=(0.202) bld=(0.202) match=1` (17:53:21.863) - ambient matches the world, so this is shading/albedo, not an ambient mismatch | `src/entities/chars.cpp:1463` `chars_PedAmbientEnter`, receipt `:1513`; ambient source `src/render/pipeline_ambient.cpp:200-219` | **STILL-OPEN** (AMB-PED family, S7 D1) - weaker than the ledger cases: ambient receipt matches, so most of the tone difference is skin albedo | Compare against vanilla ped shading; if the tank gradient is real, check the ped VS lighting sum (7 dir lights) for a per-vertex normal sign flip |
| 6 | **Flat untextured architecture polys** - pillar and wall have almost no albedo variation | pillar x90-190, y100-420; wall x300-700, y400-600 | 1 | [M] wall std L 5.7 / 170 unique RGB; pillar std 12.6 / 217 unique (for comparison: right wall 2043 unique, ceiling 6931). [V] `[BldBlack] ... tex='(none)' ras=00000000 matCol=255,255,255,255 geom=2724/1950` x4 draws in the last frames | `src/render/buildingPipe.cpp:3395` receipt; legacy mesh texture bind `:573` `SetTexture(0, d3d)`; material fallback `:246-265` | **STILL-OPEN** (TEX class, S8 D2 partial) | Log texdef name per untextured draw; if the txd has a texture for that material, fix the lookup; else assign a neutral textured material instead of flat white |
| 7 | **AA incomplete**: SMAA temporal pass skipped, ceiling perforation moirés | ceiling y0-300; CJ edges | 1 | [V] `[SMAA] Pass3 skipped: motion vectors unavailable (velEnable=1 velTex=00000000 produced=0)` (17:53:22.940); passes 0-2 run. [M] CJ silhouette transition ~4 px (JPEG-blurred), ceiling dot texture collapses at grazing angle | SMAA path, `[SMAA-DIAG]` pass log; config `smaa=1` (`[PostFX-REPORT]`) | **STILL-OPEN** (S7 D5, new class in that batch) | Produce motion vectors for SMAA T2x, or force SMAA 1x so Pass3 is skipped by design; enable anisotropic filtering on the ceiling texture |
| 8 | **HUD absent** - only the dev overlay line, no radar/health/weapon | top-left strip | 2 (low conf.) | [M] no HUD pixels outside the overlay text | HUD/state shield (`src/render/spriteFlushShield.cpp`) [DOC] | **STILL-OPEN** (HUD-missing class, 10 captures in the catalog) - but likely a cutscene/test interior where the HUD is hidden by design | Confirm from the session config whether the HUD was disabled; if not, log the HUD draw count |

Counts: **FIXED-EXPECTED 2** (#3 did not take, #4 took) - **STILL-OPEN 6** (#1, #2, #5, #6, #7, #8) - **NEW 0**.
Sky: N/A (interior, no sky in frame). Vehicles: none visible in frame.

## Raw receipts (session log, capture window)

```
[PostFX] CF-SRC: effective pipeline=4 override=-1 bp=2 vp=9 colorFilter=7 ivMode=1
[PostFX] ColourFilter_switch: filter=7 pipeline=4 smaa=1 ssao=0 motionBlur=0
[PostFX-REPORT] frame=1779 filter=7 pipeline=4 ... SSAO=0 smaa=1 normalBuf=0 ... 
[SV-IN] #1 f=5930 d=0 enter=0 sess=0 cfg=1 active=0 auto=0 ver=0 latch=-1 | bl=0 sb=5 db=6 zw=1 ... at=1 cw=15 ...
[SV-PROF] #1 applied=0 base=0x290E ext=0x2946 dev/want: bl=0/0 sb=5/2 db=6/1 zw=1/0 ... at=1/0 bo=1/1 cw=15/0 ... sf=4/8 ... szf=1/7 ... 2s=0/1 ... czf=1/8 ...
[SV-CMP] #1 f=5930 cw=0F writes=1 | blend en=0 sr=5 ds=6 op=1 | z en=1 fn=4 wr=1 | st en=4 ...
[CamSwap] 0804C09C -> 195A892C (n=0.0032 f=6.3284 type=2 sceneCam=0804C09C)
[WVP] ortho projection repaired: driver(zn=0.0032 zf=6.3284 A=0.158096 ...) -> camera(n=0.100 f=1090.790 ...)
[PedAmb] frame=1506 interior=1 in=(0.000,0.000,0.000) out=(0.202,...) world=(0.202,...) bld=(0.202,...) match=1
[PedTex] stage0 mismatch cache=1C3DE368 dev=1B0BBC40 -> mat='CJ_CASE_BROWN' ras=1C3DD600 (atomic=194254A8 mats=1)
[BldBlack] pipe=iv why=probe probe=1 tex='(none)' ras=00000000 d3d=00000000 matCol=255,255,255,255 ... rawAmb=(0.2020) tcAmb=(0.000) floored=0 vsLum=0.2020..1.0000 geom=2724/1950 ...
[VehIV] frame=5936 tex='' texWhite=1 prelit=0 matOut=(0.500,0.500,0.500) surfA=1.000 surfD=1.000 envPS=off ... amb=(0.202) dir0=(0.996)
[SMAA] Pass3 skipped: motion vectors unavailable (velEnable=1 velTex=00000000 produced=0)
[FxAlphaGate] DEFER tag=PostFx.exit corona=1 clouds=0 pl=0 flush=0
```

Notes on receipts:
- `[WVP] ortho projection repaired` (`src/render/pipeline_transform.cpp:195-201`) fires in the same frame as the shadow-volume block. The repair trusts `Scene.camera` over the driver projection [INF: if the swapped-in camera `195A892C` is the shadow head, this rewrites its ortho projection to the main perspective and would break shadow geometry]. The code comment documents the observed case as a 2D pass, so this is a lead, not a proven cause.
- `[VehIV] frame=5936 texWhite=1` - a vehicle draw with the white placeholder texture exists in the capture frame, but no vehicle is visible; not attributable to a visible object.
- `rawAmb=(0.2020) tcAmb=(0.000) floored=0` - in this interior the timecycle ambient is 0 and all ambient is the 0.202 floor (poolbatch-P8 #3 family).

## Top 3 fixes

1. **Activate the shadow span (#3, sev 2, receipt-backed).** `[SV-IN] cfg=1 active=0 enter=0` proves the contract is configured but never entered, so `SP_ShadowVolume` is never applied and the device runs with drifted state (`zw=1/0`, `at=1/0`, `cw=15/0`, `szf=1/7`, `czf=1/8`). Wire `StencilPass_hook` (`shadowContract.cpp:997`) to enter/exit the span; then re-check whether ped blob shadows come back. This is the one defect whose mechanism is proven in-frame.
2. **Light-card blend/alpha-test (#2, sev 2).** The fixture's dark quad and dim glow are the catalogued black-rectangle-over-glow class. Set blend from the material's own `RwBlendFunction` and exempt additive light cards from the forced alpha test; enforce the sprite depth contract at flush entry, not at window close.
3. **Texture lookup on large interior polys (#6, sev 1, then feeds #1).** Four large draws per frame run with `tex='(none)' ras=00000000`. Log the texdef name for each; if the txd has a texture, fix the lookup, else fall back to a neutral textured material. The same instrumentation distinguishes #1 (dark recess) from an untextured unlit face.

## Not defects (inspected)

- Left white wedge x0-330 y560-900: textured (std 35, 4292 unique) marble/steel cladding, plausible architecture.
- Grey disc prop x580-780 y630-730: mean `(89,86,80)`, p50 68 - a dark prop, not a black mass.
- Arrivals board: black by design, yellow text crisp, no alpha fringe.
- Crate: rusty texture is saturated but detailed (14 244 unique colours).
- CJ pose (deep lean, legs wide): animation pose, not a render defect.
- No sky in frame, so the "sky" category cannot be judged from this capture.

## Limitations

- One JPEG still: compression softens edges (the ~4 px CJ silhouette transition is partly JPEG), so AA severity is a lower bound; flicker, temporal AA and shadow instability cannot be judged.
- Regions were measured with Pillow on the 1920x1080 frame; log receipts come from the live session log ending at 17:53:23.626, which contains the capture frame but not a per-draw mapping to screen regions - draw-to-pixel attribution in #1/#6 is therefore probable, not proven.
- `[SV-*]` receipts describe the shadow-volume draw; whether that draw is the visible static/blobby shadow is [INF].
- No A/B run: #4's "took" is inferred from the textured result plus the in-frame repair, not from flipping `pedTexResync`.
