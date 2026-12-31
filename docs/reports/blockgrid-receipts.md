# Block-grid mosaic (class C) - Dec 23 05:10-05:12 receipts and mechanism ranking

Date: 2026-12-23 · Lane: doc-writer (only this file written)
Project: `C:\Dev\shaisse_hub\skygfx_plus`
Captures under test (from `dec-survey-class-map.md:68`, `screenshot-issues-register.md:173`):
`gta_sa_J9gQGTMFTK.png` 05:10:48, `gta_sa_X8I3siUPK6.png` 05:12:01,
`gta_sa_p9cakHuEYo.jpg` 05:12:15, `gta_sa_3EM35nbGei.jpg` 05:12:31.
Symptom (register §C): rows of flat coloured blocky squares / mosaic bands (orange/white/red/green)
over sky and characters; older pair measured cell ~12.5 px, translucent grey, scene visible
(`screenshot-issues-register.md:178-179`). `J9gQGTMFTK` is CORONA-HALO in `issue-ranking.md:162`
and BLOCK-GRID in the survey - the same file carries two labels (`:176-177`).

Tags: [V] verified in log/INI/source, [M] measured elsewhere in the docs, [INF] inference.

Sources read: `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-23_060424.log` (204,403,710 bytes;
all `[05:10:xx]`-`[05:12:xx]` timestamped lines extracted, 284,702 lines; whole-file tag counts
below), `skygfx.ini` (mtime 06:12:20) and its `bak_edgesmooth_20261223_061220`,
`src/render/postfx.cpp`, `src/render/postfx_temporal.cpp`, `src/render/bld_material.cpp`,
`src/render/buildingPipe.cpp`, `src/render/SMAA.cpp`, `src/render/corona*.cpp`,
`src/render/spriteFlushShield.cpp`, `src/render/envmap.cpp`, `src/core/main_config.cpp`,
`src/core/main.cpp`, `src/core/main_scene.cpp`, `src/postfx_temporal`, `shaders/ps/SMAA_*.hlsl`,
`shaders/ps/radiosityPS.hlsl`; docs `dec-survey-class-map.md`, `screenshot-issues-register.md`,
`issue-ranking.md`, `blockgrid-bisect-runsheet.md`, `corona-master.md`.

---

## 0. Answer in one line

**No receipt in the 05:09-05:17 run names the mosaic itself, and no `blockgrid`-class debug
switch exists in the INI or config.** The run did emit two receipts the 06:18 runsheet did not
report: `[GridProbe] ibl_capture tex=480x270 ... quad=480x270 scissor(raw)=0 camRas=1920x1080`
(18x incl. 05:10:45.002, 05:12:15.254) and `[IblSamp] s3 min=2 mag=2 mip=2 addr=3/3
(was min=2 mag=2 mip=0 addr=1/1)` (18x), i.e. the s3 IBL probe is an exact **quarter-res
(1/4 linear) 480x270 target magnified over the 1920x1080 screen**, and its live sampler is
still WRAP + MIPFILTER=NONE before each guard write. That is the only low-res buffer in this
window whose receipt matches "flat blocks"; the bloom pyramid mip0 (960x540, half-res,
`[FX] Bloom enable: mips=4`) and the 1024x1024 sky sphere capture are the other low-res
targets, and the radiosity work buffer is full front-buffer size (2048x2048), not a grid.
`J9gQGTMFTK`'s second label (CORONA-HALO) plus `[FlushDraw] nv=84 ni=126` at 05:10:48.037 and
`[SpriteDepthFix] CCoronas_exit` at 05:10:48.039 keep the corona/sprite-flush batch as a
co-equal carrier for the over-character squares.

---

## 1. Run, config and clock alignment [V]

- Session: `[05:07:27.171] [SESSION] === skygfx run 2026-12-23 05:07:27 pid=6672`, build
  `DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)`. Log spans 05:07:27-05:17:27.
  *(HEAD is `24d911a`; the deployed binary predates it. Code line numbers below are the
  current tree, not the binary.)*
- First `[PostFX-REPORT] frame=1` at `[05:09:25.107]`. The captures (05:10:48, 05:12:01-31)
  are ~80 s - 3 min into this run.
- Screenshot files themselves are **not on disk** (searched game dir, repo, Pictures, Downloads,
  Desktop, temp). Pixel claims are the older pair's from the register, not re-measured here.
