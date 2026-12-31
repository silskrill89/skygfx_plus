# Pink/yellow halo analysis - magenta foliage vs flat-yellow overexposure, Dec 22-23 logs

Lane: doc-writer (this file is the only write; everything else read-only). Date: 2026-12-23.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Purpose: correlate the ShareX captures showing (a) magenta/pink palm trees + ground
strips and (b) flat saturated yellow glowing palms / chain-link fences / street lamps
with the game logs in `E:\games\gtasa_skygfx_plus\*.log` around the same timestamps,
rank the plausible mechanisms, and give a probe per mechanism.

Tags: **[M]** measured pixels · **[V]** verified log line / source line · **[INF]**
inference · **[U]** unknown / unproven. Line numbers in `src/...` are as read in this
lane's session; the working tree is dirty (an earlier read of `buildingPipe.cpp` had the
bisect switch at `:2346`, a later read has it at `:2370`), so treat source line numbers
as approximate anchors and log timestamps as the hard evidence.

Companion docs (read, not repeated): `docs/reports/screenshot-issues-register.md`
(class D white frame, class E corona/cone halos, class G magenta foliage),
`docs/reports/whiteframe-analysis.md` (the two `[WhiteFrame]` events),
`docs/reports/dec-survey-class-map.md` (corpus survey).

---

## 0. Clock and archive mapping (verified before correlating anything)

**[V]** Two clock facts had to be pinned before any correlation:

1. **Archive name = rotation time, not the session's start.** Each
   `skygfx_dbg_YYYY-MM-DD_HHMMSS.log` is renamed when the *next* session starts, so its
   name is the end of the session it contains:

   | log file | `[SESSION] ... run` (first line) | last session line | span |
   |---|---|---|---|
   | `skygfx_dbg_2026-12-23_005040.log` | `00:43:15.303` | `[IVMode] shutdown 00:49:27.550` | 00:43:15-00:49:27 |
   | `skygfx_dbg_2026-12-23_060424.log` | `05:07:27.171` | `05:17:27.964` (last business line) | 05:07:27-05:17:28 |
   | `skygfx_dbg_2026-12-23_163638.log` | `06:26:25.469` | `[IVMode] shutdown 06:29:20.400` | 06:26:25-06:29:20 |

   The rule to apply: a capture taken at time T belongs to the file whose *embedded*
   `[SESSION]` start is <= T and whose shutdown is >= T. Do not compare T to the file
   name alone (filename 06:04:24 vs its content ending 06:04:24, filename 16:36:38 vs a
   session that ended at 06:29:20).

2. **In-log `[HH:MM:SS]` equals the screenshot clock; there is NO +1 h offset in these
   three sessions.** `43mupI1nq2.png` overlay reads `T 05:11:14.047` and the log has
   `[05:11:14.x]` lines; `otO7hajGd0.jpg` overlay reads `T 06:29:39.275` (mtime 06:29)
   and the session ends `06:29:20.400` (see caveat below). The +1 h figure from the
   earlier triage is reproducible only for the archive *name* (a file is named for the
   rotation that happens after the session), not for the timestamps inside the file.

3. **The overlay `B MM-DD HH:MM` is the binary's compile date/time** (`__DATE__` /
   `__TIME__`, `src/core/debugmenu_ui.cpp:1479-1495`). That matters because the log
   banner prints the same `skygfx build DrawSMAA-hoist d0886dd+1` string in every
   session of Dec 22-23 and cannot tell the binaries apart - the overlay can.

### 0.1 Capture -> build -> session table

| Capture | overlay T (mtime) | overlay B (build) | covering session log | window | what it shows |
|---|---|---|---|---|---|
| `gta_sa_ZEFO74RasN.png` | 00:48:16.416 | 12-22 14:09 | `..._005040.log` | 00:43:15-00:49:27 | yellow blowout **[M]** |
| `gta_sa_Zwcv2WXHzP.png` | 00:48:xx | 12-22 14:09 | `..._005040.log` | same | yellow blowout |
| `gta_sa_tQ1PdsVwgK.jpg` | 00:49 | 12-22 14:09 | `..._005040.log` | same | yellow blowout |
| `gta_sa_43mupI1nq2.png` | 05:11:14.047 | 12-23 04:54 | `..._060424.log` | 05:07:27-05:17:28 | yellow blowout + cones |
| rest of 05:09:54-05:15:12 batch | 05:09-05:15 | 12-23 04:54 | `..._060424.log` | same | mix: normal, dark, white (`q03ltsoOtM`), halo |
| `gta_sa_CFXaWDcfPn.jpg` | 06:18:44.249 | 12-23 06:04 | **none archived** (`..._061407.log` is 06:04:25-06:04:32 only) | - | giant yellow/blue cone quads; not correlatable |
| `gta_sa_otO7hajGd0.jpg` | 06:29:39.275 | 12-23 06:23 | `..._163638.log` | 06:26:25-06:29:20 | magenta palms/hedge/strips **[M]** |

