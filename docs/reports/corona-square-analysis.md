# Class E - flat coloured squares instead of radial corona glows (three-log analysis)

Lane: doc-writer. Write scope: this file only. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Class E of `docs/reports/screenshot-issues-register.md:226-262`.

Legend: **[V]** verified in log/source read here, **[M]** measured elsewhere in the docs,
**[INF]** inference. Citations are `src/...:line` (current working tree) and `file:line`
(line number inside the named log). The tree is live and moves; line numbers are the
snapshot at write time.

Captures under test:

| Capture | Overlay time | Claimed look (register §E) |
|---|---|---|
| `gta_sa_p9cakHuEYo.jpg` | 05:12:13.145 (file mtime 05:12:15) | night street, sky full of flat orange/white/red/green squares instead of radial glows |
| `gta_sa_J9gQGTMFTK.png` | 05:10:47/48 | row of glow squares across CJ's torso by the Liquor Mart sign (`issue-ranking.md:162`) |
| `gta_sa_CFXaWDcfPn.jpg` | 06:18:44/45 | giant yellow/blue cone quads / giant triangles (dispatch) |
| clean control `gta_sa_cMWnrSMM96.jpg` | 05:12:09-11 | lamp with correct soft radial glow blobs |

Logs provided: `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-23_060424.log` (204,403,710 B),
`..._062625.log` (155,425,290 B), `..._163638.log` (69,027,320 B).

---

## 0. Headline

1. **All three logs are the same pre-probe build** `DrawSMAA-hoist d0886dd+1 (guarded-Im2D
   VEH pass-through)` [V]. `[coronaflush_install]`, `[CoronaFlush]`, `[SpriteQuad]`,
   `[CoronaDraw]`, `[CoronaDrawPost]`, `[CoronaSrc]`, `[CoronaStage0]`, `[ConeReceipt]`,
   `[PoolDepth]`, `[CoronaDepth]`, `[HaloDraw]`, `[ConeCol]` are **0 lines** in every one of
   the three logs. The only receipts available are `[CoronaBlend]`, `[CoronaDepthExit]`,
   `[CoronaShield]`, `[SpriteDepthFix]`, `[FlushDraw]`, `[FlushDraw3L]`, `[SpriteWin]`,
   `[PtLightWin]`, `[PtLightBody]` (§2). **No receipt in these logs carries the bound s0
   raster, the texture tag/size/format, or a quad count/maxSize.** The field list the lane
   asked for (s0 raster, tex tag/size/fmt, quad count/maxSize) does not exist in this
   binary - it exists only in the current tree (`coronaShield.cpp:844`,
   `spriteFlushShield.cpp:360`, `main_lights.cpp:212`) and must be captured by a new run.
2. **The 06:18:44 `CFXaWDcfPn` frame has a flush receipt 180 ms after the preceding frame
   that states the full flat-square recipe on the raw device**: 34 quads, `blend=0`
   (REPLACE), `zen=0 zf=8` (depth off), `s0(cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0)` =
   `D3DTOP_SELECTARG2` with `COLORARG2=D3DTA_DIFFUSE(0)` [V] (`062625.log:1033143-1033144`,
   `spriteFlushShield.cpp:507-581`, enum in `d3d9types.h:573,632`). `SELECTARG2(DIFFUSE)`
   discards stage-0 (the radial `cloud1` texture) and outputs the **vertex diffuse colour** -
   a solid coloured quad. `[FlushDraw3L]` on the same line shows the RW cache and driver
   cache both still holding the intended additive pair (`src rw=2 drv=2`, `dst rw=2 drv=2`,
   `blend rw=1 drv=1`, `zen rw=1 drv=1`), so the **device layer alone** had drifted
   (`dev=0/5/6`, `zen dev=0`).
3. **The same state family recurs in all three sessions** - 9 `s0(cop=3)` events total
   (5 / 3 / 1 per log), 8 of them with the identical `blend=0 zen=0 zf=8 atest=1 aref=1
   fvf=0x144 stride=28 diffA=…255` signature and `[FlushDraw3L] blend(rw=1 drv=1 dev=0)
   src(rw=2 drv=2 dev=5) dst(rw=2 drv=2 dev=6) zen(rw=1 drv=1 dev=0)` (§4). The 9th (in the
   06:26 log, `163638.log:151888`) has `cop=3` with `blend=1 src=5 dst=6 zen=1 zf=4` -
   stage-0 SELECTARG2 is therefore an independent drift axis, not a by-product of blend-off.
4. **What the logs do not decide:** whether that 34-quad batch is the `CCoronas` 0x6FB621 /
   `CPointLights` 0x700BCD tail flush. All `[FlushDraw]` lines of this family read
   `win(corona=0 pl=0 body=0 flush=0)` - sampled outside the producer window. The four
   in-window samples the logs do contain (`win(corona=1)`, e.g. `060424.log:114554`,
   `146038`) are clean on blend and stage 0 (`src=2 dst=2`, `cop=4`) but show `zf=8`.
   The window flag on the bad flush is the one open question the new `[CoronaFlush]`
   receipt exists to answer (`coronaShield.cpp:777-856,1039-1075`).
5. **Ranking (flat squares):** (1) stage-0 combine left on `SELECTARG2(DIFFUSE)` by an
   untextured-geometry pass -> the radial texture is ignored, quad = flat vertex colour;
   (2) alpha blend disabled at the device (REPLACE) -> the flat colour is opaque, so the
   square is solid rather than a soft additive blob; (3) depth test off (`zen=0`/`zf=8`) ->
   the square is not occluded and reads "across the sky". All three are present together on
   the 06:18:44 frame, and each is independently evidenced elsewhere in the same sessions.
   (4) Missing/foreign radial texture is not excluded but is unmeasurable in these logs;
   (5) vertex alpha is ruled out as the mechanism for the 06:18 frame (`diffA=[66..255]` -
   alpha present, ignored because blend is off); (6) oversized quads / giant triangles are
   unmeasurable here (`[SpriteQuad]` 0 lines) and the 06:18 batch is 34 quads of unknown
   size.

---

## 1. Logs, build identity and clock mapping [V]

The file name is the **rotation/save time**, not the session start in the name; the first
`[SESSION]` line of each file gives the real session window:

| Log file | Session window (first..last timestamped line) | Lines | Build stamp |
|---|---|---|---|
| `skygfx_dbg_2026-12-23_060424.log` | 05:07:27.171 .. 05:17:27.964 | 1,524,718 | `d0886dd+1` |
| `skygfx_dbg_2026-12-23_062625.log` | 06:14:07.337 .. 06:19:20.527 | 1,190,614 | `d0886dd+1` |
| `skygfx_dbg_2026-12-23_163638.log` | 06:26:25.469 .. 06:29:20.401 | 470,866 | `d0886dd+1` |

So the three requested capture times map to the logs as:

| Capture time | Log | Inside window? |
|---|---|---|
| 05:10:47 `J9gQGTMFTK` | `060424` (starts 05:07:27) | yes |
| 05:12:13 `p9cakHuEYo` | `060424` | yes |
| 06:18:44 `CFXaWDcfPn` | `062625` (06:14:07-06:19:20) - **not** `060424` despite the name | yes |
| 06:26-06:29 captures (`y8qP9Y4nA5` 06:27:48, `tumoWpL07j` 06:27:50, `otO7hajGd0` 06:29:10) | `163638` | yes (none is a named class-E capture) |