- `skygfx.ini` mtime is **06:12:20, after this run**; diff against
  `skygfx.ini.bak_edgesmooth_20261223_061220` is only `edgeSmooth`/`edgeSmoothStrength`.
  The 05:09 config values are therefore taken from receipts, not from the file:
  - INI today: `bloomEnable=1`, `bloomIntensity=.802`, `bloomQuality=2`, `bloomThreshold=1.096`
    (`:60-63`); `smaaEnable=1` (`:233`); `ssaoEnable=0` (`:239`); `radiosity=Shader` (`:212`),
    `radiosityEnable=1` (`:215`), `radiosityFilterPasses=2` (`:216`), `radiosityIntensity=35`
    (`:217`), `radiosityRenderPasses=4` (`:218`); `grainEnable=1`/`grainIntensity=.066`
    (`:134,136`); `motionBlurEnable=1` (`:177`); `velocityBufferEnable=1` (`:301`);
    `postfxDumpDebug=0` (`:204`).
  - Receipts at 05:10-05:12: `filter=8 pipeline=0 smaa=1 ssao=0 motionBlur=0` (18x
    `[PostFX] ColourFilter_switch`) - **motionBlur=0 contradicts today's INI key `=1`**, so the
    06:12 file cannot be assumed identical to the 05:09 file. Bloom numbers agree
    (`mips=4 threshold=1.10 intensity=0.80`, 11x `[FX] Bloom enable`), as do radiosity
    `passes=2 int=35` and `smaa=1`/`SSAO=0`.

---

## 2. Window tag inventory [V]

Whole file (`skygfx_dbg_2026-12-23_060424.log`): `[RadiosityFlush]` 91,104, `[SMAA]` 14,592,
`[Velocity]` 11,634, `[SSAO]` 11,634, `[CopyDepth]` 11,634, `[Tonemap]` 11,410,
`[PostFX-REPORT]` 928, `[SMAA-DIAG]` 506, `[CoronaDepthExit]` 476, `[CoronaBlend]` 476,
`[CoronaShield]` 60. **`[BloomInfo]` 0, `[WhiteFrame]` 0** in the whole file.

Timestamped lines 05:10:00-05:12:59 (284,702): `[BldIblSamp]` 165,834; `[TACveh]` 43,502;
`[WallDepth]` 25,220; `[BldBlack]` 18,664; `[CamSwap]` 7,747; `[PBRConst]` 4,236;
`[BldDedup]` 3,865; `[VehiclePBR]` 2,872; `[PostFX]` 238; `[PostFX-REPORT]` 173;
`[SMAA-DIAG]` 90; `[SMAA]` 36; `[PF]` 36; `[GridProbe]` 18; `[IblSamp]` 18;
`[BldMatSamp]` 3; `[Tonemap]` 2; `[CoronaBlend]` 88; `[CoronaDepthExit]` 88; `[CoronaShield]` 3;
`[SpriteDepthFix]` 23; `[FlushDraw]` 57; `[SkyRT]` 126; `[EnvMap]` 96.
**Zero hits in window: `[BloomInfo]`, `[WhiteFrame]`, `[FBWP]`, `[BldBisect]`, `[BldPS]`,
`[VehIV]`.** (`[RadiosityFlush]`/`[Radiosity1]`/`[SSAO]`/`[CopyDepth]`/`[Velocity]` print as
un-timestamped `[SEQ n FRAME m] PERF ...` lines; they are PERF-scope only, as in the runsheet.)

---

## 3. Receipts that constrain the cell size [V]