**[V]** `[WhiteFrame]` count per session: 0 in `005040`, 2 (1 event, `05:09:49.720`) in
`060424`, 0 in `163638`. `[BldBisect]` count: **0 in `005040` and `060424`, 92 in
`163638`**. `pipe=ps2` `[BldBlack]` count: **0 / 0 / 17,280** (SEQ-folded 8,640).
`[VEH] code=0xC0000005` lines: 0 / 153 / 25. `texdb:` lines: 868 / 874 / 852.
`[TexDb]`, `[TexDbMiss]`, `[TexLookup]`, `[BloomInfo]`, `[PtLightCol]`, `[ConeReceipt]`,
`[CoronaSrc]`, `[BldTex]`: **0 lines in all three**.

Caveat on `otO7hajGd0`: its overlay/mtime (06:29:39) is **19 s after the last line** of
the only covering session (`[IVMode] shutdown 06:29:20.400`, file mtime 16:36 rotation).
Either a save/queue lag on the capture or a clock skew at teardown; the frame is still
nearest to the `163638` session (B 12-23 06:23 matches it), but the exact frame's log
tail is missing.

---

## 1. Magenta/pink (otO7hajGd0, 06:29:39, build B 12-23 06:23 -> `..._163638.log`)

### 1.1 What the capture measures **[M]**

`gta_sa_otO7hajGd0.jpg`, 1920x1080, in-game clock 12:09, 50 FPS:

- 13,959 magenta pixels (r>140, b>110, g<0.70·min(r,b)); bbox x 0-1917, y 135-550.
- Mean colour of those pixels: **(155, 50-70, 125-145)** (R : G : B ~ 1 : 0.39 : 0.87) -
  i.e. a magenta albedo darkened by a dim/odd-lighting factor (not pure 0xFF00FF).
- **[M]** top clusters are the horizon row of palms/hedge (x 1160-1420, y 120-200;
  blocks of 900, 895, 845, 761 magenta px at 40 px granularity) and the left palm
  (x 320, y 200); thin bands of the same hue sit on the kerb/road-marking strips.
- Near-black (r,g,b < 25) fraction **14.2 %**: the black bush/tree silhouettes and
  black billboard rectangles in the same frame.
- The healthy tree at x 1300-1450, y 380-470 measures **(70, 71, 43)** - normal green
  foliage, so this is not a global filter/tint over the frame.

The pink materials are therefore all **cutout/alpha or decal materials**: palm fronds,
hedge/ivy, painted road markings/kerbs. Opaque buildings and the arena are normal.

### 1.2 The session is a bisect-harness run **[V]**

The one thing that separates the magenta session from the two yellow sessions:

```
[06:26:58.197] [INFO ] :0 () - [BldBisect] active: 120 frames/variant, sample 1/4 frames (max 32), 5 variants
```

Source: `src/render/buildingPipe.cpp:2331-2375` (currently `kBlackMassBisect = false` at
`:2370`; the switch was `true` in the build stamped B 12-23 06:23). Variant table
`buildingPipe.cpp:2351-2358`:

| variant | name | what it does to the building draw |
|---|---|---|
| 0 | baseline | untouched |
| 1 | ps2 | the legacy PS2 callback renders the atomic instead of PBR |
| 2 | noEnv | `bldEnvReflect` treated as 0 |
| 3 | iblWhite | 1x1 white texel on s3 instead of the IBL capture |
| 4 | blendOn | alpha blend forced ON at the PBR draw |

The harness is live in the log, and it matches the captures' build stamp:

- 45 verdict groups per session-visible wrap, e.g. `06:27:09.560 ... variant=0
  frames=120 pxLuma=0.182 blackFrac=0.13`, `variant=1 ... 0.235 / 0.00`,
  `variant=2 ... 0.157 / 0.50`, `variant=3 ... 0.000 / 1.00`,
  `variant=4 ... 0.303 / 0.37`; the last two groups are `06:29:11.421` and
  `06:29:19.134` (cycle ~8 s, ~1.5 s per variant at the end of the session).
