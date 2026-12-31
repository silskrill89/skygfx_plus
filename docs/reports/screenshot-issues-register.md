# Screenshot issues register - every defect class in the Dec ShareX corpus

Lane: doc-writer (this file is the only write; everything else read-only). Date: 2026-12-23.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Corpus: ShareX captures `gta_sa_*.png|jpg` in
`C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`.
Purpose: the definitive per-class register - symptom, named evidence, suspected mechanism,
owner file, status, and the gap list of receipts still missing to confirm or close each class.

Sources folded in (all read-only):
`docs/reports/{black-mass-consolidation, black-mass-log-reconciliation, shadows-master,
whiteframe-analysis, issue-ranking, launch-failure-master, corona-master, last30min-batch,
dec-survey-class-map}.md`;
`docs/reports/baseline-parity-{building,ped,postfx,vehicle,windows}.md`;
`docs/plans/next-lanes.md`;
`docs/reports/screenshots/gta_sa_{1VEU6nIZkK,LtT1fVC7rx,umyBmeYzTv}.md`;
`src/render/bld_receipts.cpp:800-860` (source comment, read-only).

Tags as in the source docs: **[M]** measured pixels · **[V]** verified receipt/log/INI/source ·
**[INF]** inference · **[U]** unverified.

Status vocabulary (used consistently below):

| status | meaning |
|---|---|
| **OPEN** | no landed fix, no decisive probe; mechanism is hypothesis or unowned |
| **PROBED** | captures and/or log receipts gathered, mechanism ranked, no verdict yet |
| **FIXED-UNVERIFIED** | a code fix is landed, and no post-fix capture or receipt exists to confirm it |

ShareX filenames carry no timestamp (`dec-survey-class-map.md` §0). Every time below is file
`st_mtime` in UTC, read on 2026-12-23; a doc's own wall-clock time is quoted only where it
disagrees in the same row.

---

## 0. Corpus and count reconciliation

| Fact | Value | Source |
|---|---|---|
| `gta_sa_*` files in `2026-12` on disk today | **1084** (474 `.png`, 610 `.jpg`) | measured 2026-12-23 (`os.listdir` + `stat`) |
| Same count inside the folder survey | 1381 entries = 1084 `gta_sa_*` + 297 other (23 `.mp4`) | `dec-survey-class-map.md` §0, §4 |
| Dispatch count | 1094 | lane dispatch |
| Difference | **10 files, [U] unresolved** | no file named in this register is missing; all counts below are against the 1084 |

Runs that carry most of the evidence (`dec-survey-class-map.md` §1, §3):

| Run (UTC) | Files | What it holds |
|---|---|---|
| 12-21 02:28:48-02:31:21 | 50 | the logged black-mass session (`black-mass-log-reconciliation.md`) |
| 12-21 01:40:28-01:44:39 | 49 | night/intro captures; one white-frame event logged 01:45:26 |
| 12-21 00:43:48-00:48:01 | 33 | the B1-B10 batch (`shots-30min-B*`) |
| 12-20 19:17:53-19:47:16 | 57 | intro batch (`intro-*` analysis) |
| 12-20 21:10:22-21:17:50 | 29 | includes the BLOCK-GRID pair mvpGzagyoH/8WLsByjbke |
| 12-23 05:09:54-05:15:12 | 19 | the Dec 23 burst; 15 png + 4 jpg; classes A-I all appear |
| 12-23 06:18:45-06:29:10 | 4 | CFXaWDcfPn (cone), otO7hajGd0 (magenta) |

The month-wide note that matters for class counts: **73 runs, 27 runs >= 10 files hold 916/1084
(84.5 %)** - the corpus is a small number of long bursts, not scattered singles.

---

## 1. Class register (A-I)

### A - black building/object silhouettes

- **Symptom.** Flat black facades/skyline with hard straight edges, no texture, no shading
  gradient. The dispatch names the garage quad `ws_garagedoor2_green`; the only occurrence of that
  name anywhere in the tree is `src/render/bld_receipts.cpp:824`, where it is quoted as an example
  of an *ordinary healthy texture* in the `[BldBlack]` probe-cadence comment - **no capture or
  receipt ties the garage quad to the mass** [U].