| Buffer / target | Receipt (time, count) | Dimensions | Implied screen cell | Matches "block" symptom? |
|---|---|---|---|---|
| **IBL probe s3** | `[GridProbe] ibl_capture tex=480x270 fmt=113 viewport=480x270 quad=480x270 scissor(raw)=0 camRas=1920x1080` (18x, 10 s throttle; 05:10:45.002, 05:12:15.254); `[IblSamp] s3 min=2 mag=2 mip=2 addr=3/3 (was min=2 mag=2 mip=0 addr=1/1)` (18x; 05:10:06.692, 05:10:46.706) | **480x270 = 1920/4 x 1080/4** (exact 1/4 linear) | 4x4 px per probe texel POINT; ~12 px if UV scale is off by ~3x | **Yes** - flat sky/probe texels; the only 1/4-res target; cells coloured by probe content (sky orange/white/blue) |
| Bloom mip pyramid | `[FX] Bloom enable: mips=4 threshold=1.10 intensity=0.80` (11x); `[FX] pass->RT fx_bloom_extract: ... dst=1EB77DF8 960x540` (11x); `[FX] pass->RT fx_bloom_down sampler capture != WRAP/LINEAR (restored): s0 u=3 v=3 min=2 mag=2 | s1 u=1 v=1 min=2 mag=2` (10x; one `s0 min=3 mag=3`) | mip0 **960x540 (half)**, then 480x270, 240x135, 120x67 | 2x2 px cells at mip0, additively blended | Soft glow, not flat opaque blocks; CPU-readback clamp keeps saturated frames out |
| Sky sphere map | `[SkyRT] sphere.entry` 88x / `sphere.exit` 31x / `water.draw` 7x in window (entry every ~2 s, e.g. 05:10:46.497, 05:10:48.661, 05:12:12.917; exit 05:12:14.206); `[EnvMap] sphere.luma capture luma avg=103 max=160 (64 samples of 1024x1024 fmt=22)` (95x) | 1024x1024, env-only | n/a (reflection content) | Only if entry/exit imbalance leaves a stale/mis-sized reflection - 57 unmatched entries in window |
| Radiosity work buffer | `[PostFX] Radiosity: ff=1 vcs=0 doRad=1 mode=1 int=35 limit=120 passes=2 debug=0` (18x) | full front-buffer **2048x2048** (source: resize check against `pRasterFrontBuffer`), blur radius `1<<2 * 1920/640 = 12` px | none (full-res blur, not a grid) | **No** by itself; debug=0 excludes the `m_bRadiosityDebug` replace path |
| SMAA edge/blend | `[SMAA-DIAG] PRE-PASS: drawBuf=080BF0C8(1920x1080) pRFB=080C0B40(1920x1080) RT0=1B76AEC8 cam=080BC09C`; `Pass1 ... searchSteps=16` (90 lines, 10 s throttle; 05:10:45.266, 05:12:15.711) | camera res | 1 px | **No**; `[SMAA] Pass3 skipped: motion vectors unavailable (velEnable=1 velTex=00000000 produced=0)` 18x |
| Front buffer vs camera | `[PostFX-REPORT] ... pRasFB=080C0B40(2048x2048) camRas=080BF0C8(1920x1080) ... SSAO=0 smaa=1 normalBuf=0 pipeChain=0` (173/173 lines identical) | 2048² vs 1920x1080 | copy/scale band only | **No** direct cell; amplifier only |
| Corona/sprite flushes | `[CoronaBlend] dev blend=1 src=2 dst=2` (88x); `[CoronaShield] additive drift (forced), was src=2 dst=2 blend=0 op=1 zw=0 atest=1 ztest=1->1` (3x); `[SpriteDepthFix] CCoronas_exit depth drift (dev zen=1 zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL` (23x); `[FlushDraw] prim=3 nv=84 ni=126 batch=21 ... blend=1 src=5 dst=6 op=1 zw=0 zen=1 zf=4 ... s0(cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0) diffA=[0..255]` (05:10:48.037) | quad batches | n/a (geometry) | **Yes** for rows of flat-coloured squares; 84 verts = 28 quads in one flush at the `J9gQGTMFTK` timestamp |

Sampler-guard receipts (all `[BldIblSamp]`, deduped per distinct pre-state, so **counts are
draw-call counts**, not frames): top pre-states are `s1 min=2 mag=2 mip=2 addr=3/3 wrote=0`
(60,467), `s1 min=3 mag=3 mip=2 addr=3/3 wrote=1` (47,654 - ANISOTROPIC fixed to LINEAR),
`s1 min=2 mag=2 mip=0 addr=3/3 wrote=1` (19,257 - MIPFILTER NONE fixed to LINEAR),
`s2 min=2 mag=2 mip=2 addr=3/3 wrote=0` (11,971), `s1 min=2 mag=2 mip=2 addr=1/1 wrote=0`
(11,073 - WRAP left as-is when clampAddr=false), `s2 min=3 mag=3 mip=2 wrote=1` (7,460),
`s2 min=1 mag=1 mip=2 wrote=1` (4,511). There is **no `[BldIblSamp] ibl` line** (count 0): the
s3 guard's receipt is the separate `[IblSamp]` line above, which shows s3 reverting to
WRAP + MIPFILTER=NONE before the guard on every sampled frame.
`[BldMatSamp]` (3x) shows stage-0 `rooftoprd128 levels=8 was min=3 mag=3 mip=2 -> mip=2 wrote=0`
and `stormdrain1_nt levels=10 was min=2 mag=2 mip=2 -> mip=2 wrote=0`: the stage-0 mip guard
only writes when MIN and MAG are LINEAR, so anisotropic/POINT stage-0 textures keep POINT mip
selection.