Install lines, identical in all three logs (e.g. `062625.log` at 06:14:07.423-07.503):
`[flushshield_install]` 0x70CF62 / 0x70CF9B / 0x701FE9 `OK`; `[corona_entry_install]`
0x6FAEC0 `OK`; `[pointlights_install]` 0x53E21D / 0x53DE6B -> 0x7002D0 `OK`;
`[sprite_install]` 0x700B6B `OK`; `[cone_install]` 0x700817 -> 0x70E780 `OK`.
**No `[coronaflush_install]` line** in any log - the `[CoronaFlush]` tail-jump hook
(`coronaShield.cpp:1039-1075`) was added after these binaries.

Counting convention: each event is written twice (timestamped `[INFO]` line + `[SEQ n
FRAME m]` line), so events = lines / 2. Log line numbers below are the timestamped lines.

---

## 2. Draw-path and receipt inventory [V]

### 2.1 Producer addresses and current-tree receipts

| Path | Address | Current-tree receipt(s) | Field source | Present in the 3 logs? |
|---|---|---|---|---|
| `CCoronas::Render` entry | 0x6FAEC0 | `[CoronaShield]` `corona_window.cpp:582`; `[CoronaBlend]` `:609`; `[CoronaDepthExit]` `:152,:158`; `[SpriteWin]` `spriteWindow.cpp:46` | rw+dev blend read at exit; device zen/zf + captured pre-window pair | `[CoronaShield]`/`[CoronaBlend]`/`[CoronaDepthExit]` yes; `[CoronaZ]` no |
| `CCoronas::Render` tail flush | 0x6FB621 (E9 -> 0x70CF20) | **`[CoronaFlush]`** `coronaShield.cpp:844` (fn :803-856, install :1039-1075) | raw device s0 raster ptr, haloTextureTag, explicit `w x h`, `cFormat`, depth, quad count `*(int*)0xC6A158`, blend/src/dst/op/zw/zen/zf, `win(corona,pl,flush)` | **NO - 0 lines, hook absent** |
| `CPointLights::Render` | 0x7002D0 (two call sites) | `[PtLightBody]` `coronaShield.cpp:363`; `[PtLightWin]` `:380,:424`; `[HaloDraw]` `:608,:633`; `[SpriteQuad] tag=ptlight` `main_lights.cpp:212` | state *before* additive block at body entry; window enter/exit depth counter; cone/glow rects | `[PtLightBody]`/`[PtLightWin]` yes; others **NO** |
| `CPointLights::Render` glow-dot primitive | 0x700B6B -> 0x70E780 | `[CoronaDraw]` `corona_draw.cpp:557`; `[CoronaDrawPost]` `:185`; `[CoronaSrc]` `:638`; `[SpriteQuad] tag=ptlight` `main_lights.cpp:212` | draw rect/col/f/size, stage-0 ops + args + TFACTOR + sampler legs, device blend/zen/zf/atest, per-source registry | **NO** |
| `CPointLights::Render` cone primitive (type==1) | 0x700817 -> 0x70E780 direct | `[ConeReceipt]` `corona_draw.cpp:813`; `[ConeCol]` `:693`; `[PoolDepth]` `:361`; `[CoronaDraw]` `:557` | first cone draw of frame: vertex col/f, texA, s0 ops, tf, texRas/tag, blend/zen/zf, depth policy | **NO** |
| `CSprite::RenderBufferedOneXLUSprite` rewrite | 0x70E780 (cone intercept) | `[HaloDraw]` `coronaShield.cpp:633` (col/pos/texA) | wrapper submit values | **NO** (receipt for 0x700B6B only in `main_lights.cpp`) |
| Buffered-sprite flush (any producer) | **0x70CF20**, draw sites 0x70CF62 / 0x70CF9B | `[FlushDraw]` `spriteFlushShield.cpp:575`; `[FlushDraw3L]` `:590`; `[SpriteQuad] tag=flush70CF20` `:360` | **raw device** GetRenderState/GetTextureStageState (`:507-522`), rw cache L1 and driver cache L2 for 5 states (`:524-537`), FVF/stride, diffuse-alpha scan over the bound VB (`:540-570`) | `[FlushDraw]`/`[FlushDraw3L]` yes; `[SpriteQuad]` **NO** |
| Post-FX TempBuffer draw | 0x701FE9 | `[SpriteQuad] tag=flush701FE9` `spriteFlushShield.cpp:652` (only; no FlushDraw) | s0 bound, tex size, count, maxSize, col | **NO** |
| Vehicle lamp sprites | (separate, `[LightSprite]`/`[LensPolicy]`) | `[LightSprite]` (log, not in this task's tag list); `[VehLight]` | texture tag, hasAlpha, rw/dev blend/z/ref, s0 ops | yes |

### 2.2 Receipt counts per log (events = lines / 2)

| Tag | 060424 | 062625 | 163638 | Content summary in these logs |
|---|---|---|---|---|
| `[CoronaFlush]` | 0 | 0 | 0 | never installed |
| `[SpriteQuad]` | 0 | 0 | 0 | never installed |
| `[CoronaDraw]` / `[CoronaDrawPost]` | 0 | 0 | 0 | never installed |
| `[CoronaSrc]` / `[CoronaStage0]` / `[ConeReceipt]` / `[ConeCol]` / `[PoolDepth]` / `[CoronaDepth]` / `[HaloDraw]` | 0 | 0 | 0 | never installed |
| `[CoronaBlend]` | 238 | 128 | 69 | **435/435 events `dev blend=1 src=2 dst=2`** (ONE/ONE) |
| `[CoronaDepthExit]` | 238 | 128 | 69 | capture breakdown below |
| `[CoronaShield]` | 30 | 19 | 27 | `additive drift (forced), was src=5 dst=6 blend=0/1 …, ztest=…`; 2 of 19 in 062625 are `was src=2 dst=2` |
| `[SpriteDepthFix]` | 50 | 17 | 5 | `CCoronas_exit depth drift (dev zen=1 zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL` |
| `[FlushDraw]` | 139 | 82 | 38 | see §4 |
| `[FlushDraw3L]` | 139 | 82 | 38 | 1:1 with FlushDraw |
| `[SpriteWin]` | 238 | 128 | 69 | `ev=open kind=flush|clouds|coronas depth=1` |
| `[PtLightBody]` | 231 | 126 | 66 | `was blend=… src=… dst=… op=1 zw=… zen=1 zf=4 afunc=7/8 aref=1 sepA=0 cwr=0xF` |
| `[PtLightWin]` | 476 | 256 | 138 | enter `corona=1 pl=1 body=1 flush=0 depth=1` / exit `…pl=0 …depth=0` |

`[CoronaDepthExit]` capture breakdown (events), the recurring "screen-space depth leak"
indicator (`corona_window.cpp:136-162`):

| Capture tuple | 060424 | 062625 | 163638 |
|---|---|---|---|
| `zen=1 zf=8 replayed=0` | 106 | 54 | 6 |
| `zen=1 zf=4 replayed=1` | 96 | 60 | 49 |
| `zen=0 zf=8 replayed=0` | 34 | 13 | 6 |
| `zen=1 zf=4 replayed=0` | 2 | 1 | 8 |

### 2.3 What the fields mean (readable diff)

- `[FlushDraw]` `s0(cop ca1 ca2 aop aa1 aa2)` are **raw device** stage-0 values
  (`spriteFlushShield.cpp:507-522`). D3D enum values (`d3d9types.h:573,631-638`):
  op `3 = SELECTARG2`, `4 = MODULATE`, `11 = DISABLE`; arg `0 = DIFFUSE`, `1 = CURRENT`,
  `2 = TEXTURE`, `3 = TFACTOR`. So `cop=4 ca1=2 ca2=0` = MODULATE(TEXTURE, DIFFUSE) =
  canonical textured sprite; **`cop=3 ca1=2 ca2=0` = SELECTARG2(TEXTURE, DIFFUSE) = output
  the vertex diffuse colour, ignore the texture**.
- `[FlushDraw3L]` prints blend/src/dst/zw/zen for rw L1 cache, RW driver cache L2 and raw
  device L3. `rw=2 drv=2 dev=5` = a device-layer-only drift.
- `diffA=[min..max] n=nverts` is the vertex-diffuse alpha scan over the bound VB
  (`spriteFlushShield.cpp:539-570`). `n=0` = FVF has no DIFFUSE or the read failed.
- `win(corona=… pl=… body=… flush=…)` = `g_inCoronasRender`, `g_inPointLightsRender`,
  `g_coronaBodyDone`, `SpriteFlushShield_IsOpen()` at flush entry (`spriteFlushShield.cpp:575-581`).
  `win(corona=1)` has been observed (5 events: 2 in 060424, 3 in 062625), so the flag does discriminate the corona
  tail flush.
- `[CoronaBlend]` legend has a typo (prints `4=INVSRCALPHA 6=INVSRCALPHA`); real enum
  4 = INVSRCCOLOR, 5 = SRCALPHA, 6 = INVSRCALPHA (`corona_window.cpp:609`).

---

## 3. Window extraction per capture [V]

### 3a. `p9cakHuEYo` 05:12:13 (060424) - summarised from the earlier single-log pass

No requested receipt fires inside 05:12:13.0-13.5 (all requested tags are behind 2 s
throttles). Nearest before (`060424.log:555998-557114`):

```
05:12:12.203  [SpriteWin] ev=open kind=clouds depth=1
05:12:12.204  [FlushDraw] nv=16 ni=24 batch=4 blend=1 src=7 dst=2 op=1 zw=0 zen=0 zf=8
              atest=0 aref=0 s0(cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0) fvf=0x144 stride=28 diffA=[0..255] n=16
05:12:12.204  [FlushDraw3L] blend(rw=1 drv=1 dev=1) src(rw=2 drv=2 dev=7) dst(rw=2 drv=2 dev=2) zen(rw=0 drv=0 dev=0)
05:12:12.441  [CoronaBlend] dev blend=1 src=2 dst=2
05:12:12.441  [CoronaDepthExit] dev zen=1 zf=4 expect zen=1 zf=4 capture zen=1 zf=8 replayed=0 OK
05:12:12.441  [PtLightBody] was blend=1 src=5 dst=6 op=1 zw=1 zen=1 zf=4 afunc=7 aref=1 sepA=0 cwr=0xF
05:12:12.441  [PtLightWin] enter …/exit …
      <-- capture 05:12:13.145
05:12:13.943  [FlushShieldReapply] state=src layer=dev 5->2 ; state=dst layer=dev 6->2
05:12:14.469  [CoronaDepthExit] … capture zen=1 zf=4 replayed=1 OK
```

Clean reference cycle (`05:12:08.189-08.380`, `539621-540497`): `kind=flush`, `src=5 dst=6
zen=1 zf=4 atest=1 aref=100`, `capture zen=1 zf=4 replayed=1`, `PtLightBody was … zw=1`.
The only clean-vs-bad delta in the nearest receipts is `capture zf=4 replayed=1` vs `capture
zf=8 replayed=0`; blend (`2/2`) and stage-0 (`cop=4`) are identical. The `FlushDraw`
difference (7/2 clouds vs 5/6 flush) is the 2 s throttle sampling a different producer.
Stage-0 drift is not in this window; the session's 5 `cop=3` events are all outside the
window (§4).

### 3b. `J9gQGTMFTK` 05:10:47/48 (060424)

No receipt inside 05:10:47.0-47.9. Nearest before and after (`060424.log:226594-234223`):

```
05:10:44.090  [CoronaBlend] dev blend=1 src=2 dst=2
05:10:44.090  [CoronaDepthExit] … capture zen=1 zf=4 replayed=1 OK
05:10:44.090  [PtLightBody] was blend=1 src=2 dst=2 op=1 zw=0 zen=1 zf=4 …
05:10:45.758  [SpriteWin] ev=open kind=flush depth=1
05:10:46.036  [FlushDraw] nv=20 batch=5 blend=1 src=7 dst=2 zw=0 zen=0 zf=8 atest=0 aref=0
              s0(cop=4 …) fvf=0x144 stride=28 diffA=[255..255] n=20
05:10:46.090  [CoronaDepthExit] CoronaWindow_Close dev zen=1 zf=4 expect zen=1 zf=4 capture zen=1 zf=4 replayed=0 OK
05:10:46.127  [CoronaBlend] dev blend=1 src=2 dst=2
05:10:46.127  [PtLightBody] was blend=1 src=5 dst=6 op=1 zw=1 zen=1 zf=4 …
05:10:46.707  [LightSprite] tex='vehiclelights128' head=1 tail=0 hasAlpha=0 ps=0CBA9FC8 | rw/drv/dev z=0 vtx=0/1/1 src=5 dst=2 fn=8 ref=2 s0(colorop=4 carg1=2 alphaop=4 aarg1=2)
05:10:47.282  [VehLight] frame=4436 tex='vehiclelights128' alpha=255
      <-- capture 05:10:47/48
05:10:47.849  [ZState] zwrite why=CCoronas_exit on=1 (was 0)
05:10:48.037  [FlushDraw] nv=84 ni=126 batch=21 blend=1 src=5 dst=6 op=1 zw=0 zen=1 zf=4
              atest=1 aref=100 s0(cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0) fvf=0x142 stride=24 diffA=[0..255] n=84
05:10:48.039  [SpriteDepthFix] CCoronas_exit depth drift (dev zen=1 zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL
05:10:48.100  [CoronaDepthExit] CCoronas_exit dev zen=1 zf=4 expect zen=1 zf=4 capture zen=1 zf=8 replayed=0 OK
05:10:48.134  [CoronaBlend] dev blend=1 src=2 dst=2
05:10:48.135  [PtLightBody] was blend=1 src=5 dst=6 op=1 zw=1 zen=1 zf=4 …
```

Reading: the `J9gQGTMFTK` frame sits in the same `capture zf=8 replayed=0` + `SpriteDepthFix`
regime as `p9cakHuEYo`, with **no** stage-0 drift and **no** blend-off in any sampled receipt
around it. The only glow-path state anomaly visible is the depth pair. A vehicle-lamp
texture (`vehiclelights128`, `hasAlpha=0`, 2048x2048 atlas per `[TACveh]` at 05:10:40.002
`060424.log:207943`) is live at the same time on the separate `[LightSprite]` path - that
path's own receipts show `src=5 dst=2`, `ref=2`, `s0 = MODULATE(TEXTURE,…)`, i.e. its own
normal state, and is not the `0x70CF20` batch.

Also relevant, earlier in the same session: two flushes **inside** the coronas window with
the right blend and stage-0 but `zf=8`:

```
060424.log:114554 05:10:11.891 [FlushDraw] nv=104 ni=156 batch=26 win(corona=1 pl=0 body=0 flush=0)
                  blend=1 src=2 dst=2 op=1 zw=0 zen=1 zf=8 atest=1 aref=1 s0(cop=4 …) fvf=0x144 stride=28 diffA=[0..196] n=104
060424.log:114555 05:10:11.891 [FlushDraw3L] blend(rw=1 drv=1 dev=1) src(rw=2 drv=2 dev=2) dst(rw=2 drv=2 dev=2) zen(rw=0 drv=0 dev=1)
060424.log:146038 05:10:21.935 (same, identical)
```

So the corona tail flush itself is observed with canonical additive blend / stage-0 and
`zf=8` (ZFUNC ALWAYS) in this build.

### 3c. `CFXaWDcfPn` 06:18:44/45 (062625) - the flat-square flush

```
1024080 06:18:43.288 [LightSprite] tex='vehiclelights128' head=1 tail=0 hasAlpha=0 … s0(colorop=4 carg1=2 alphaop=4 aarg1=2)
1024292 06:18:43.312 [CoronaBlend] dev blend=1 src=2 dst=2
1024293 06:18:43.312 [CoronaDepthExit] … capture zen=1 zf=8 replayed=0 OK
1024294 06:18:43.312 [PtLightBody] was blend=1 src=5 dst=6 op=1 zw=0 zen=1 zf=4 …
1024295 06:18:43.312 [PtLightWin] enter … / exit
1025423 06:18:43.446 [PostFX-REPORT] frame=8829
1030596 06:18:44.278 [ZState] restore why=rawGeom zen=0 zfunc=4 zwrite=0 (was 1/4/0)
1031848 06:18:44.442 [VehLight] frame=47348 alpha=207
1032048 06:18:44.465 [PostFX-REPORT] frame=8865        <-- end of frame N-1
1032948 06:18:44.613 [ZState] zwrite why=veh_glassLight on=0 (was 1)
1032959 06:18:44.615 [ZState] force why=FlushZ zen=1 zfunc=4 (was 0/8)
1033143 06:18:44.645 [FlushDraw] prim=3 nv=136 ni=204 batch=34 shield=1
        win(corona=0 pl=0 body=0 flush=0)
        blend=0 src=5 dst=6 op=1 zw=0 zen=0 zf=8 atest=1 aref=1
        s0(cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0)
        fvf=0x144 stride=28 diffA=[66..255] n=136
1033144 06:18:44.645 [FlushDraw3L] blend(rw=1 drv=1 dev=0) src(rw=2 drv=2 dev=5)
        dst(rw=2 drv=2 dev=6) zw(rw=0 drv=0 dev=0) zen(rw=1 drv=1 dev=0)
1033145 06:18:44.645 [SpriteWin] ev=open kind=flush depth=1
      <-- capture 06:18:45 (overlay 06:18:44/45, blockgrid-bisect-runsheet.md:5)
1037456 06:18:45.324 [CoronaBlend] dev blend=1 src=2 dst=2
1037457 06:18:45.325 [CoronaDepthExit] … capture zen=1 zf=8 replayed=0 OK
1037458 06:18:45.325 [PtLightBody] was blend=1 src=5 dst=6 op=1 zw=0 zen=1 zf=4 …
1038600 06:18:45.491 [PostFX-REPORT] frame=8900
1039870 06:18:45.677 [VehLight] frame=49225 alpha=128
1047979 06:18:47.353 [CoronaShield] additive drift (forced), was src=5 dst=6 blend=0 op=1 zw=0 atest=1 ztest=0->1
1047982 06:18:47.354 [PtLightBody] was blend=0 src=5 dst=6 op=1 zw=1 zen=1 zf=4 …
1054313 06:18:49.379 [CoronaBlend] dev blend=1 src=2 dst=2
1054314 06:18:49.379 [SpriteDepthFix] CCoronas_exit depth drift (dev zen=1 zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL
1054315 06:18:49.379 [CoronaDepthExit] … capture zen=1 zf=8 replayed=0 OK
```

Reading:

- The 34-quad flush at 44.645 is the **only** sampled flush in the 06:18:44-45 second and it
  is 180 ms after the previous `PostFX-REPORT` (frame end boundary), i.e. it belongs to the
  frame that carries the capture. 136 verts / 4 = 34 quads, 204 indices / 6 = 34 quads, all
  consistent with a pure quad batch.
- Device state at that flush (raw device reads, §2.3): alpha blend **off** (REPLACE, so
  alpha is ignored and RGB overwrites), depth **off** (`zen=0, zf=8`), alpha test on with
  `aref=1` (passes everything with alpha >= 1; `diffA` min 66), stage 0 **SELECTARG2 with
  arg2 = DIFFUSE**. `diffA=[66..255]` says the vertices carry alpha (non-zero, varying), so
  "alpha 0" is not what produces the flat look - the flat look is `cop=3` (texture unused)
  and `blend=0` (no falloff compositing).
- `[FlushDraw3L]` says RW L1 and driver L2 both still believe the intended additive pair
  (`blend=1 src=2 dst=2 zen=1`); the device alone reads `0/5/6` and `zen=0`. This is a
  device-layer-only drift (the rw cache consensus does not see it), exactly the condition
  `spriteFlushReapplyConsensus` (`spriteFlushShield.cpp:615-627` call, `spriteflush_consensus.cpp:160`)
  is meant to repair from the rw cache, and it did not (rw already agrees with the target,
  so no write is issued).
- `[ZState] force why=FlushZ zen=1 zfunc=4 (was 0/8)` at 44.615 (the flush-entry depth
  contract `spriteflush_camera.cpp:106-139`) is 30 ms earlier; the 44.645 flush probe still
  reads `zen=0 zf=8`. The contract is per-flush and its capture is replayed at close
  (`spriteFlushShield.cpp:629-635`), so a probe on the *next* flush sees the replayed
  pre-force pair again - the read at 44.645 is not proof the force failed, but it is proof
  the batch is *entered* on the drifted pair outside a producer window.
- The 44.645 flush's `win(corona=0 pl=0 body=0 flush=0)` means the corona/point-light shield
  gates skip it: `coronaDrawRawShield` returns `false` without an open window
  (`corona_draw.cpp:200-201`), `spriteFlushEntryDepthContract` returns immediately outside
  the window (`spriteflush_camera.cpp:123-126`), and the flush-boundary additive re-assert
  runs only `if(shield)` (`spriteFlushShield.cpp:624-628`, `spriteFlushAdditiveReassert` at
  `:416`).
- 2.7 s later the corona body itself reports `was blend=0 src=5 dst=6` and `ztest=0->1`
  (`[CoronaShield]` 06:18:47.353) - the same blend-off drift seen from the other side.
  `[SpriteDepthFix]` fires at 49.379 and 51.381.

### 3d. `163638` (06:26:25-06:29:20) - the drift axes separate

The short third session holds the named 06:27:48/50 captures and the 06:29:10 magenta
capture; no named class-E capture falls in it. Its value is decoupling:

```
163638.log:151888 06:27:55.882 [FlushDraw] nv=52 ni=78 batch=13 win(corona=0 pl=0 body=0 flush=0)
        blend=1 src=5 dst=6 op=1 zw=0 zen=1 zf=4 atest=1 aref=100
        s0(cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0) fvf=0x142 stride=24 diffA=[0..255] n=52
163638.log:151889 [FlushDraw3L] blend(rw=1 drv=1 dev=1) src(rw=5 drv=5 dev=5) dst(rw=6 drv=6 dev=6) zen(rw=1 drv=1 dev=1)
163638.log:151891 06:27:55.883 [CoronaShield] additive drift (forced), was src=5 dst=6 blend=1 op=1 zw=0 atest=1 ztest=1->1
340073 06:28:36.044 [FlushDraw] nv=36 batch=9 blend=0 src=5 dst=6 zw=0 zen=1 zf=4 atest=1 aref=100
        s0(cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0) fvf=0x142 stride=24 diffA=[0..255] n=36
340074 [FlushDraw3L] blend(rw=1 drv=1 dev=0) src(rw=5 drv=5 dev=5) dst(rw=6 drv=6 dev=6) zen(rw=1 drv=1 dev=1)
```

`cop=3` occurs here with blend ON, normal alpha pair and depth ON (and with the rw/driver
layers agreeing with the device on blend - only stage-0 differs, stage-0 having no L1/L2
twin). `blend=0` occurs here with `cop=4`, `zen=1 zf=4` (5 events at 06:28:36, 38, 42,
28:55.549, 29:03.609). **Stage-0 drift and blend-disable are independent drifts.**

---

## 4. The flat-square state family across the three logs [V]

All `s0(cop=3)` sampled flushes:

| Log:line | Time | nv / quads | blend | src/dst | zen/zf | atest/aref | fvf/stride | diffA | FlushDraw3L (blend / src / dst / zen) |
|---|---|---|---|---|---|---|---|---|---|
| `060424.log:34716` | 05:09:43.812 | 76 / 19 | 0 | 5/6 | 0/8 | 1/1 | 0x144/28 | 255..255 | rw=1 drv=1 dev=0; rw=2 drv=2 dev=5; rw=2 drv=2 dev=6; rw=0 drv=0 dev=0 zen |
| `060424.log:39791` | 05:09:45.844 | 80 / 20 | 0 | 5/6 | 0/8 | 1/1 | 0x144/28 | 255..255 | same |
| `060424.log:674920` | 05:12:36.695 | 1536 / 384 | 0 | 5/6 | 0/8 | 1/1 | 0x144/28 | 64..255 | same |
| `060424.log:692003` | 05:12:40.702 | 408 / 102 | 0 | 5/6 | 0/8 | 1/1 | 0x144/28 | 66..255 | same |
| `060424.log:1515831` | 05:17:25.971 | 44 / 11 | 0 | 5/6 | 0/8 | 1/1 | 0x144/28 | 65..255 | same |
| `062625.log:56036` | 06:15:21.931 | 100 / 25 | 0 | 5/6 | 0/8 | 1/1 | 0x144/28 | 255..255 | same |
| `062625.log:211907` | 06:15:48.077 | 784 / 196 | 0 | 5/6 | 0/8 | 1/1 | 0x144/28 | 63..255 | same |
| `062625.log:1033143` | 06:18:44.645 | 136 / 34 | 0 | 5/6 | 0/8 | 1/1 | 0x144/28 | 66..255 | same |
| `163638.log:151888` | 06:27:55.882 | 52 / 13 | **1** | 5/6 | **1/4** | 1/100 | 0x142/24 | 0..255 | rw=1 drv=1 dev=1; 5/5/5; 6/6/6; zen 1/1/1 |

Facts the table fixes:

1. Eight of nine events are the **same tuple**: `blend=0`, `src=5 dst=6`, `zen=0 zf=8`,
   `atest=1 aref=1`, `cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0`, `fvf=0x144 stride=28`,
   `diffA` upper bound 255 with lower bound 63-66 (or 255). The vertex format (`XYZRHW`,
   0x144 = XYZRHW|DIFFUSE|TEX1, stride 28) differs from the common `0x142 stride=24` flushes;
   it is the same format as the in-corona `win(corona=1)` flush (`0x144/28`), so format alone
   does not split producers.
2. On all 8, rw L1 and driver L2 hold additive 2/2 + zen=1 while the device holds blend off
   + 5/6 + zen=0. Stage 0 has no rw twin; the device is the only read.
3. The family appears in bursts of 11-384 quads. Nearest named class-E captures: 05:09:43/45
   sits 8-10 s before `M56SsFacRh` 05:09:54 (red glow) and ~1 min before `J9gQGTMFTK`; the
   05:12:36/40 pair sits ~35 s before `cb4hGPWHRW`/`N3xcqVYG6R` 05:13:15-17 (flat squares,
   `dec-survey-class-map.md:70`); 06:18:44.645 sits in the `CFXaWDcfPn` frame itself.
4. `blend=0` with `cop=4` (clean stage 0) also occurs: 2 events in 060424 (05:11:21.295,
   05:11:23.317, nv=64, zen=1 zf=4, diffA 0..255), 8 in 062625 (06:16:57-06:18:44? no -
   06:16:57.453, 17:03.484, 17:28.331, 17:32.336 nv=1536 n=0 FVF 0x112, 17:34.350,
   17:36.363, 17:40.376, 17:48.428), 5 in 163638. So blend-off alone is not sufficient for
   the visible square either; the stage-0 SELECTARG2 is what kills the radial texture.
5. In-window (`win(corona=1)`) flushes are the counter-example: 5 events (2 in 060424: 05:10:11.891 and
   05:10:21.935; 3 in 062625),
   `blend=1 src=2 dst=2 zen=1 zf=8/4 atest=1 aref=1 s0(cop=4 …) fvf=0x144/28 diffA=[0..196]`
   (e.g. `060424.log:114554`). When the receipt lands inside the corona producer window the
   stage-0 and blend state are canonical in this build.

---

## 5. Ranked mechanisms

Framing: a "flat coloured square" needs two things at once - (i) the radial texture's
zero-RGB/soft-alpha falloff never reaching the blender (else additive blending still yields
a soft blob), and (ii) the RGB printed at full strength (opaque or additive at full
intensity). Depth only decides occlusion. The prior single-log pass ranked (a) texture/s0,
(b) foreign texture, (c) depth; the three-log data does not change the order of the
mechanisms but replaces "(a) unbound s0 **or** SELECTARG2" with the **observed** value on the
frame: `SELECTARG2(DIFFUSE)`, plus a second co-present mechanism, **blend disabled**.

### M1 - stage-0 combine left on `D3DTOP_SELECTARG2`, arg2 = `D3DTA_DIFFUSE` (radial texture ignored) - **rank 1**

- **Observed [V]**: `s0(cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0)` on the 06:18:44.645 flush
  (`062625.log:1033143`), 9 events across the three logs (§4). Raw device read
  (`spriteFlushShield.cpp:507-522`). With `ca2=0` = `D3DTA_DIFFUSE` (`d3d9types.h:632`) the
  stage outputs the **vertex diffuse colour**, identical per vertex across the quad ->
  a solid coloured rectangle in the sprite's own colour (orange/white/red/green), exactly
  the capture description. `aop=3 aa2=0` likewise makes alpha = vertex alpha.
- **Why it happens [V]** (source): sprite producers (`CCoronas`, `CPointLights`) do not author
  texture-stage 0; the buffer is a bare Im2D draw. Untextured branches of the unlit/prelit
  callbacks write `SELECTARG2` and never restore stage 0:
  `src/rw/defaultFuncs.cpp:24-34` (`D3D9RenderPreLit`, arg2 = `D3DTA_DIFFUSE`, texture set
  to NULL), `src/rw/defaultFuncs.cpp:51-63` and `:416-425`
  (`CCustomBuildingDNPipeline` / car env-map, arg2 = `D3DTA_TFACTOR` with
  `TEXTUREFACTOR=0xFF000000`), `src/core/main_scene.cpp:167-176` (`D3D9RenderDefault_DUAL`
  untextured branch, arg2 = `D3DTA_DIFFUSE`, texture NULL), `src/render/vehiclePipe.cpp:1131-1137`
  (Xbox path, arg2 = `D3DTA_DIFFUSE`). The tree's class-E note (`corona_draw.cpp:54-66`)
  names the **TFACTOR** variant; the logs show the **DIFFUSE** variant (`ca2=0`, not 3).
  Same mechanism, different arg2; a repair keyed only on `ca2==TFACTOR` would miss it (the
  existing repair tests all six stage-0 states, `corona_draw.cpp:103-131`, so it would
  catch it - if it runs).
- **Why the existing repair does not cover the bad frame [V]**: the repair
  (`coronaForceStage0SpriteChain`) is called only from `coronaDrawRawShield`
  (`corona_draw.cpp:271-277`) and that returns `false` when no coronas/point-light window
  is open (`corona_draw.cpp:200-201`). The bad flush's `win(...)` is `0 0 0 0`
  (`062625.log:1033143`). The other stage-0 owner in the tree is the post-FX cloud guard
  (`main_scene.cpp:1065` comment) and `D3D9RenderDefault_DUAL` itself, neither of which
  repairs a sprite flush.
- **Independent evidence**: `163638.log:151888` shows `cop=3` with blend ON, depth ON and
  alpha-test reference 100 - no other drift - so the stage-0 state is left wrong by a prior
  pass on its own, repeatedly, in every session (5/3/1 events).

### M2 - alpha blend disabled at the device layer (REPLACE) - **rank 2, co-present**

- **Observed [V]**: `blend=0 src=5 dst=6` with `[FlushDraw3L] blend(rw=1 drv=1 dev=0)`
  on the same 8 events as M1, including 06:18:44.645. With `ALPHABLENDENABLE=0` the quad
  overwrites the destination with its RGB (alpha ignored), so the solid colour from M1 is
  painted opaque, not blended. `diffA=[66..255]` proves the vertices were not alpha-0; blend
  being off is what makes them opaque.
- **Why the existing guards do not cover it [V]**: the blend force is in
  `coronaDrawRawShield` (`corona_draw.cpp:216-232`) and the flush-boundary re-assert
  `spriteFlushAdditiveReassert` runs only `if(shield)` (`spriteFlushShield.cpp:624-628`,
  `:416`), again window-gated. `spriteFlushReapplyConsensus` writes from the rw cache; here
  the rw cache already holds the target, so nothing is written to the drifted device
  (`spriteflush_consensus.cpp:160`). `[CoronaShield]` at 06:18:47.353 shows the same drift
  seen from the corona entry (`was src=5 dst=6 blend=0`, `ztest=0->1`).
- **Not sufficient alone**: `blend=0` with `cop=4` occurs in all three logs (§4 fact 4); if
  the radial texture is sampled (MODULATE), a blend-off quad would be the texture's own
  black/alpha surround, i.e. the class-F black quad, not a coloured square. M1 + M2 together
  are what the 06:18 frame shows.

### M3 - depth test off / ZFUNC ALWAYS at the sprite draw (`zen=0 zf=8`) - **rank 3, co-present**

- **Observed [V]**: on the 06:18:44.645 flush `zen=0 zf=8`, with rw/dt holding `zen=1`
  (`062625.log:1033143-1033144`); `[CoronaDepthExit] … capture zen=1 zf=8 replayed=0` on the
  surrounding cycles (`062625.log:1024293, 1037457, 1054315`); `[SpriteDepthFix]
  CCoronas_exit depth drift (dev zen=1 zfunc=8)` at 06:18:49.379, 51.381
  (`1054314, 1059572`); `[ZState] force why=FlushZ zen=1 zfunc=4 (was 0/8)` at 44.615
  (`1032959`). The `capture zen=1 zf=8 replayed=0` tuple is 106/54/6 events in the three logs
  and is present in the `p9cakHuEYo` and `J9gQGTMFTK` cycles and absent from the clean
  `05:12:09` cycle (§3a, §3b). The in-window corona flush itself carries `zf=8`
  (`060424.log:114554`).
- **Contribution**: with the depth test disabled, sprites that should be occluded draw over
  everything - "the sky full of squares" when the camera looks at lamp coronas that are
  otherwise hidden or depth-rejected. It does **not** change the shape: a correctly sampled
  radial texture stays radial. So M3 explains visibility/occlusion and co-occurs, not the
  flat silhouette.

### M4 - radial texture absent or foreign at stage 0 (missing bind / wrong bind) - **rank 4, unmeasured**

- If stage 0 were canonical (`cop=4 ca1=2 ca2=0`) and no texture were bound, D3D fixed
  function uses white (1,1,1,1) -> a **white** solid square; with a foreign texture (e.g.
  the `vehiclelights128` atlas, 2048x2048, `hasAlpha=0`, live at 06:18:43.288
  `062625.log:1024080` and 05:10:46.707 `060424.log:229238`) it would show atlas content
  blocks. Neither is what the 06:18 flush reads (`cop=3`, not 4), and no receipt in these
  binaries carries the s0 raster pointer, tag, size or format. The new `[CoronaFlush]`
  (`coronaShield.cpp:844`) is the first receipt that can test it. The prior pass's ranking
  placed "unbound s0" first because it could not see the stage-0 ops at the frame; the
  06:18 evidence shows the stage-0 ops wrong on the frame, so M1 takes rank 1 and this drops
  to 4 (a possible contributing state when `cop=4`).

### M5 - vertex alpha / intensity - **rank 5, ruled out for the 06:18 frame**

- `diffA=[66..255] n=136` (`062625.log:1033143`): vertex alpha is present and non-zero, and
  with `blend=0` it is ignored. The point-light wrapper preserves the caller's intensity `f`
  as vertex alpha (`main_lights.cpp:220-246`, comment on the solid-cone fix), and the cone
  body can submit `f` spanning 0..255; a 0-intensity end is legitimate under additive
  blending. Nothing in the 06:18 flush points at alpha=0 or at alpha being forced to 255;
  the flat result is already explained by M1+M2.
- This axis matters for the **class-F black quad** (normal-alpha pair 5/6 painting the
  texture's opaque black surround), not for the coloured square.

### M6 - oversized quads / geometry collapse (giant triangles) - **unmeasured**

- 06:18 flush batch = 34 quads (nv=136, ni=204). Max quad size is not in the binary
  (`[SpriteQuad]` 0 lines); `main_lights.cpp:129-146` documents the receipt that will carry
  `maxSize`, `col`, `s0Bound`, `texSize`, and the note that vanilla has no upper cap on
  w/h (`ground-light-pool.md`). The 05:12:36.695 event is a 384-quad flush - the largest in
  the corpus - so a large batch is not unique to 06:18. The "giant yellow triangles" of the
  register §E (`CFXaWDcfPn` is also described as giant yellow/blue cone quads in
  `dec-survey-class-map.md:70`) have no receipt that distinguishes a triangle from a quad
  or a collapsed sprite; `[SpriteQuad]` (count/maxSize) and `[ConeReceipt]` (the 0x700817
  cone draw) are the two that can split it. With M1+M2+M3 live, a large quad/cone would
  appear as a giant untextured solid block - so the triangle sub-symptom is plausibly the
  same state on large geometry, not a separate mechanism; the logs cannot confirm.

### Ranking summary

1. **M1** stage-0 `SELECTARG2(DIFFUSE)` (radial texture ignored, flat vertex colour) - observed on the 06:18 frame, independent of blend in 163638.
2. **M2** blend disabled at device (REPLACE) - observed on the same frame; turns the flat colour opaque.
3. **M3** depth test off (`zen=0`/`zf=8`) - observed on the same frame and in the two 05:10-05:12 cycles; explains unoccluded squares, not shape.
4. **M4** missing/foreign radial texture - not excluded, unmeasured in these binaries.
5. **M5** vertex alpha - ruled out for the 06:18 frame; relevant to class F only.
6. **M6** oversized quads / giant triangles - unmeasured; no separating receipt in these logs.

---

## 6. One discriminating probe per mechanism

All probes use the current tree's receipts, which are **not in the three logs**. Required
first: a run on a binary that prints `[coronaflush_install]` / `[CoronaFlush]` /
`[SpriteQuad]` / `[CoronaDraw]` / `[CoronaDrawPost]` (the deployed `skygfx.asi` mtime
2026-12-23 19:10 was checked earlier in the single-log pass to contain those format strings;
confirm by the install lines in the new log, `coronaShield.cpp:1055-1075`,
`spriteFlushShield.cpp:688-720`). Same street/time as 06:18:44, hold the view > 10 s (the
throttles are 2-5 s), take a capture, copy `skygfx_dbg.log` before restarting.

| Mechanism | Probe (single run) | Discriminating receipt | Value that confirms | Value that refutes |
|---|---|---|---|---|
| **M1** stage-0 SELECTARG2 | Reproduce at the `CFXaWDcfPn` corner and `J9gQGTMKT`; grep the capture's frame | `[FlushDraw]` `s0(cop ca1 ca2 aop aa1 aa2)`; `[CoronaFlush]` `s0=… tex=… size=… fmt=…`; `[CoronaDrawPost]` `s0(...) tf=(r,g,b)`; `[CoronaStage0] … repair was(cop=…)` | `cop=3` (SELECTARG2) with `ca2=0` (DIFFUSE) or `ca2=3` (TFACTOR) on the square frame's flush; or a `[CoronaStage0]` line on that frame | `cop=4 ca1=2 ca2=0` on the square frame while another `[FlushDraw]` shape matches it |
| **M2** blend disabled | Same frame; bisect `spriteStateShield=0` then `coronaBlendShield=0` one per session (they gate stage-0 and blend/Z separately: `corona_draw.cpp:213-266`) | `[FlushDraw]` `blend=` + `[FlushDraw3L] blend(rw drv dev)`; `[CoronaFlush] blend/src/dst`; `[CoronaShield] was … blend=0` | `blend=0` on the frame flush with `rw=1 drv=1` (device-only) | `blend=1 src=2 dst=2` on the square frame |
| **M3** depth off | Frame has square; read `zen/zf` at the flush and at the draw; A/B `depthPrepassEnable=0` | `[CoronaDrawPost] zen zf`; `[ConeReceipt] … zen zf depth=HELD|INHERIT|DRIFT`; `[CoronaDepth] STILL DRIFT`/`FAILED`; existing `[CoronaDepthExit] capture …` | `zen=0` or `zf=8` at the draw on the square frame | `zen=1 zf=4` at the draw with the square still visible (M3 not causal) |
| **M4** texture absent/foreign | Same frame; also look at `[LightSprite]`/`[VehLight]` coexistence | `[CoronaFlush] s0=%p tex=%s size=%ldx%ld fmt=0x%lX d=%ld quads=%d`; `[SpriteQuad] s0Bound texSize`; `[CoronaDraw] texRas tex=cloud1|cloudmasked|other|null`; `[SpriteQuad] s0=NULL tag=…` | `s0=00000000` / `s0Bound=0` / `tex=other` / `size=1x1` on the square frame | `tex=cloud1 size=64x64` (or the authored radial size) with `cop=4` and the square still present |
| **M5** vertex alpha | Extract `diffA` at the frame plus `[CoronaDraw] a=/f=` and `[SpriteQuad] col=(r,g,b,a)` | `[FlushDraw] diffA=[min..max] n=`; `[SpriteQuad] col=(r,g,b,a)`; `[CoronaDraw] col=(r,g,b) f= a=` | `diffA=[0..0]` (all alpha 0) with blend ON, or `col a=0` on the largest quad | `diffA` min > 0 on the square frame (as at 06:18:44.645: `[66..255]`) |
| **M6** oversized quads / triangles | Same frame, POV at the lamp/cone fixture; collect 5 s of `[SpriteQuad]` and `[ConeReceipt]` | `[SpriteQuad] tag=ptlight count maxSize s0Bound texSize col`; `[SpriteQuad] tag=flush70CF20 count maxSize`; `[ConeReceipt]` | `maxSize` in the hundreds of px at the fixture, or `[ConeReceipt]` with col saturated | `maxSize` tens of px, matching a normal corona radius |

A single run at each of the three capture corners answers M1-M4 at once; M6 needs the
`[SpriteQuad]` 5 s aggregate which the same run produces.

---

## 7. Fix candidates (proposals only; none applied)

Ordered by evidence strength; each names the exact gate that let the observed state through.

1. **M1/M2 coverage at the flush boundary.** The stage-0 repair and the additive pair exist
   but are gated on `coronaShieldWindowActive()` (`corona_draw.cpp:200-201`) and on
   `if(shield)` (`spriteFlushShield.cpp:624-628`). The 06:18:44.645 flush has
   `win(corona=0 pl=0 body=0 flush=0)` and still rasterises a 34-quad batch with `cop=3`,
   `blend=0`. Candidate: in `SpriteFlushIndexedDraw_hook`, before the draw, treat a batch
   whose raw device stage-0 is `SELECTARG2` (`cop==3 || aop==3`) or whose device
   `ALPHABLENDENABLE==0` while the sprite batch is a translucent sprite batch as a repair
   target - apply `coronaForceStage0SpriteChain`-equivalent (`corona_draw.cpp:94-131`) and
   re-assert the additive/alpha pair through `pipeDeviceStateSet` on write-on-diff. Must be
   gated on its own INI key (the existing `spriteStateShield` / `coronaBlendShield` split at
   `corona_draw.cpp:213-266` is the pattern) and must restore the captured pre-flush state
   (`SpriteFlushShield_Capture`/`Close`, `spriteFlushShield.cpp:617-635`). Risk: the
   `0x70CF20` flush also carries non-glow 2D sprites with `fvf=0x144`; fix only the states
   that are non-canonical for a textured sprite (`cop=3`, `blend=0`) and log the pre-state,
   do not force additive globally.
2. **Close the stage-0 leak at its writers.** The tree already names the unlit callbacks as
   the leak source (`corona_draw.cpp:56-66`). Candidate: restore stage 0 (and `TEXTUREFACTOR`)
   at the end of the untextured branches in `src/rw/defaultFuncs.cpp:24-34,51-63,416-425`,
   `src/core/main_scene.cpp:167-176`, `src/render/vehiclePipe.cpp:1131-1137`, or add a
   single "sprite stage-0 pre-flush guard" at `0x70CF20` (the same hook that carries
   `[FlushDraw]`). Cheaper than forcing at every draw; no effect on world geometry.
3. **M2 device-layer consensus.** `spriteFlushReapplyConsensus` repairs from the rw cache
   (`spriteflush_consensus.cpp:160`); when rw already equals the target but the raw device
   differs (as in all 8 events), the consensus is a no-op. Candidate: read the raw device
   leg for `ALPHABLENDENABLE`/`ZENABLE` at flush entry (the probe already does,
   `spriteFlushShield.cpp:507-522`) and re-pin L3 on a diff, receipted, inside the same
   capture/close bracket.
4. **M3 depth contract outside the window.** `spriteFlushEntryDepthContract` returns when no
   window is open (`spriteflush_camera.cpp:123-126`). If the probe confirms the bad flush is
   the corona tail with `win=0` (i.e. the window close raced the flush), the fix is to keep
   the coronas window open across the deferred flush (`corona_window.cpp:508-522` says the
   level is not closed at exit and is consumed by `spriteWindowCloseResync`, armed by
   `g_coronaBodyDone`; the 06:18 sample shows the flag at 0, so the arming/close ordering is
   the suspect). This also closes the per-draw stage-0/blend gate in item 1 for the corona
   batch itself.
5. **M4 bind.** No bind fix is proposed until `[CoronaFlush] tex/size/fmt` shows a
   null/1x1/foreign raster; the source comment deliberately leaves the bind alone
   (`coronaShield.cpp:789-792`).
6. **M6.** No fix; first obtain `[SpriteQuad] maxSize` and `[ConeReceipt]` (with `[ConeCol]`
   for the cone colour) to decide whether an upper size clamp is a real need
   (`main_lights.cpp:137-141` notes vanilla has no cap).

---

## 8. Evidence index

Logs: `skygfx_dbg_2026-12-23_060424.log`, `_062625.log`, `_163638.log` (all
`E:\games\gtasa_skygfx_plus\`, build `d0886dd+1`).

| Log:line | Time | What |
|---|---|---|
| `060424.log:114554-114555` | 05:10:11.891 | in-corona-window flush: `win(corona=1)`, `src=2 dst=2 zen=1 zf=8`, `cop=4`, `fvf=0x144/28`, `nv=104`; 3L `zen(rw=0 drv=0 dev=1)` |
| `060424.log:146038-146039` | 05:10:21.935 | same, identical |
| `060424.log:227343-227344` | 05:10:46.036 | flush `nv=20` clouds `7/2 zen=0 zf=8 cop=4`; 3L `src rw=2 drv=2 dev=7` |
| `060424.log:227484` | 05:10:46.090 | `[CoronaDepthExit] CoronaWindow_Close … capture zen=1 zf=4 replayed=0` |
| `060424.log:227562-227565` | 05:10:46.127 | `CoronaBlend 2/2`; `PtLightBody was 5/6 zw=1` |
| `060424.log:229238` | 05:10:46.707 | `[LightSprite] vehiclelights128 hasAlpha=0 … src=5 dst=2` |
| `060424.log:233699-233701` | 05:10:48.037-039 | `J9gQGTMFTK` cycle: `FlushDraw nv=84 5/6 zen=1 zf=4 cop=4`; `[SpriteDepthFix] CCoronas_exit depth drift (dev zen=1 zfunc=8)` |
| `060424.log:234001, 234220-234223` | 05:10:48.100-135 | `capture zen=1 zf=8 replayed=0`; `CoronaBlend 2/2`; `PtLightBody was 5/6 zw=1` |
| `060424.log:34716-34717, 39791-39800` | 05:09:43.812, 45.844 | `cop=3` family, `nv=76/80`, `blend=0 zen=0 zf=8`, 3L `dev=0,5/6` |
| `060424.log:674920-674929, 692003-692004` | 05:12:36.695, 40.702 | `cop=3` family, `nv=1536` (384 quads) / `nv=408` (102) |
| `060424.log:1515831-1515832` | 05:17:25.971 | `cop=3` family, `nv=44` |
| `062625.log:1024080` | 06:18:43.288 | `[LightSprite] vehiclelights128 hasAlpha=0 … s0(colorop=4 carg1=2 alphaop=4 aarg1=2)` |
| `062625.log:1024292-1024296` | 06:18:43.312 | `CoronaBlend 2/2`; `capture zen=1 zf=8 replayed=0`; `PtLightBody was 5/6 zw=0` |
| `062625.log:1032048` | 06:18:44.465 | `PostFX-REPORT frame=8865` (frame end before the capture) |
| `062625.log:1032959` | 06:18:44.615 | `[ZState] force why=FlushZ zen=1 zfunc=4 (was 0/8)` |
| **`062625.log:1033143-1033145`** | **06:18:44.645** | **`CFXaWDcfPn` flush: `nv=136 batch=34 win(0,0,0,0) blend=0 src=5 dst=6 zen=0 zf=8 atest=1 aref=1 s0(cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0) fvf=0x144 stride=28 diffA=[66..255]`; 3L `blend(rw=1 drv=1 dev=0) src(rw=2 drv=2 dev=5) dst(rw=2 drv=2 dev=6) zen(rw=1 drv=1 dev=0)`** |
| `062625.log:1037456-1037460` | 06:18:45.324-325 | next cycle `CoronaBlend 2/2`, `capture zen=1 zf=8 replayed=0`, `PtLightBody was 5/6 zw=0` |
| `062625.log:1047979-1047984` | 06:18:47.353-354 | `[CoronaShield] was src=5 dst=6 blend=0 … ztest=0->1`; `PtLightBody was blend=0` |
| `062625.log:1054313-1054318` | 06:18:49.379 | `[SpriteDepthFix] CCoronas_exit … zfunc=8`; `capture zen=1 zf=8 replayed=0` |
| `062625.log:56036-56045, 211907-211916` | 06:15:21.931, 48.077 | `cop=3` family `nv=100` / `nv=784` (196 quads) |
| `163638.log:151888-151891` | 06:27:55.882-883 | `cop=3` with `blend=1 src=5 dst=6 zen=1 zf=4 atest=1 aref=100`, 3L all `rw=drv=dev`; `[CoronaShield] was 5/6 blend=1 ztest=1->1` |
| `163638.log:340073-340074` | 06:28:36.044 | `blend=0 cop=4 zen=1 zf=4` (blend-off without stage-0 drift), 3L `blend dev=0` |

Source citations: `coronaShield.cpp:363,380,424,608,633,777-856,908,962-972,1008-1075`;
`corona_window.cpp:136-162,421,475,508-522,582,609`;
`corona_draw.cpp:21,54-66,94-131,185,200-201,213-266,271-277,361,557,638,693,737,813`;
`corona_state.cpp:180,217,240`; `spriteFlushShield.cpp:329-367,416,488-635,641-668,688-720`;
`spriteflush_camera.cpp:106-139`; `spriteflush_consensus.cpp:160`;
`spriteWindow.cpp:46,61,67,97`; `main_lights.cpp:129-146,196-218,220-246`;
`rw/defaultFuncs.cpp:24-34,51-63,416-425`; `core/main_scene.cpp:167-176,1065`;
`render/vehiclePipe.cpp:1131-1137`; `d3d9types.h:573,631-638`.

Prior docs used: `screenshot-issues-register.md:226-262`; `corona-master.md`;
`blockgrid-receipts.md`; `blockgrid-bisect-runsheet.md:5`; `dec-survey-class-map.md:47,68-70,80`;
`issue-ranking.md:159-163`; `pink-yellow-halo-analysis.md:63`; `spriteflush-split-proof.md`.

---

## 9. Gaps and caveats

1. **The receipts the lane asked for as columns (s0 raster pointer, texture tag/size/format,
   quad count, maxSize) do not exist in these three logs** - the hooks are absent from the
   `d0886dd+1` binary (`[coronaflush_install]` 0 lines). `[FlushDraw]` gives raw device
   stage-0 ops/args, blend and depth, but no texture pointer; `[SpriteQuad]` (maxSize, col,
   s0Bound) is also absent. §6 is the first run that can fill those columns.
2. The 06:18:44.645 flush is **not proven to be the CCoronas 0x6FB621 / CPointLights
   0x700BCD tail flush**: its `win(...)` is `0 0 0 0` and the mid-body/other-producer
   possibility is open. `[CoronaFlush]` (`win(corona, pl, flush)`, `site=0x6FB621|0x700BCD`)
   settles it in one run.
3. `[FlushDraw]` is 2 s-throttled globally (`dbglog_throttle("flush_draw")`,
   `spriteFlushShield.cpp:505`), so a window with no receipt means "not sampled", not "not
   drifted". The 05:12:13 window (`p9cakHuEYo`) has no receipt at all; its attribution comes
   from the nearest cycles.
4. The screenshots themselves were not readable by this lane (not in `docs/reports/screenshots`,
   which holds 3 `.md` files only); pixel claims (squares, triangles, colours) are from the
   register/survey, not re-measured here.
5. `[CoronaDepthExit]`'s `capture zf=8` is common across all three logs (106/54/6 events) and
   is present in both clean-looking and bad-looking cycles; it correlates with the bad
   cycles in 05:10-05:12 but is not unique to them.
6. The 163638 session has no named class-E capture; its `cop=3` event is used only to prove
   stage-0 drift is independent of blend/depth.
7. The deployed `skygfx.asi` (mtime 2026-12-23 19:10) was checked in the earlier single-log
   pass to carry the new receipt format strings; this pass did not re-check the binary, and
   the three logs are from the older build. Confirm the install lines in the probe run
   before attributing.