- **Named evidence.** Intro batch 12-20 19:19-19:27: `lSYOMBkxnq` 19:19:43, `Ov49KyWvZM` 19:19:51,
  `MXpgRpFMLy` 19:20:00, `HYtWk3wZ2m` 19:24:28, `B1RWFm8dIR` 19:25:48, `jv71nty87b` 19:25:53,
  `mCrYQfjH1E` 19:25:58, `urgshCWK76` 19:26:03, `BJI7cNgNy1` 19:26:06, `ZcRJDZYu44` 19:26:20,
  `5TwDYTpc2j` 19:26:23, `0ID0I4ITfl` 19:26:25, `YpLpGmfsQ0` 19:26:28, `41UxR6bPwn` 19:26:34,
  `UeEAjaV1bg` 19:26:54, `P1wIrtWbxS` 19:27:00, `d9pJB7ltsX` 19:27:09, `5PWzZT1cfo` 19:27:29.
  B batch 12-21 00:45-00:46: `7Lqk32t8vm` 00:45:48, `rqkz5OKvdd` 00:45:56, `qR1dcwi33o`
  00:46:13, `07epF1h8Fh` 00:46:17, `n9KwcwpAw3` 00:46:20, `Z0FUI2jFgy` 00:46:22, `bo59G882o6`
  00:46:28, `v8PXsLriEq` 00:46:30, `MrjafttDD4` 00:46:31, `jtuQZNUql1` 00:46:24 (SKY-STATE leak,
  see §3). S1: `TFBi0pHUMw` 12-20 21:45:30 (doc time 21:43). Survey sample: `LHC0UwSC0g` 12-01
  12:14:18 (shared with H) plus 3 Dec 23 captures at ~05:12:02/06/07 (timestamp-only, unnamed).
  Dec 23 fold (`issue-ranking.md` §4.1): `M56SsFacRh` 05:09:54 (slab at frame left),
  `J9gQGTMFTK` 05:10:48 (black wedge), `F6b0wktRxK` 05:14:13 (bike + rider silhouette, world
  normal), `5RmHEJUrmz` 05:15:12 (~60 % mass over a textured Grove Street scene).
- **Measured pixels [M].** `7Lqk32t8vm` (B1): 61.0 % of samples <= RGB 6, **19989/20000 samples
  exactly (2,2,2)**. `TFBi0pHUMw`: 56.7 % px <= L10, median L 2. `MrjafttDD4` (B10): 23.6 % max
  <= 8, **20.4 % exactly (2,2,2)**, largest component 14.2 % (295,313 px). `Z0FUI2jFgy` (B6):
  28.6 % one connected component. `07epF1h8Fh` (B4): 24.0 % pure black. `n9KwcwpAw3` (B5):
  20.3 %. `rqkz5OKvdd` (B2): 30.3 %. `qR1dcwi33o` (B3): 20.3 %. `bo59G882o6` (B8): 60.3 % of the
  x1300-1920/y240-390 crop. `v8PXsLriEq` (B9): ~10 % of frame. Source: `black-mass-consolidation.md`
  §2.1.
- **Log / receipt evidence [V].**
  - 02:28-02:31 session (`black-mass-log-reconciliation.md`): `buildingPipe=2 (GTAIV) ->
    shader=legacy`, **no `[BldDraw] pbr_cb` ever**; `[BldBlack]` 88,758 lines, **100 % `why=probe`**,
    `rawAmb` never below 0.202, `matCol` never black, `floored=1` never; the only positive state
    change at the mass onset is `[BUILDING]/[VEHICLE] ZWRITE off/desynced ... forcing TRUE` starting
    exactly at `02:30:07.572` (14 lines + 1 inverse), plus `[CloudShield]` zfunc leg flip.
  - 24 of 50 captures in that session are > 40 % black, peak 92.1 % (`jBCIF1PrzK`, 02:30:46);
    controls in the same run: 1.0 % (`5Gj2KKp7LI`), 14.0 % (`AeedIx6XSO`), 6.6 % (`IDOEk6lMa7`).
  - `bld_receipts.cpp:817-819` (source comment): the PBR-only receipt emitted **ZERO lines in the
    GTAIV/PS2 sessions where 84-95 % of frames were black** - the Switch dispatched the PS2
    callback instead.
  - Dec 23 session (`last30min-batch.md`): every window `BldBlack` line is `pipe=sphere`
    (168-1527 lines per capture window), no `SV-IN`, no `VehIV`, no crash.
  - `[BldBlack]` legacy receipt `buildingPipe.cpp:2847` / PBR `:4142` (`next-lanes.md` row 41);
    `[BldEntity] switch_in tex='' ps=00000000` is a literal in the call, not a measurement
    (`black-mass-consolidation.md` §1.1).