---

## 4. Mechanisms, ranked [V]+[INF]

### M1 - IBL probe s3 (480x270, exact quarter-res) magnified at the wrong filter/UV scale

- **Evidence.** `[GridProbe]` confirms the capture target is 480x270 with matching viewport and
  quad, `scissor(raw)=0`, `camRas=1920x1080`. `[IblSamp]` shows the live s3 tuple at bind time
  is WRAP (`addr=1/1`) with MIPFILTER NONE (`mip=0`), corrected to LINEAR/CLAMP by the guard.
  The source comment already names this exact failure mode: "s3 carries the IBL capture: a tiny
  probe (~480x270) stretched across the whole screen ... Sampled with POINT filtering, every
  screen pixel snaps to one texel of the source - the hard block grid whose cell size equals
  the probe texel size - and WRAP folds the probe edges" (`bld_material.cpp:54-63`), and
  `postfx.cpp:8847-8852`: "a scissor rect left enabled ... clips the full-screen sky quad to
  that rect while the rest of the IBL target keeps the PREVIOUS frame's content - which the
  PBR consumers then magnify (s3) into hard-edged axis-aligned blocks".
  `[BldIblSamp]` proves ANISO, MIPFILTER-NONE and WRAP tuples are still being observed at
  draw time on s1/s2, so a raw sampler write elsewhere in the frame is real.
- **Scale match.** 480x270 over 1920x1080 = 4x4 px cells at POINT; the measured older-pair cell
  is ~12.5 px [M], which is 480x270 sampled as if its UV metric were ~1/3 of the screen
  (=3.1 probe texels). A pure POINT 1:1 magnify gives 4 px, not 12.5 px - so M1 explains a
  fine mosaic directly, and the coarse 12.5 px cell only if a UV/metric mismatch is also
  present. Worth stating plainly: the cell-size arithmetic does not close on 480x270 alone.
- **Probe.** (a) Hold the corner; capture with the s3 probe bound and dump the 480x270 target
  content (compare against a 1x1 white / flat probe via the existing `BldBisect` variant 3 path,
  `buildingPipe.cpp:3095-3101`); (b) force `D3DSAMP_ADDRESSU/V=CLAMP`, `MIN/MAG/MIP=LINEAR`
  on s3 **after** every bind in the building walk (not only at the one guarded bind) and
  re-shoot; (c) set `bldEnvReflect` (or the IBL weight) to 0 for one run and see if the mosaic
  vanishes over sky/characters or only over buildings.
- **Candidate sites.** `src/render/bld_material.cpp:54-70` (mechanism comment),
  `:107-150` (`bldSamplerForceLinear`), `:318` (stage 1/2 guard call);
  `src/render/buildingPipe.cpp:3095-3115` (s3 bind + force);
  `src/render/postfx.cpp:8837` (`FxAssertRTSize(g_iblSurf, rtW, rtH, "ibl_capture_size")`),
  `:8845-8862` (`[GridProbe]`, scissor read/disable);
  `shaders/ps/VehiclePBR_Modern.hlsl:46,71,119,246,562` (s3 declare/bound contracts);
  `src/render/pipeline_ibl.cpp:22` (sampler bracket).

### M2 - Corona / point-light sprite batch into flat coloured squares (the over-character case)