- `[BldBlack] pipe=ps2` 8,640 lines (SEQ-folded): first `06:27:01.783` tex
  `lw_seat2`, last `06:29:14.933` tex `Was_scrpyd_wall_in_hngr`; bursts
  06:27:01-03, 06:27:13-15, ..., 06:28:55-06:29:00, 06:29:13-14 = the variant-1 windows.
- The same textures alternate route between the two callbacks, which proves the
  harness is what moves them: `dt_road_stoplinea` 230 lines `ps2` / 318 `sphere`,
  `sidewgrass1` 155 / 318, `sidewgrass2` 155 / 318, `Grass` 381 `ps2`,
  `boardwalk_la` 381 `ps2`, `sjmhoodlawn41` 1,563 `ps2`, `kbpavement_test` 1,324 `ps2`,
  `crossing_law` 124 `ps2`, `dt_road` 832 `ps2`.
- `[BldBlack] pipe=ps2 why=probe ... tex='sjmhoodlawn41' ...` at `06:29:00.007` and
  `[BldBlack] pipe=ps2 ... tex='Was_scrpyd_wall_in_hngr'` at `06:29:14.933` are inside
  the variant-1 windows, seconds before the capture.

Consequence: **the magenta frame is a frame of a build whose building pipe rotates
through four interventions every 120 PBR frames, and the capture time (06:29:39) lies
19 s past the end of the log, so the variant on screen at that instant is not recorded
[U].** Extrapolating the last wrap (`06:29:19.134`) with the ~8 s cycle puts 06:29:39 in
variant 2 or 3, but that is arithmetic, not evidence.

### 1.3 What else the magenta session logs about the same materials **[V]**

- Tree alpha PS is **inert** in this build: `[TreeAlpha] draw=3/8 psBind=0 profile=0
  mul=1.000 ref=0.392 ... tex='kbtree3_test' ras=1908D3D8 64x64 fmt=22 dec=ok
  texA=255/255.0/255 ...` (`06:27:06.887`). `profile=0` => `TreeAlpha_Active` never
  binds (`src/render/treeWind.cpp:141`; gate comment `:27`). Draws 1-2
  (`alleydoor9b`, `ws_garagedoor2_green`) are logged with `ref=0.004` (ALPHAREF 1) and
  draws 3-8 with `ref=0.392` (ALPHAREF 100).
- The leaf material receipt shows an **alpha-classification split**:
  `[Tree] pbr tex='newtreeleaves128' matA=255 vtxA=0 hasAlpha=0 ps=1E9805E8 |
  rw(z=1 vtx=0 src=5 dst=6 fn=5 ref=100) drv(... ref=100) dev(... ref=100) ...
  tac=3 refDec=blend(rwFn=5 rwRef=100)` (`06:27:08.233`): the leaf texture is classified
  **hasAlpha=0 (opaque)** while ALPHAREF=100 is in force and `refDec=blend`.
- `[FlushDraw] ... aref=100 ...` (`06:27:08.709`, 28 lines, `06:27:08-06:29:13`) - the
  100 ref is circulating at sprite flushes too; the yellow sessions show `aref=1` on
  their ordinary flushes.
- `[BldMatSamp] mat0 s0 tex='newtreeleaves128' levels=1 was min=2 mag=2 mip=2
  addr=1/1 -> mip=2 wrote=0` (`06:27:06.916`); `[BldIblSamp] newtreeleaves128 s1
  was min=2 mag=2 mip=2 addr=1/1 -> ... wrote=0` (509 lines mention `newtreeleaves128`).
- Texdb: 128 unique startup `texdb: affiliate '<name>' missed (no texdb entry; chain
  stops)` lines from `06:26:44.432`; **none** is a palm/leaf/road-marking name (a
  keyword scan for palm/tree/leaf/ivy/planta/road/grass over the 128 returns only
  `BLOCK_lae2roads`, `blendrock2grgrass`, `chevron64HVa_vegasairprtland`).
- `[TACveh]` classifies **vehicle** textures only (e.g. `06:27:06.914 tex=
  'vehiclelights128' fmt=827611204 2048x2048 samples=4096 zero=0 partial=0 -> OPAQUE`);
  no TAC line exists for a palm in any of the three sessions.