- **Suspected mechanism.** The M1 family, ranked by `black-mass-consolidation.md` §4 and
  re-ranked by `black-mass-log-reconciliation.md` §5: (a) building material zero-output - best fit
  in the consolidation, **excluded in the 02:28 session** because the PBR callback was not
  dispatched; (a') legacy building draw output black (PS/texture/IBL/fog stage) - surviving, no
  positive receipt; (b) stencil volume/mask composite drawn opaque - **leading** in the log
  reconciliation, never tested in-game; (c) shadow decal - proven for the small vehicle skirts
  (M2), cannot cover the sky; (d) depth-stencil/viewport leak - confined to `jtuQZNUql1`; (e) black
  IBL capture - a sub-case of (a), no receipt. The Dec 23 captures localise the mass to single
  objects (`F6b0wktRxK` bike+rider) and show it over a textured scene (`5RmHEJUrmz`), which
  favours an object-level path over a global texture loss (`issue-ranking.md` §4.3).
- **Owner file.** `src/render/buildingPipe.cpp` (legacy `[BldBlack]` `:2847`, PBR `:4142`),
  `src/render/bld_material.cpp`, `src/render/shadowContract.cpp`, `src/render/statecontract.cpp`
  (`SP_ShadowDecal` `:213-237`, `SP_ShadowVolume` `:250-289`).
- **Status: PROBED.** No fix landed; the discriminator run has never been run.
- **Gap list (missing receipts).**
  1. The one-run matrix at a deterministic daylight corner (B10 Las Colinas junction or intro
     `urgshCWK76`): baseline / `buildingPipe=BUILDING_PS2` / `stencilShadows=0`, restart per INI
     change (`shadows-master.md` §4.1, `issue-ranking.md` §2 #1).
  2. `[BldBlack]` as a **verdict** (per-atomic screen bbox + material, `why=material-zero` vs
     `volume-opaque` vs `ambient`), not `probe=1` (`next-lanes.md` row 41).
  3. A PS-output readback on the first black mesh (render to 1x1 RT and log the pixel) to close
     the legacy-output question (`black-mass-log-reconciliation.md` §5).
  4. `[SV-SUM] applied=1 entered>0` - the volume span has never entered (`[SV-IN] cfg=1 active=0
     entered=0`, `next-lanes.md` row 11).
  5. Any receipt naming `ws_garagedoor2_green` (or any garage quad) at a black draw.

### B - black ground blobs with dithered edges (shadow composite ~100 % instead of ~20 %)

- **Symptom.** Ground/attached shadow blobs and vehicle skirts drawn as hard opaque black, no
  alpha falloff, dithered/speckled edges instead of a soft ~20 % modulation.
- **Named evidence.** Survey: `eF2jZBNO9m` 12-05 21:25:48, `F6b0wktRxK` 05:14:13,
  `5RmHEJUrmz` 05:15:12 (`dec-survey-class-map.md` §2 - note `F6b0wktRxK` is classed BLACK-MASS in
  `issue-ranking.md` §4.1 and class B in the survey; both readings exist, see §4 caveats).
  Threshold-detailed: `1VEU6nIZkK` 12-20 00:46:43 (`docs/reports/screenshots/gta_sa_1VEU6nIZkK.md`
  artifact B: irregular dark mass, concrete visible through stipple holes, noisy dither fringe,
  streaks and holes like a badly sampled shadow mask, ~1/3 of the ground area).
  Vehicle skirts: `07epF1h8Fh` 00:46:17, `n9KwcwpAw3` 00:46:20, `Z0FUI2jFgy` 00:46:22,
  `MrjafttDD4` 00:46:31.
- **Measured pixels [M].** `MrjafttDD4`: skirt 156,500 px (7.55 %), 4 px transition.
  `n9KwcwpAw3`: two bands 60-110 px wide to frame bottom. `07epF1h8Fh`: left blob 76.9 % black,
  no alpha falloff. `Z0FUI2jFgy`: x520-1110, y768-930 polygonal, wraps tyres. All exactly (2,2,2)
  or pure black (`black-mass-consolidation.md` §2.2).
- **Log evidence [V].** `[ShadowState] shadow_state` device-vs-driver drift `0x200/0x300/0x400`
  at the stencil sites (19 lines per run, 10 s throttle); `bld_shadow_in/out` drift `0x100400`
  (ZWRITE + alpha-test-enable) 29x; `[FlushDraw3L]` device blend=0 lines exist but only on Im2D
  batches in the 02:28 session; `[SV-IN] entered=0` everywhere; `SP_ShadowDecal` is applied
  only around the decal pass and only when the contract is on (`shadowContract.cpp:522-533`).
- **Suspected mechanism.** The decal/composite draws opaque instead of blended. `Shadows_DecalOpacity`
  exists (`shadows.cpp:540`, `shadows.h:291`) but is **not wired** into `shadowContract.cpp`;
  `SP_ShadowDecal` now matches RAGE (ZFUNC ALWAYS, alpha test off, cull NONE,
  `statecontract.cpp:213-237`) but the contract was off in every capture until the 02:28 session;
  `ZFUNC=ALWAYS` removes depth rejection (`baseline-parity-windows.md` row 11 risk).
- **Owner file.** `src/render/shadowContract.cpp`, `src/render/shadows.cpp:540`, 
  `src/render/statecontract.cpp:213-237`.
- **Status: PROBED.** M2 (attached skirt drawn opaque) is proven; the composite-side fix is unwired.
- **Gap list.**
  1. `[SV-CMP]` printing `sr/ds/op` at the composite draw (`next-lanes.md` row 24).
  2. A decal A/B where the blob is softer, not opaque (B10 skirt) (`next-lanes.md` row 13).
  3. Site A `0x53E0C3 -> 0x708300` callee hook so the decal span actually installs 4/4
     (`next-lanes.md` row 12).
  4. A receipt that `Shadows_DecalOpacity` was called from the composite path.
  5. A post-fix capture of the dithered-edge blob class.

### C - block-grid mosaic squares/bands over sky + characters

- **Symptom.** Full-screen translucent grey block mosaic - axis-aligned squares/bands over sky and characters, scene still visible through it.
- **Named evidence.** `J9gQGTMFTK` 05:10:48, `p9cakHuEYo` 05:12:15, `X8I3siUPK6` 05:12:01,
  `3EM35nbGei` 05:12:31 (`dec-survey-class-map.md` §2). Older pair: `mvpGzagyoH` 12-20 21:17:50,
  `8WLsByjbke` 12-20 21:17:49 (`shadows-master.md` §1 class B; `black-mass-consolidation.md` §2.3).
  Note: `J9gQGTMFTK` is CORONA-HALO (glow squares on CJ's torso) in `issue-ranking.md` §4.1 and
  BLOCK-GRID here - the same file carries two labels.
- **Measured pixels [M].** `mvpGzagyoH`/`8WLsByjbke`: blocks (5,5,5)-(7,7,7), cell ~12.5 px,
  translucent overlay, scene visible (`black-mass-consolidation.md` §2.3).
- **Log evidence.** `[PostFX-REPORT]` line (177x in the 02:28 session: filter=7 pipeline=4,
  pRasFB 2048x2048 vs camRas 1920x1080, smaa=1, normalBuf=0); `[SMAA-DIAG]` per-pass rasters;
  `[Radiosity*]` receipt family. No receipt yet names the mosaic itself.
- **Suspected mechanism.** A postfx low-res buffer sampled at full-screen block granularity -
  `Radiosity_VCS` low-res path (`postfx.cpp:1338-1450`) or `UpdateFrontBuffer`
  (`:1246-1320`); alternatively sampler addressing (device WRAP while the RW cache believes
  CLAMP) or a projection/UV-scale leak - DP-4, medium confidence for the mosaic
  (`shadows-master.md` §3).
- **Owner file.** `src/render/postfx.cpp`, `src/render/buildingPipe.cpp` (sampler reset),
  `src/render/waterPipe.cpp` / `vehiclePipe.cpp` (raw sampler writes).
- **Status: OPEN.** The bisect sheet exists (`grainEnable` -> `radiosityEnable` -> `ssaoEnable`
  -> `smaaEnable`) and has not been run against the Dec 23 frames.
- **Gap list.**
  1. One frame per lever at the same corner, with the matching `[Radiosity*]`/`[SMAASum]` receipt.
  2. Force `D3DSAMP_ADDRESSU/V = CLAMP` after the world phase and re-shoot (DP-4).
  3. Confirmation the Dec 23 recurrence is the same class as the 12-20 pair (`next-lanes.md` row 47).

### D - white/gray overexposed frames

- **Symptom.** Whole frame blown to white or flat grey.
- **Named evidence.** `q03ltsoOtM` 05:11:17, `43mupI1nq2` 05:11:15
  (`dec-survey-class-map.md` §2).
- **Log evidence [V]** (`whiteframe-analysis.md`). Two `[WhiteFrame]` events in 13 logs:
  - run 020418, 01:45:26: `out p99=0.992 mean=0.978 clip=95.2% in p99=-1.000`,
    `exp=0.405 lut=2 sceneLuma=0.544 cutscene=0`.
  - run 060424, 05:09:49: identical except `mean=0.970 clip=94.4%`.
  - 19 `[Tonemap] cutscene exposure clamp` events, none on the white frame itself; `[BloomInfo]`
    is 0 in every log (the deployed binary does not emit it).
  - Cross-link [INF]: log archives are named for their rotation time (020418 covers
    01:40:37-02:04:18 per `last30min-batch.md`), so 05:09:49 sits 5 s before the burst's first
    capture (05:09:54) and 01:45:26 sits ~4 s before the 01:45:30-33 captures. The two class-D
    captures at 05:11:15/17 are ~90 s later and carry no `[WhiteFrame]` line - their white is a
    visual read only [U].
- **Suspected mechanism.** Out-of-range HDR reaching the tonemap: `exp=0.405`, `lut=2` (ACES 2.0)
  maps a 1.0 input to ~0.65, so `p99=0.992` requires a pre-tonemap input ~2.4. Ranked: (1) bloom
  chain carrying hot/garbage HDR (mips were freshly created on the frame), (2) bloom additive
  composite, (3) game fade, (4) tonemap over-exposure - **excluded** (`exp<1`, clamp not engaged).
- **Owner file.** `src/render/postfx.cpp` (`[WhiteFrame]`, `TonemapPass`, `DrawBloom`),
  `src/render/postfx_receipts.cpp`.
- **Status: PROBED.**
- **Gap list.**
  1. A real `in p99/mean/clip` sample from the same RT at the tonemap draw (today `in p99=-1`).
  2. A `bloomMipsCreated` flag per frame.
  3. A `[BloomInfo]` receipt in the deployed binary (does not exist).
  4. Per-capture correlation: a `[WhiteFrame]` line within +-3 s of a class-D capture.

### E - flat colored squares instead of radial corona glows + giant yellow cones/triangles

- **Symptom.** Corona/light sprites draw as flat opaque squares (no radial falloff); point-light
  cones draw as giant solid yellow/blue/brown shapes; occasional giant yellow triangles.
- **Named evidence.** Survey: `cb4hGPWHRW` 05:13:17, `N3xcqVYG6R` 05:13:15, `CFXaWDcfPn` 06:18:45
  (`dec-survey-class-map.md` §2). Glow squares on a ped: `J9gQGTMFTK` 05:10:48 (row of glow
  squares across CJ's torso by the Liquor Mart sign, `issue-ranking.md` §4.1). Red glow
  `M56SsFacRh` 05:09:54. Screen-sized glow `BJI7cNgNy1` 12-20 19:26:06. Blue/purple cones
  `qvtvBS82Vz` 19:27:15, `5gMA1xSLZn` 21:13:49, `sDqH8Mb875` 21:13:58, `PGuhoYpRq8`
  23:46:31 (same cone in yellow). Black+glow fixtures: `zJ634uJb3C` 12-20 01:17:33,
  `SGO64ERZjY` 01:17:31, `4P19UGBF5c` 01:17:28. Best street-lamp frame: `7JlJLKHThS` 19:26:49;
  best vehicle-light frame: `5GcgiqryX4` 19:26:46 (`corona-master.md` §1).
- **Measured pixels [M].** 56 flat quads in one frame; 10+ repeat captures of the CJ-house cone;
  oversized glow blobs with no fixture and no falloff (`corona-master.md` §1).
- **Log evidence [V].** `[CoronaShield] additive drift (forced)` x12 in the 02:28 session (9x
  `was src=5 dst=6`, 3x `was src=2 dst=2`); `[CoronaBlend] dev blend=1 src=2 dst=2` 88/88 lines;
  `[CoronaSrc]` **0 lines** although the receipt exists (`coronaShield.cpp:717-827`);
  `[ConeReceipt]` never exercised (`corona-master.md` §4 O6). `[SpriteDepthFix]` 28 lines
  (`log-mining-0231.md`).
- **Suspected mechanism.** Bound `s0` raster at the corona flush NULL/1x1 or with no radial alpha;
  additive ONE/ONE over a non-premultiplied sprite texture; cone has no per-draw wrapper at all
  (`0x700817` is unwrapped by construction); alpha-test ref 100 circulating while the device holds
  ref 1; ztest/zfunc at cone draws (now forced in code). The triangle sub-symptom has no receipt -
  the nearest hypothesis is a collapsed sprite/particle quad or the depth prepass
  (`next-lanes.md` row 51, `[INF]`).
- **Owner file.** `src/render/coronaShield.cpp` (point light `:1048-1219`, corona `:1234-1382`),
  `src/render/corona_draw.cpp`, `corona_state.cpp`, `corona_window.cpp`, `src/core/main.cpp:1684-1788`
  (colour wrapper), `src/core/main_lights.cpp`.
- **Status: FIXED-UNVERIFIED** for the 13 code-fixed items in `corona-master.md` §3 - and
  **"no post-fix capture of a soft cone exists in the corpus"** there. The class is still OPEN for
  O1-O13 (cone softness unverified, black-quad O9 partial, triangle unattributed).
- **Gap list.**
  1. A post-fix capture at the Grove lamp/interior cone with `[PtLightCol]` rim alpha < 1 and
     `[FlushDraw] diffA` spread.
  2. A frame where `[CoronaSrc]` and `[ConeReceipt]` actually fire.
  3. The A-F cone variant sheet verdict (`corona-master.md` §5).
  4. Receipt naming quad bbox/vertex count per source, to split square vs triangle
     (`next-lanes.md` row 52).

### F - black point-light cones under streetlamps ("lights projecting black")

- **Symptom.** Streetlamp point-light cones render as solid black shapes - the light projects
  black instead of additive glow.
- **Named evidence.** `5ru2fl4jxI` 12-10 03:50:27 (`dec-survey-class-map.md` §2). 10+ repeat
  captures of the CJ-house ceiling cone and Grove lamp cones exist but are not individually named
  in the read material (`corona-master.md` §1).
- **Log evidence.** The cone path is the only one with no wrapper: `CPointLights::Render`
  (`0x7002D0`) calls the sprite primitive directly at `0x700817` for `type==1` - [EXE]-verified
  (`corona-master.md` §2 fact 1). `[PtLightWin]` enter/exit depth receipts exist
  (`log-mining-0231.md` §4); no `[ConeReceipt]` has ever fired.
- **Suspected mechanism.** Same cone chain as E: additive pair and alpha-test bundle at the draw,
  body block as the only control, plus a depth angle - a cone quad at the lamp origin can be
  depth-tested against stale prepass depth (`[CoronaDepth]` read-back exists, `corona_draw.cpp:20`).
- **Owner file.** `src/render/corona_window.cpp`, `corona_state.cpp`, `corona_draw.cpp`,
  `coronaShield.cpp:211-425`, `src/render/depthPrepass.cpp`, `src/core/main_lights.cpp`.
- **Status: PROBED.** Chain documented end-to-end; no receipt at the cone draw.
- **Gap list.**
  1. `[ConeReceipt]` fired with a fog cone on screen (proves the body block ran).
  2. `[CoronaDepth]` read-back on a streetlamp frame plus A/B `depthPrepassEnable=0`.
  3. The A-F cone variant sheet with `[FlushDraw]`/`[CoronaDraw]` pre/post.
  4. `[PtLightCol] col/raw/sat` on a black cone.

### G - magenta/pink foliage

- **Symptom.** Palm canopies and ground strips render magenta/pink.
- **Named evidence.** `otO7hajGd0` 12-23 06:29:10 (`dec-survey-class-map.md` §2). Adjacent (not
  foliage): a magenta/pink triangle at ~x1560,y360 in `fVfQVsWAvp` 12-20 23:50:50, described as
  untextured geometry in `blue-A-captures.md:114`.
- **Log evidence.** None specific; the `[BldTex]` receipt family would name the material but has
  not been correlated with a magenta capture.
- **Suspected mechanism [INF].** A palm that fails the texalpha classification or loses its
  stage-0 bind renders with the alpha-test bundle wrong; magenta is the classic
  unbound/missing-texture signal (`next-lanes.md` rows 55-56; same family as FOLIAGE,
  `issue-ranking.md` §1 #14). For ground strips: texdb miss or stage-0 bind with no raster.
- **Owner file.** `src/render/buildingPipe.cpp` (`GetTreeAlphaPS` `:44-46`, `bldSetTexture` `:481`,
  `:286-320`), `src/render/texalpha.cpp`, `transparency.cpp`, `PC_PlantsMgr.cpp`, `treeWind.cpp`,
  `src/extras/texdb.cpp:120-152`, `bld_material.cpp`.
- **Status: OPEN.** No owning lane existed until rows 55/56 were appended; no receipt has been
  collected for a magenta frame.
- **Gap list.**
  1. `[BldTex]`/texalpha verdict for the palm material names (texture + chosen class).
  2. The actual bound texture identity for the magenta palm and the ground strip.
  3. A neutral textured fallback A/B where the palm silhouette returns.

### H - flat yellow mission markers

- **Symptom.** Mission markers render as flat yellow fills, no shading.
- **Named evidence.** `LHC0UwSC0g` 12-01 12:14:18 (`dec-survey-class-map.md` §2 - the same file
  is counted in A). No other named capture.
- **Log evidence.** None specific. The white square `R` marker seen in `LtT1fVC7rx`/`umyBmeYzTv`
  analyses is the radar blip, not the world marker.
- **Suspected mechanism [INF].** Markers are alpha-blended game sprites; a grade/colour-filter
  stage lifting saturated colours, or a blend/alpha-ref/depth state, flattens them
  (`next-lanes.md` rows 57-58).
- **Owner file.** `src/render/postfx.cpp` (`ColourFilter_switch`, `PostGrade`),
  `src/render/transparency.cpp`, `zstate.cpp`, `depthPrepass.cpp`, `spriteWindow.cpp`.
- **Status: OPEN.** Ownership ambiguous (only if markers are corona draws would rows 28/29 apply
  - unconfirmed).
- **Gap list.**
  1. A frame with the marker plus `[PostFX-REPORT]` constants and a state probe at the marker draw.
  2. A/B `colorFilter=LEGACY`.
  3. Whether mission markers are corona flushes at all (decides the owning row).

### I - low FPS (3-34)

- **Symptom.** Frame rate far below the reference family. Dispatch range 3-34; named readings:
  **3 FPS** (`F6b0wktRxK` 05:14:13), 26 FPS (`5RmHEJUrmz` 05:15:12), 37 FPS
  (`J9gQGTMFTK` 05:10:48) (`issue-ranking.md` §4.1); 16-27 fps in the 12-21 02:31 batch
  (`issue-ranking.md` §1 #16); 9-12 FPS in the Tenpenny cutscene vs 95-140 open world
  (`perf-ranking.md:4`); the only measured regression pair is ~7.7 vs 23.8 fps, unattributed
  (`veg-O5-perf.md` §1 #8, §3).
- **Named evidence.** `F6b0wktRxK` is the worst frame in the corpus - ~8x below the 23.8 fps
  reference family (`issue-ranking.md` §4.1).
- **Log evidence [V].** The instrumented postfx averages **0.005 ms/frame** in the cutscene - it
  cannot explain 9-12 FPS (`perf-ranking.md:18`). `UpdateFrontBuffer` does "7 copies, 4
  coalesced" per filter switch (`perf-ranking.md:81`). `bld_receipts.cpp:823-831` documents that
  the old `[BldBlack]` probe emitted 79.5k-134k lines per run and **"flooded the log (and FPS)"**;
  the probe is now 4 lines per pipe per process plus one per 2 s window. Whether receipt volume
  explains any named low-FPS frame is [U].
- **Suspected mechanism.** Root cause **not found** (`docs/MASTER-TODO.md:32`). The cost is
  outside the PERF scopes: colour filter, modern tonemap, SMAA, chromatic aberration, film grain,
  SSS blur, `UpdateFrontBuffer` copies, scene/skinning work, or the GPU (`perf-ranking.md:81`).
- **Owner file.** No owning lane (`dec-survey-class-map.md` §3 gap 2). Instruments live in
  `src/core/debugmenu_ui.cpp:5544-5558` (FPS overlay), `src/core/diagnostics.cpp`,
  `src/render/postfx.cpp`.
- **Status: OPEN.** No perf lane exists in the queue (`next-lanes.md` rows 59-60 are the newest additions).
- **Gap list.**
  1. Per-frame timing buckets around filter switch / tonemap / SMAA / `UpdateFrontBuffer` on the
     3 FPS frame; one bucket must account for the majority of frame time.
  2. Copy count and ms per copy per frame.
  3. GPU timing of the uninstrumented passes.
  4. Build stamp + INI for the 3 FPS frame (none attached today).

---

## 2. Crosswalk: dispatch letters, older class names, queue rows

| Letter | `issue-ranking.md` §1 class | Secondary names | `next-lanes.md` rows |
|---|---|---|---|
| A | #1 BLACK-MASS (M1), #4 NIGHT-CRUSH (M3) when the frame is night-black | SKY-STATE for `jtuQZNUql1` | 10, 14, 41-43 |
| B | #3 SHADOW-DECAL (M2), #2 SHADOW-VOLUME | STATE-DRIFT (Z drift) | 11-13, 44, 45 |
| C | #15 BLOCK-GRID | AA-BANDING (banding variant) | 15, 46, 47 |
| D | (no class; WhiteFrame is outside `issue-ranking`'s 17) | - | 31, 48, 49 |
| E | #8 CORONA-HALO, #11 STRAY-FRAG for the triangles | - | 28, 29, 50-52 |
| F | #8 CORONA-HALO (cone sub-family) | - | 29, 53, 54 |
| G | #14 FOLIAGE, #10 TEXDB-MISS | - | 34, 55, 56 |
| H | #8 CORONA-HALO only if markers are corona draws | - | 57, 58 |
| I | #16 PERF | - | 59, 60 |

## 3. Adjacent classes seen in the same corpus but outside A-I

Listed so the register is complete without double-counting; one line each, all still OPEN at class
level unless stated (`issue-ranking.md` §1 has the full table).

| Class | Named anchor | State |
|---|---|---|
| NIGHT-CRUSH (M3) | `zYUWfgpIXr`, `ZcRJDZYu44`, `OnR6R3j3dI`, `0ID0I4ITfl`, `5TwDYTpc2j` (12-20 19:25-19:27 near-black frames) | OPEN; `[PBR-Ambient] raw=0`, `[Tonemap] amb=0`; next step drop the `SkyLuminance()` early-out (`pipelinecommon.cpp:264-274`) |
| SKY-STATE | `jtuQZNUql1` 12-21 00:46:24 (world missing behind clip lines y=411/471, stale rect) | PROBED; needs DS/viewport dump at first world draw |
| PED-WHITE | 14/57 in `pedwhite-master` scan; `TFBi0pHUMw`; not reproduced in 3 interiors | OPEN; 9 patches applied, peds still white (`chars.cpp:924`, `:1527-1534`) |
| VEH-PAINT | `085ndh4Vj8` 12-22 03:13:54 is the decal-correct control; `M56SsFacRh`, taxi | OPEN; `vehPrelightFallback` clamp (`vehiclePipe.cpp:1746-1748`) |
| WATER | Dec 4/5/10 shoreline frames | OPEN; first step log depth-copy validity |
| TEXDB-MISS | 12-21 17:53 crashbatch frame | OPEN; per-material `[BldTex]` |
| STRAY-FRAG | `gta_sa_...` shard families (B3/B8) | OPEN; no named receipt in this lane |
| STATE-DRIFT | `[FlushDraw3L]`, `[ShadowState]`, `[BUILDING] ZWRITE desynced` | PROBED; device vs RW vs driver layers split |
| HUD-RADAR | S9 D6, crashbatch-1 #8 | OPEN |
| AA-BANDING | S7 D5, crashbatch-1 #7 | OPEN; SMAA temporal pass never runs (`velocityTex=00000000`) |

## 4. Tally

| Status | Classes | Which |
|---|---|---|
| OPEN | 4 | C, G, H, I |
| PROBED | 4 | A, B, D, F |
| FIXED-UNVERIFIED | 1 | E (13 landed code fixes, zero post-fix captures; its O1-O13 remain open) |
| **Total A-I** | **9** | |

Broad-sense open (OPEN + PROBED) = **8**; fixed-unverified = **1**; fully verified fixed = **0**.

## 5. Receipts that would move the most classes

Ordered by classes touched per run (`shadows-master.md` §4, `black-mass-consolidation.md` §4,
`next-lanes.md` rows 10-31):

1. **The three-run black-mass matrix** (baseline / `BUILDING_PS2` / `stencilShadows=0`) - decides A
   and reclassifies B.
2. **`[SV-CMP]` + composite blend pin** - decides B; feeds E/F (composite inside the same span).
3. **The BLOCK-GRID lever sheet** - closes C in one session.
4. **The real tonemap input histogram** - splits D's bloom carrier from tonemap origin.
5. **Corona `s0` raster log + the A-F cone variant sheet** - E and F together.
6. **`[BldTex]` per-material log** - G, H (if markers are sprites) and TEXDB-MISS.
7. **Per-frame FPS buckets** - I, the only class with no owning lane.

## 6. Caveats

- Classes co-occur in one frame (a single capture can be A + B + I). Counts are per class, not exclusive.
- One file can carry two labels: `LHC0UwSC0g` (A and H), `J9gQGTMFTK` (C in the survey, E in
  `issue-ranking`), `F6b0wktRxK` (A in `issue-ranking`, B in the survey). The labels are kept as
  each source assigned them; the register does not overrule a source without a receipt.
- `(2,2,2)` is the grade's black floor and appears on building masses, vehicle skirts and backdrop
  quads in the same frame - colour alone cannot discriminate classes (`black-mass-consolidation.md` §1.5).
- Most captures carry no build stamp and no log slice; only the 02:28-02:31 and Dec 23 05:07-05:17
  sessions have per-capture log windows (`black-mass-log-reconciliation.md`,
  `last30min-batch.md`).
- Severities and statuses are those the sources assigned; nothing here was re-tested in-game.

objective | Build the definitive register of every defect class in the Dec ShareX screenshot corpus (A-I plus crosswalk) with symptom, evidence, mechanism, owner, status and missing receipts | findings: 9 classes; 4 OPEN (C, G, H, I), 4 PROBED (A, B, D, F), 1 FIXED-UNVERIFIED (E - 13 code fixes, 0 post-fix captures); broad-sense open 8 vs fixed-unverified 1; corpus on disk is 1084 not the dispatched 1094 (10 unresolved); A's mechanism is M1-family still undecided (building output vs stencil volume); B's composite opacity helper is unwired; G and I were unowned | file:line evidence: `src/render/buildingPipe.cpp:2847,4142`; `src/render/bld_receipts.cpp:817-831`; `src/render/shadows.cpp:540`; `src/render/statecontract.cpp:213-237,250-289`; `src/render/shadowContract.cpp:522-533,997`; `src/render/postfx.cpp:1338-1450,1246-1320`; `src/render/coronaShield.cpp:1048-1219`; `src/core/debugmenu_ui.cpp:5544-5558`; `docs/MASTER-TODO.md:32`; `docs/plans/next-lanes.md:53-195` | status: docs written, no code or source changed

Fix type: docs | Duration: 17:23-18:14 | Files: docs/reports/screenshot-issues-register.md