- **Evidence.** `J9gQGTMFTK` (05:10:48) is CORONA-HALO in `issue-ranking.md:162` ("a row of glow
  squares paints across CJ's torso by the Liquor Mart sign"). In the same second the log shows
  `[05:10:48.037] [FlushDraw] prim=3 nv=84 ni=126 batch=21 ... blend=1 src=5 dst=6 op=1 zw=0
  zen=1 zf=4 atest=1 aref=100 ... diffA=[0..255]` (28 quads in one flush),
  `[05:10:48.039] [SpriteDepthFix] CCoronas_exit depth drift (dev zen=1 zfunc=8) - enforcing
  ZTEST=1 ZFUNC=LESSEQUAL`, and around the window `[CoronaBlend] dev blend=1 src=2 dst=2`
  (ONE/ONE additive) 88x, `[CoronaShield] additive drift (forced)` 3x. `corona-master.md:96`
  documents the matching failure class: "ONE/ONE additive ignores source alpha -> flat
  brown/yellow squares and cones". Orange/red/white/green flat cells fit additive/alpha sprite
  quads with a wrong texture or post-multiply much better than any low-res screen buffer, and
  sprites draw over both sky and characters.
- **Probe.** `corona-master.md` §5 variant sheet: `coronaBlendShield=0`, `spriteStateShield=0`,
  `effectsAlphaBlock=0` one at a time; read `[FlushDraw] nv/ni` and `[CoronaBlend]` /
  `[SpriteDepthFix]` per run. If the rows vanish with the shield off, the carrier is the
  sprite flush batch, not postfx.
- **Candidate sites.** `src/render/coronaShield.cpp:173-180,222,244,348-357,507,576,1163`;
  `src/render/corona_draw.cpp:36,155,171-174`; `src/render/corona_window.cpp:595`;
  `src/render/corona_state.cpp:240`; `src/render/spriteFlushShield.cpp:464`;
  `src/render/spriteflush_camera.cpp:42`.

### M3 - Bloom pyramid half-res mip sampled at the wrong sampler/UV

- **Evidence.** Bloom is on (`[PF] FX pre-tonemap group: SunShafts->DOF->Bloom (gates: 0/0/1)`,
  18x; `[FX] Bloom enable: mips=4 threshold=1.10 intensity=0.80`, 11x); mip0 is 960x540
  (`fx_bloom_extract ... 960x540`, 11x); 10x `[FX] pass->RT fx_bloom_down sampler capture !=
  WRAP/LINEAR (restored): s0 u=3 v=3 min=2 mag=2 | s1 u=1 v=1 min=2 mag=2` (one with `s0
  min=3 mag=3`). A CLAMP/ANISO tuple on the downsample and a restored-but-present mismatch is
  exactly the "sampled at wrong scale/UV" class in the brief. `[BloomInfo]` is 0 because it is
  cutscene-only and gated (source notes `postfxDumpDebug=0` in logged runs, `postfx.cpp:2949-2967`);
  `[WhiteFrame]` is 0 in the whole file.
- **Why lower than M1/M2.** Bloom is additive above threshold 1.10 (`bloomThreshold`), so it
  cannot paint flat orange/green cells on dark characters - only brighten saturated regions in
  mip-shaped (2x2..16x16 px) steps. It can explain blocky *bands* over sky, not opaque cells.
- **Probe.** `bloomEnable=0` single-key run (expect `[FX] Bloom enable` + `fx_bloom_extract/down/
  upsample/composite` absent, `[PF] ... gates: 0/0/0`); then `bloomQuality=0` to shrink the
  pyramid while bloom stays on; grep the `fx_bloom_down sampler capture` line count per run.
  If running with `postfxDumpDebug=1` for that run, `[BloomInfo]` and `[WhiteFrame]` also fire
  (need one cutscene frame for `[BloomInfo]`).
- **Candidate sites.** `src/render/postfx.cpp:5197-5220` (`FxEnsureBloomRTs`, `hw=w/2`, shifts),
  `:5437-5470` (sampler-capture receipt at `:5467`), `:5769-5815` (`DrawBloom`, `mips =
  bloomQuality+2`, `hw=w/2`, `[FX] Bloom enable` `:5811-5813`), `:5835` extract, `:5845`
  downsample, `:5855` upsample, `:5863` composite, `:6661` (`FxPostBloomInfoReceipt` gate),
  `:2949-2967` (BloomInfo body); `shaders/ps/BloomPyramid.hlsl`.

### M4 - Radiosity shader path composite/blur scale mismatch

- **Evidence.** `[PostFX] Radiosity: ff=1 vcs=0 doRad=1 mode=1 int=35 limit=120 passes=2
  debug=0` (18x). mode=1 is `Radiosity_shader`; vcs=0 keeps `Radiosity_VCS` off; debug=0 is the
  `m_bRadiosityDebug` replace path (`postfx.cpp:563,2485-2490`). Source comments name the
  hazard twice: the composite `c1` remap "maps the padded 2048² front buffer onto the screen
  quad ... deriving it from a transient camRas read ... would composite the radiosity buffer
  at the wrong scale/coords - a full-screen blocky mismatch" (`postfx.cpp:2207-2213`,
  `:2356-2360`), and the blur loop offsets by `1/pRasterFrontBuffer` width (2048) while the
  composite target is 1920x1080. `radiosityRenderPasses=4` in the INI drives 4 iterations on
  that work buffer.