- Adjacent, not causal: `[VEH] code=0xC0000005 addr=0x5B94D41D op=0(READ)
  fault=0x00000023` 25 lines from `06:28:46.304` (same guarded Im2D pass-through class
  as `060424`'s 153 lines from `05:11:35.335`, addr `0x5CC3D41D`; absent in `005040`).

### 1.4 Mechanisms ranked (magenta)

| rank | mechanism | evidence | confidence |
|---|---|---|---|
| **R1** | **Bisect variant frame** - one of variants 1/3/4 is drawing the cutout/decal materials on screen (PS2 callback for ground strips; iblWhite on s3; blend forced on at the draw for alpha materials) | `[BldBisect] active` 06:26:58.197 + 45 verdict groups + 8,640 `pipe=ps2` lines only in this session; variant table `buildingPipe.cpp:2351-2358`; pink material set = cutout/decal materials; capture 19 s after log end so variant unrecorded | medium-high that this is a harness frame; which variant is **[U]** |
| **R2** | **Stage-0 alpha / texalpha classification on cutout materials** - leaf texture classifies `hasAlpha=0` (opaque ⇒ TAC 3 / blend) while ALPHAREF=100 circulates; if a palm or marking falls into the opaque bundle its alpha-clipped texels are drawn flat (and a missing/unbound stage-0 shows magenta) | `[Tree] ... newtreeleaves128 ... hasAlpha=0 ... ref=100 ... tac=3` 06:27:08.233; `[TreeAlpha] ... profile=0 psBind=0 ... ref=0.392` 06:27:06.887; `[FlushDraw] ... aref=100` 06:27:08.709; `[BldMatSamp] newtreeleaves128 ... wrote=0` 06:27:06.916 | medium (no receipt names the bound texture on the pink frame) |
| **R3** | **Texdb miss / missing texture on the ground strips** | only 128 startup affiliate misses, none matching; no `[TexDb]`/`[TexDbMiss]`/`[TexLookup]` tag exists in these logs (`texdb_lookup.cpp:44-68,103-125` would emit `texdb: ... missed` / `[TexLookup] miss`) | low - unsupported by the logs, not excluded either |
| **R4** | **Sampler-tuple writes by `[BldIblSamp]` / `[BldMatSamp]`** (s1/s2/s3 mip 0->2, addr 1/1->3/3; `levels=1` on s0 for tree textures) | `[BldIblSamp] ibl s3 was ... mip=0 addr=1/1 -> mip=2 addr=3/3 wrote=1` 06:26:58.213; `newtreeleaves128 s1 ... wrote=0` 06:27:06.916 | low - sampler tuples change filtering, not hue; only matters if a stage ends up unbound (which collapses into R2) |
| **R5** | `[VEH]` guarded exceptions leaving partial state | 25 lines at 06:28:46+ in this session, also 153 in `060424`, 0 in `005040` | low - not required by the yellow sessions, no colour coupling shown |

Why R1 before R2: the magenta session is the only one with the harness on, and the
harness touches exactly the PBR building draw path the foliage and road strips go
through (`dt_road_stoplinea`, `sidewgrass*`, `sjmhoodlawn41`, `Grass`, `boardwalk_la`
all flip `sphere`<->`ps2`). R2 stays open because the material receipts in the same
session show a real alpha-classification oddity (`hasAlpha=0` with `ref=100`), and the
two can only be separated by a run with the harness off.

**Probes for magenta**

1. **(R1, decides it)** Rebuild with `kBlackMassBisect = false` (`buildingPipe.cpp:2370`)
   and re-capture the same beach view at the same in-game clock (12:09, Verona/Santa
   Maria). Pink gone => harness variant; pink stays => R2/R3.
2. **(R1, identifies variant)** Stamp the active variant id into the on-screen readout
   (same routine as `B` at `debugmenu_ui.cpp:1495`, fed by `bldBisectTick()`), and log
   it once per second; or run four forced-variant sessions (1, 3, 4) and capture the
   same view each time.
3. **(R2)** Add a `[BldTex]` receipt at `bldSetTexture` (`buildingPipe.cpp:286-320,481`)
   naming texdef name, raster/D3D pointer, TAC class and ALPHAREF for the pink material
   names only; expect to see whether the leaf/marking material is drawn OPAQUE with
   `ref=100`. A/B a neutral textured fallback: silhouette returns => missing/unbound
   texture, flat pink remains => shading path.
4. **(R3)** Force the texdb receipt for these names (`texdb_lookup.cpp:103-125`) and log
   the stage-0 pointer at the draw; if a lookup misses, the strip's name will appear.
5. **(R4)** Log s0..s3 texture pointers at the leaf draw on the pink frame; any NULL /
   `gpWhiteTexture` stage that the PS samples turns R4 into R2.

---

## 2. Flat saturated yellow (00:48-00:49 and 05:11:14)

### 2.1 What the captures measure **[M]**

| capture | T | near-white (>245) | saturated yellow (R>230,G>200,B<110) | mean RGB | look |
|---|---|---|---|---|---|
| `ZEFO74RasN.png` | 00:48:16 | **54.7 %** | **9.86 %** | (209,200,171) | white sky/ground, every lamp a banded yellow-orange halo, yellow-orange walls |
| `Zwcv2WXHzP.png` | 00:48 | 21.6 % | 1.57 % | (188,176,147) | same family |
| `43mupI1nq2.png` | 05:11:14 | **22.7 %** | **1.49 %** | (188,177,150) | grey/white world, cone-shaped warm sprites, 3 huge banded yellow blobs, white fence + ground |
| `q03ltsoOtM.png` | 05:11:17 | 11.4 % | 0.00 % | (148,141,134) | white frame (class D) |
| `2QIjYzdzN9.png` | 05:12:02 | 0 % | 0.00 % | (35,31,27) | normal dark night (control) |
| `otO7hajGd0.jpg` | 06:29:39 | 0.4 % | 0.00 % | (79,86,82) | magenta frame (not overexposed) |

The "flat saturated yellow" is therefore a **white-out whose additive glow is warm**:
R and G clip first, B stays lower, so the halo rings go yellow. The concentric banding
around every light is the 8-bit quantisation of a very hot radial gradient, and the
cones are point-light sprites caught in the same overexposure. There is no palm texture
in either yellow frame that is "yellow" - the yellow objects are light sprites and lit
geometry only.

### 2.2 Log evidence around the two yellow captures **[V]**

`060424` (05:11:14 capture):

```
[05:09:49.720] [WhiteFrame] src=mod out p99=0.992 mean=0.970 clip=94.4% in p99=-1.000 mean=-1.000 |
  tonemap valid=1 lut=2 exp=0.405 toe=0.550 sceneLuma=0.544 auto=0 baseExp=0.840 sceneExp=0.537
  carcols=0.976 sun=0.920 garage=1.000 minE=0.150 maxE=0.269 key=1.00 bl=0.0020 |
  cf rgba1=(92,93,56,63) rgba2=(85,22,11,63) grade=(1.076,0.916,0.791) tintLuma=0.247 tintBright=0.949 |
  passes p1[shafts=0 dof=0 bloom=1] p2[cf=1 gradeDrawn=1] p3[tonemap=1 lut=2]
  p4[ca=0.12 grain=1/0.07] p5[iv=0 hfog=1 god=1] ssao=0 smaa=1 fxaa=0 pipe=0 mb=0 cutscene=0 menu=0
[05:10:59.501] [Tonemap] TC sceneLuma=0.548 amb=(0.048,0.048,0.048) dir=(1.000,1.000,1.000)
  shadow=120 fog=52 cloud=1.00 sun=2.00 street=1.00 hour=6 wOld=14 wNew=14 wInterp=0.50 cutscene=1 interior=0
[05:11:13.236] [CoronaBlend] dev blend=1 src=2 dst=2
[05:11:13.236] [PtLightBody] additive block applied at body entry: was blend=1 src=2 dst=2 op=1 zw=0 zen=1 zf=4 ...
[05:11:13.236] [PtLightWin] enter corona=1 pl=1 body=1 flush=0 depth=1
[05:11:15.219] [FlushDraw] prim=3 nv=20 ni=30 batch=5 ... blend=1 src=7 dst=2 op=1 zw=0 zen=0 zf=8 atest=0 aref=0 ...
[05:11:15.248] [PF] FX pre-tonemap group: SunShafts->DOF->Bloom (gates: 0/0/1) in=cameraRT out=cameraRT
[05:11:15.248] [FX] Bloom enable: mips=4 threshold=1.10 intensity=0.80 ps=1E904328/1E904198/1E903C20/1E9043F0
```

`005040` (00:48:16 capture): no `[WhiteFrame]` line (probe prints only when exit
p99>0.98 on a sampled frame and is 2 s-throttled - `postfx_receipts.cpp:403-466`), but
the same blocks are present 2 s earlier:

```
[00:46:14.439] [Tonemap] cutscene exposure clamp: sceneExp 1.500 -> 1.000 (timecyc not authoritative in cutscenes)
[00:46:51.772] [Tonemap] TC sceneLuma=0.548 amb=(0.048,0.048,0.048) dir=(1.000,1.000,1.000)
  shadow=120 fog=52 cloud=1.00 sun=2.00 street=1.00 hour=6 wOld=14 wNew=14 wInterp=0.50 cutscene=1 interior=0
[00:48:13.587] [CoronaBlend] dev blend=1 src=2 dst=2 ; [PtLightBody] additive block ... ; [PtLightWin] enter corona=1 pl=1 body=1
[00:48:14.509] [PF] FX pre-tonemap group: SunShafts->DOF->Bloom (gates: 0/0/1) in=cameraRT out=cameraRT
[00:48:14.509] [FX] Bloom enable: mips=4 threshold=1.10 intensity=0.80
```

Shared-state observations:

- **[V]** The two yellow sessions' one-shot `[Tonemap] TC` receipt is identical:
  `hour=6, cutscene=1, sun=2.00, street=1.00, cloud=1.00, shadow=120, fog=52`. The
  magenta session's receipt is the normal daytime one: `06:28:33.109 [Tonemap] TC
  sceneLuma=0.513 amb=(0.038,0.003,0.000) shadow=227 fog=14 cloud=1.00 sun=0.37
  street=0.30 hour=11 cutscene=0`. `sun=2.00` and `street=1.00` against `0.37`/`0.30`
  [INF] the yellow sessions sit in a timecyc/cutscene state with warm "sun/street"
  multipliers about 5x / 3x the normal daytime values.
- **[V]** `cutscene exposure clamp: sceneExp 1.500 -> 1.000` appears in all three
  sessions (3 events each; `005040` 00:46:14/24/34, `060424` 05:09:25/35/45), so the
  clamp alone does not separate yellow from magenta.
- **[V]** `PERF [Bloom]` (ms): normal frames 0.00-0.5 ms, with spikes 14.70 ms at
  `00:46:38` (`005040`), **26.75 ms at `05:09:49`** (`060424`, the `[WhiteFrame]`
  frame), 54.92 ms at `05:12:48`. The 00:48:16 and 05:11:14 frames themselves are not
  bloom-time spikes; the bloom path was already running hot earlier in the session.
- **[V]** `[PostFX] Radiosity: ff=1 vcs=0 doRad=1 mode=1 int=35 limit=0 passes=2 debug=0`
  (`005040` 00:46:14.449, `060424` 05:09:25.125, `163638` 06:26:58.380): enabled in all
  three. `radiosityPS.hlsl` does `saturate(c*2 - limit) * intensity * passes` with
  `limit = intensityLimit/255 = 0` and `intensity = 35/255`, composited ONE/ONE
  (`postfx.cpp:2346-2378`) - capped by construction at ~0.27, so it cannot produce a
  white frame on its own.
- **[V]** `[FlushDraw] ... src=7 dst=2` (D3DBLEND 7 = DESTALPHA, 2 = ONE => `dst*(1+α)`,
  a feedback-doubling pair): 9 lines in `005040` (`00:46:40-00:47:42`), 20 in `060424`
  (`05:09:51-05:13:00`), **0 in `163638`**. It exists only in the two yellow sessions;
  which primitive it is is not named by the probe.
- **[V]** `[BloomInfo]` is 0 lines everywhere (receipt is compiled/gated off in the
  deployed binary), `input clamp` 0 lines, `[WhiteFrame]` `in p99=-1.000` - the
  pre-bloom/postfx-entry source attribution is blind (same conclusion as
  `whiteframe-analysis.md`).

### 2.3 Mechanisms ranked (yellow)

| rank | mechanism | evidence | confidence |
|---|---|---|---|
| **Y1** | **Overexposure through the bloom / pre-tonemap HDR chain**: bloom carries hot HDR to the additive composite, the tonemap LUT (ACES 2.0, `exp=0.405`) then maps a ~2.4 linear input to clipped white; warm additive glow keeps B low, so the halos turn yellow and band into rings | `[WhiteFrame]` 05:09:49.720 (`p99=0.992 mean=0.970 clip=94.4%`, `passes ... bloom=1`, `lut=2 exp=0.405`), `[FX] Bloom enable ... threshold=1.10 intensity=0.80` (00:48:14.509, 05:11:15.248), `PERF [Bloom] 26.75 ms` / `14.70 ms` / `54.92 ms`, `[M]` 54.7 % / 22.7 % white + banded yellow halos; `whiteframe-analysis.md` ranks the bloom chain first | high |
| **Y2** | **Point-light / corona additive sprites, outsized or over-bright** (yellow radial blobs, cones) | `[PtLightWin] enter corona=1 pl=1 body=1` at 00:48:13.587 and 05:11:13.236; `[CoronaBlend] src=2 dst=2`; `[PtLightBody] additive block applied ... was blend=1 src=2 dst=2`; `[FlushDraw] src=7 dst=2` only in the two yellow sessions; cones visible in `43mupI1nq2` and `CFXaWDcfPn`; register class E is FIXED-UNVERIFIED with no post-fix soft-cone capture | medium - these supply the warm colour, Y1 supplies the clipping |
| **Y3** | **Timecyc / cutscene state with 5x sun + 3x street multipliers** (`sun=2.00 street=1.00 hour=6 cutscene=1`) feeding the light colours | identical `[Tonemap] TC` one-shot in both yellow sessions (00:46:51.772, 05:10:59.501) vs normal daytime in `163638` (`sun=0.37 street=0.30 hour=11 cutscene=0`); clamp lines in all sessions | medium-low - plausible multiplier on Y1/Y2, but the receipt is one-shot and fires 87 s / 15 s before the captures |
| **Y4** | **Radiosity additive composite** (`limit=0`, `int=35`, `passes=2`) | enabled in all three sessions including the non-yellow magenta one; shader bounded at ~0.27 | low |
| **Y5** | `[VEH]` guarded exceptions (`0xC0000005`) coincident with the 05:11:35 frame burst | 153 lines in `060424` from 05:11:35.335, 25 in `163638`, 0 in `005040` (which still went yellow) | low - not necessary for the symptom |

**Probes for yellow**

1. **(Y1, decides it)** A/B `bloomEnable=0` at the same spot/time (00:48:16 and
   05:11:14 scenes). If the white-out and yellow rings disappear, the bloom carrier is
   the source; if only the halos remain, go to Y2. Deploy the already-written
   `[BloomInfo]` receipt (`postfx_receipts.cpp:513`) and fix its pre-bloom `in p99`
   sample (the `FxWhiteFrameDue` call-id fix is already in `postfx_receipts.cpp:441-466`
   and still leaves `in p99=-1`), so the pre-tonemap HDR histogram is on the line.
2. **(Y1/Y2)** A/B `coronaShield`/point-light shield off for the same scene and log
   `[PtLightCol] col/raw/sat` (0 lines today - the receipt exists per register
   `next-lanes.md:53` but is not emitted) and the sprite s0 texture name + quad
   bbox/vertex count in `[FlushDraw]`; also identify the `src=7 dst=2` flush primitive
   (only present in the yellow sessions).
3. **(Y3)** Log the per-frame timecyc `sun`/`street`/`hour`/`cutscene` instead of the
   one-shot, and A/B the cutscene exposure clamp; capture at the exact morning (hour 6)
   state that produced the identical `[Tonemap] TC` in both sessions.
4. **(Y4)** A/B `radiosityEnable=0`; expect no change (the magenta session runs the
   same radiosity and is not yellow).
5. **(Y5)** Not a probe target until Y1-Y3 are excluded.

---

## 3. What the logs cannot answer

1. The active `[BldBisect]` variant at 06:29:39 (capture is 19 s past the last line).
2. The bound stage-0 texture on the pink frame: no `[BldTex]` receipt exists in this
   build; `[TACveh]` is vehicle-only and `[Tree]` covers only the first tree atomic per
   session (bounded receipt).
3. Whether the pink ground strips are the same cutout path as the palms: the pink
   strip names (`dt_road_stoplinea`, `crossing_law`, `sjmhoodlawn41`, `sidewgrass*`)
   only show up in probe-cadence `[BldBlack]` lines, not in the frame that was captured.
4. The bloom input histogram and corona/pointlight colour at the yellow frames
   (`[BloomInfo]`, `[PtLightCol]`, `[ConeReceipt]` = 0 lines).
5. `CFXaWDcfPn` (06:18:44, B 12-23 06:04): no session log survived for it
   (`..._061407.log` covers 06:04:25-06:04:32 only).

---

## 4. Minimal probe sheet (ranked)

| # | Mechanism | Probe | One-line discriminator |
|---|---|---|---|
| P1 | R1 bisect | rebuild `kBlackMassBisect=false` (`buildingPipe.cpp:2370`), shoot the magenta view | pink gone -> harness variant |
| P2 | R1 variant id | stamp `bldBisectTick()` id in the overlay (`debugmenu_ui.cpp:1495`) + 1 Hz log | names the variant |
| P3 | R2 cutout alpha | `[BldTex]` receipt at `bldSetTexture` + neutral fallback A/B | bound tex / TAC class / silhouette returns |
| P4 | R3 texdb miss | enable `texdb_lookup.cpp:103-125` misses for strip/palm names | `[TexLookup] miss` names the material |
| P5 | Y1 bloom carrier | A/B `bloomEnable=0` same view + real pre-bloom `in p99` | white-out gone -> bloom HDR |
| P6 | Y2 light sprites | A/B corona/pointlight shield + `[PtLightCol]` + FlushDraw bbox | halos/cones gone -> sprite colour path |
| P7 | Y3 timecyc | per-frame `sun/street/hour/cutscene` log + clamp A/B | state at capture matches |

---

objective | Correlate the magenta-foliage and flat-yellow ShareX captures against the Dec 22-23 game logs, rank the mechanisms, and give a probe per mechanism | findings: (1) the archive file is named for its rotation, the embedded `[SESSION]` brackets the capture, and in-log clock = screenshot clock here (no +1 h offset); (2) the overlay `B` is the binary compile stamp (`debugmenu_ui.cpp:1479-1495`), which separates the three builds (B 12-22 14:09 / 12-23 04:54 / 12-23 06:23); (3) magenta `otO7hajGd0` maps to the only session running the `[BldBisect]` harness (92 lines, 8,640 `pipe=ps2` lines, 45 verdict groups; 0 in the other two), capture 19 s past log end so the variant is unrecorded - R1 variant frame (medium-high), R2 cutout alpha classification `hasAlpha=0` with `aref=100` / `profile=0 psBind=0` (medium), R3 texdb miss unsupported (128 startup misses, none palm/strip), R4 sampler tuples low, R5 VEH low; (4) yellow captures (00:48:16, 05:11:14) are 54.7 % / 22.7 % near-white with banded warm halos, `[WhiteFrame]` 05:09:49.720 `p99=0.992 clip=94.4% passes[bloom=1] lut=2 exp=0.405`, `[FX] Bloom threshold=1.10 intensity=0.80`, `PERF [Bloom]` spikes 14.70/26.75/54.92 ms, identical `[Tonemap] TC` `hour=6 cutscene=1 sun=2.00 street=1.00` in both yellow sessions vs `sun=0.37 street=0.30 hour=11 cutscene=0` in the magenta one, `[FlushDraw] src=7 dst=2` only in the yellow sessions - Y1 bloom/HDR overexposure (high), Y2 point-light/corona additive sprites (medium), Y3 timecyc cutscene multipliers (medium-low), Y4 radiosity bounded low, Y5 VEH low; (5) `[BloomInfo]`/`[PtLightCol]`/`[ConeReceipt]`/`[TexDbMiss]`/`[BldTex]` are present in 0 lines, `CFXaWDcfPn` has no archived session | file:line evidence: `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-23_163638.log` ([BldBisect] 06:26:58.197, 06:27:09.560, 06:29:11.421, 06:29:19.134; [BldBlack] pipe=ps2 06:27:01.783-06:29:14.933; [Tree] 06:27:08.233; [TreeAlpha] 06:27:06.887; [BldMatSamp] 06:27:06.916; shutdown 06:29:20.400; [VEH] 06:28:46.304); `..._060424.log` ([WhiteFrame] 05:09:49.720; [Tonemap] TC 05:10:59.501; [PF]/[FX] 05:11:15.248; [FlushDraw] 05:11:15.219; [VEH] 05:11:35.335); `..._005040.log` ([Tonemap] TC 00:46:51.772; [PF]/[FX] 00:48:14.509; [CoronaBlend]/[PtLightBody]/[PtLightWin] 00:48:13.587); `src/render/buildingPipe.cpp:2331-2375` (bisect, `:2370` switch), `:2351-2358` (variants), `:286-320,481`; `src/core/debugmenu_ui.cpp:1479-1495`; `src/render/treeWind.cpp:27,141,259,361`; `src/render/bld_material.cpp:67,140,159`; `src/render/postfx_receipts.cpp:403-466,513`; `src/render/postfx.cpp:2346-2378,2458`; `shaders/ps/radiosityPS.hlsl`; `src/extras/texdb_lookup.cpp:44-68,103-125`; `src/render/vehicle_state.cpp:25-96`; `docs/reports/whiteframe-analysis.md`; `docs/reports/screenshot-issues-register.md` | status: docs written, no code or source changed

Fix type: docs | Duration: 19:20-19:34 | Files: docs/reports/pink-yellow-halo-analysis.md