- **Why lower.** The work buffer is created at `pRasterFrontBuffer->width/height`
  (`postfx.cpp:2185-2193`), i.e. 2048x2048 full-res - there is no downsampled radiosity grid
  in this path, so a coarse block grid cannot come from the buffer itself, only from a UV
  metric mismatch (which would show as banding, not discrete coloured cells). The runsheet's
  R2 lever remains the clean test.
- **Probe.** `radiosityEnable=0`: expect `[PostFX] Radiosity` 0, PERF `[RadiosityFlush]`/
  `[Radiosity1]` 0; if the mosaic persists, radiosity is not the carrier. Also check
  `[Radiosity] m_bRadiosityDebug` is 0 in any re-run.
- **Candidate sites.** `src/render/postfx.cpp:1621-1900` (`Radiosity_VCS`, off),
  `:2140-2157` (`RadiosityFlushToFrontBuffer`), `:2173-2206` (work buffer = front-buffer size),
  `:2207-2219` (screen dims comment), `:2258-2263` (`params[2] = 1<<filterPasses * drawW/640`),
  `:2355-2378` (`c1` remap), `:2381-2400` (additive composite + blend restore), `:2435-2530`
  (`RadiosityBody`, gates `:2441`, receipt `:2457-2459`, debug `:2485-2490`); `:2413`
  (`UpdateFrontBuffer`); `shaders/ps/radiosityPS.hlsl` (`xform` c1, `limit`, `passes`).

### M5 - SMAA full-res edge/blend + temporal fallback

- **Evidence.** `[SMAA-DIAG]` shows all SMAA rasters at 1920x1080 (`drawBuf`, `pRFB`, `RT0`),
  `searchSteps=16`, `EdgeMotionDepth=1`; `[SMAA] Pass3 skipped: motion vectors unavailable
  (velEnable=1 velTex=00000000 produced=0)` 18x, so the temporal resolve never runs and the
  spatial copy is what reaches the screen. Sub-texel offsets are pure multiples of
  `SMAA_RT_METRICS` compiled from `width/height` (`SMAA.cpp:114`; `SMAA_Edge.hlsl:32-37`,
  `SMAA_BlendWeight.hlsl:47-56`, `SMAA_BlendNeighbor.hlsl:33-35`), so a mis-sized metric would
  produce 1-2 px edge speckle, not 12 px cells. The trusted-screen guard
  (`postfx.cpp:10420-10434`) would bail on a transient camRas, so a wrong-size SMAA pool is
  receipted as absence, not silently rendered.
- **Probe.** `smaaEnable=0`: expect `[SMAA]` 0, `[SMAA-DIAG]` 0, `smaa=0` in
  `[PostFX-REPORT]`/`ColourFilter_switch`. If the block rows remain, SMAA is cleared.
- **Candidate sites.** `src/render/postfx.cpp:10369-10530` (`DrawSMAA`, sizing + trusted
  guard + `[SMAA-DIAG]` block), `:6899-6925` (`DrawFinalEffects` gate, `PERF_SCOPE("SMAA")`),
  `src/render/postfx_temporal.cpp:207-240` (`DepthHistoryHasConsumer`, `CopyDepthToPrev`),
  `:421-441` (`VelocityBufferHasConsumer`, `DrawVelocityBuffer`);
  `src/render/SMAA.cpp:100-180`; SMAA shaders above.

### M6 - 2048x2048 front buffer vs 1920x1080 camera copy/scale

- **Evidence.** `[PostFX-REPORT]` 173/173 identical: `pRasFB=080C0B40(2048x2048)
  camRas=080BF0C8(1920x1080)`. `UpdateFrontBuffer` receipts in window include
  `6 copies, 4 coalesced`, `3 copies, 4 coalesced`, `7 copies, 4 coalesced`, `0 copies,
  0 coalesced` and `coalesced (camera raster unchanged since last copy)`; `RadiosityFlush`
  exists precisely because `UpdateFrontBuffer`'s size gate would skip a copy while the camera
  is swapped (`postfx.cpp:2312-2317`).
- **Why lower.** This is a copy/scale amplifier (stale rows, edges), not a source of flat
  coloured cells; it is on the runsheet row 7 escalation list already.
- **Probe.** Compare `UpdateFrontBuffer` copy/coalesce counters on mosaic vs clean frames;
  force the size gate to treat 2048x2048 as matching and re-shoot.
- **Candidate sites.** `src/render/postfx.cpp:1452-1546` (`UpdateFrontBufferBlit` /
  `UpdateFrontBuffer`), `:2119-2157` (`RadiosityFlushBlit` / `RadiosityFlushToFrontBuffer`),
  `:2413`.

### M7 - Sky sphere/env capture entry/exit imbalance (1024x1024)

- **Evidence.** `[SkyRT]` in window: `sphere.entry` 88x, `sphere.exit` 31x, `water.draw` 7x -
  57 entries without a logged exit (e.g. 05:10:46.497 through 05:10:58.958 all entries, exits
  only from 05:12:14.206 onward in that stretch). `[EnvMap] sphere.luma capture ... of
  1024x1024 fmt=22` 95x. Source comments already distinguish the in-pass `RT0=1024x1024 while
  camRas is 1920x1080` state (`envmap.cpp:832-849`).
- **Why lower.** Sphere/env capture is reflection content (1024x1024 full-sphere, not a screen
  grid); an unmatched entry only explains bands if it leaves a wrong RT/viewport bound for
  geometry, which the `sphere.exit` probe checks.
- **Probe.** Count entry/exit per second across the capture second; add/verify an exit receipt
  on every entry path; re-shoot with reflections set to 0 if a lever exists.
- **Candidate sites.** `src/render/envmap.cpp:832-849`, `:1001` (`EnvProbeCaptureLuma`),
  `:1207` (`sphere.entry`), `:1215` (`sphere.exit`); `src/render/env_capture.cpp:514`.

---

## 5. Debug switches present and absent [V]

- **No `blockgrid` / `block_grid` / `gridDebug` / `mosaic` key** in `skygfx.ini` or anywhere in
  `src/` / `shaders/` (grep returns only source comments: `main.cpp:282-283`,
  `bld_material.cpp:54`, `postfx.cpp:8852`). The INI keys that do exist and their consumers:
  | Key | INI | Reader |
  |---|---|---|
  | `postfxDumpDebug` | `:204` = 0 | `main_config.cpp:1604`; gates `[FBWP]`/`[BldPS]`/`[WhiteFrame]`/`[BloomInfo]`, `PostFX_ProbeCameraRaster` (`main_scene.cpp:639-646,806,898`) |
  | `forwardPlusDebug` | `:122` = 0 | `main_config.cpp:2073` |
  | `debugOverlay` | `:89` = 1 | `menu_settings.cpp:682-685,1779` |
  | `postfxDumpDebug` default/ADD_IF_MISSING | - | `main_config.cpp:2391,2891` |
- **Radiosity debug is not an INI key**: `m_bRadiosityDebug` is the game global `0xC402CD`
  (`postfx.cpp:563`), read in `RadiosityBody` (`:2485-2490`); receipt `debug=0` throughout
  05:10-05:12.
- **`[BldBisect]` self-bisect harness** is compile-time only: `kBlackMassBisect = false`
  (`buildingPipe.cpp:2370`), deliberately not an INI key (`:2338-2340`); 0 hits in window.
- **`[GridProbe]` / `[IblSamp]` / `[BldIblSamp]` / `[BldMatSamp]`** emit with no switch
  (throttle/dedupe only), which is why they are the usable per-run signals here.
- **`[BloomInfo]`** is cutscene-only + `postfxDumpDebug` (0 in this file; whole-file count 0).
  `[WhiteFrame]` whole-file count 0.

---

## 6. Caveats

- The on-disk `skygfx.ini` was last written at 06:12:20, after the 05:09 session; only the
  `edgeSmooth` keys differ from its 06:12 backup, but `motionBlur=0` in the 05:09 receipts vs
  `motionBlurEnable=1` in today's file proves the 05:09 config is not byte-identical to what is
  on disk now. Use receipt fields for state, not the INI, when re-checking.
- Deployed build string `d0886dd+1` is older than HEAD `24d911a`; line anchors are the current
  tree. The `[BldIblSamp]` target tuple printed in the log (`min=2 mag=2 mip=2`) matches
  `bldSamplerForceLinear`'s LINEAR/2 target, and `[IblSamp]` shows `s3` at `min=2 mag=2 mip=2`
  after correction - no sampler-write regression is visible on s3 itself; what is visible is
  the pre-state drift (`mip=0 addr=1/1`) and the 480x270 target size.
- "Characters" in the class-C symptom is only directly represented by `J9gQGTMFTK`, which the
  issue table files under CORONA-HALO; no other capture file is on disk to re-measure. The
  over-character mechanism (M2) and the full-screen low-res mechanism (M1) are both consistent
  with the log and are not separated by any receipt in this window.
- The older-pair cell ~12.5 px was measured on 12-20 (`mvpGzagyoH`/`8WLsByjbke`), not on these
  Dec 23 files; the 480x270 -> 4x4 px arithmetic is exact only for a 1:1 POINT magnify.
- `[RadiosityFlush]`/`[Radiosity1]`/`[SSAO]` are PERF-only in this run as in the 06:18
  runsheet; do not read them as pass state.

---

objective | Gather Dec 23 05:10-05:12 class-C receipts from the 05:07-05:17 run, check for a blockgrid-style switch, and rank candidate mechanisms with probes and file:line anchors | findings: no receipt names the mosaic; no blockgrid switch exists; `[GridProbe] ibl_capture tex=480x270` (exact quarter-res of 1920x1080, 18x, scissor=0) and `[IblSamp] s3 ... was mip=0 addr=1/1` are the only 1/4-res target and show sampler pre-state drift; bloom mip0 is 960x540 (half) with 10x `fx_bloom_down sampler capture != WRAP/LINEAR`; radiosity work buffer is full 2048x2048 (mode=1, int=35, limit=120, passes=2, debug=0, vcs=0); SMAA is 1920x1080 full-res with Pass3 skipped 18x; 173/173 `[PostFX-REPORT]` show 2048x2048 vs 1920x1080; `[FlushDraw] nv=84 ni=126` at 05:10:48.037 plus `[SpriteDepthFix] CCoronas_exit` keep the corona/sprite batch as co-equal carrier; INI on disk (06:12:20) postdates the run and contradicts `motionBlur=0`; no `[BloomInfo]`/`[WhiteFrame]`/`[FBWP]`/`[BldBisect]`/`[BldPS]` hits | file:line evidence: log `skygfx_dbg_2026-12-23_060424.log` 05:10:45.002/05:12:15.254 (`[GridProbe]`), 05:10:06.692/05:10:46.706 (`[IblSamp]`), 05:10:45.266/05:12:15.711 (`[SMAA-DIAG]`), 05:10:48.037/05:10:48.039 (`[FlushDraw]`/`[SpriteDepthFix]`), 05:10:05.237 (`[PostFX] Radiosity`), 05:10:00.991/05:12:28.240 (`[PostFX-REPORT]`), `[FX] Bloom enable` 11x, `fx_bloom_extract 960x540` 11x; `skygfx.ini:60-63,89,122,134-136,177,204,212-218,233,239,301`; `src/render/postfx.cpp:563,1452-1546,1621-1900,2140-2157,2173-2433,2435-2530,2949-2967,5197-5220,5437-5470,5769-5865,6661,6899-6925,8837,8845-8862,10369-10530`; `src/render/bld_material.cpp:54-70,107-150,318`; `src/render/buildingPipe.cpp:2338-2340,2370,3095-3115`; `src/render/postfx_temporal.cpp:207-240,421-441`; `src/render/SMAA.cpp:100-180`; `shaders/ps/SMAA_Edge.hlsl:32-37`, `SMAA_BlendWeight.hlsl:47-56`, `SMAA_BlendNeighbor.hlsl:33-35`, `radiosityPS.hlsl`; `src/render/coronaShield.cpp:173-180,222,244,348-357`; `src/render/corona_draw.cpp:36,155,171-174`; `src/render/corona_window.cpp:595`; `src/render/corona_state.cpp:240`; `src/render/spriteFlushShield.cpp:464`; `src/render/envmap.cpp:832-849,1001,1207,1215`; `src/core/main_config.cpp:1604,2073,2391`; docs `dec-survey-class-map.md:68`, `screenshot-issues-register.md:170-195`, `issue-ranking.md:162`, `corona-master.md:96` | status: report written, no code or INI changed

Fix type: docs | Duration: 18:18-19:16 UTC | Files: docs/reports/blockgrid-receipts.md
