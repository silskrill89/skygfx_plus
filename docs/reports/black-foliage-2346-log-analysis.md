# Black geometry / foliage / ped issues - 23:34-23:41 and 23:46-23:50 runs

Date: 2026-12-24. Lane: doc-writer (read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Sources: user report of black geometry / foliage / dark peds in screenshots `23:47:54`-`23:49:49`.

Logs read (all in `E:\games\gtasa_skygfx_plus\`):

| Log | Contents | `[SESSION]` | Last line | Lines | Bytes |
|---|---|---|---|---|---|
| `skygfx_dbg_2026-12-23_234625.log` | **the 23:34-23:41 run** (`pid=11208`) | `23:34:01.443` | `23:41:00.054` `DLL_DETACH complete` (line 95357) | 95,359 | 11,321,505 |
| `skygfx_dbg.log` | **the 23:46-23:49 run** (`pid=18268`) | `23:46:25.495` | `23:49:49.807` `DLL_DETACH complete` (line 87555) | 87,556 | 10,433,796 |
| `skygfx_dbg_2026-12-23_233401.log` | previous session's loader phase only (22:26), 312 lines | - | probe line | 312 | 25,377 |

Note on names: `skygfx_dbg_2026-12-23_234625.log` is the archive **created** at the 23:46:25 restart; its body is the 23:34:01-23:41:00 run. `skygfx_dbg.log` is the live 23:46:25-23:49:49 run (the one behind the screenshots). `skygfx_dbg_2026-12-23_233401.log` is an empty-ish prior session and contains none of the requested tags.

Build truth for **both** runs: `skygfx build DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)` (`..._234625.log:4`, `skygfx_dbg.log:4`; `[SESSION]` at `:2`). `git status` at 01:02-01:07 UTC shows the working tree heavily modified over HEAD `24d911a` (fix files mtime 00:51-01:04); **no log in the game directory is newer than `skygfx_dbg.log` (mtime 23:49)**. None of the landed fixes (alpha-exit raw pin, legacy sync hook, ambient freeze, cone clamp) has a live run yet - every statement below is pre-fix.

Tags: **[V]** verified in the log, **[INF]** inference, **[U]** unverified / not observable from these logs.

---

## 0. TL;DR

- **[V] The cutscene window `23:47:54`-`23:48:23` is exterior (`[InteriorSun] active=0 reason=exterior` x29, `[SunBasis] ... override=0` x29), 17,979 lines, dominated by `[PedAmbient]` 5,619 / `[PBR-Ambient]` 3,761 / `[CamSwap]` 3,147 / `[TACveh]` 1,046.** The interior at `23:47:10`-`23:47:32` (`currArea=14`, `[CutsceneHook]` at line 883) is already closed; the cutscene camera itself runs to `23:48:53.040` (`[CamSwap]` last line).
- **[V] Dark peds have a direct log mechanism: within the cutscene window `[PedAmbient]` serves two different ambient values to different spans - 1,406 of 5,619 spans get `out=0.202` ("tc" path, `in=0.043/0.046/0.048` floored to `0.202`) while 1,406 get `0.246 (game)`, 1,147 get `0.236 (tc)`, 987 get `0.274 (game)`, 573 get `0.262 (tc)`.** `[PBR-Ambient]` mirrors it: `raw=(0.048,...)` constant, `final=(0.202,...)` on 2,248 of 3,761 lines and `0.236/0.262/0.274` on the others. This is the same per-span split the sibling `ped-interior-flicker-analysis.md` proves for the 23:40 gameplay interior. **Targeted by the landed ambient freeze** (`pipeline_ambient.cpp:236-355`).
- **[V] The giant black wedges are NOT attributed by any receipt in the cutscene window.** `[BldBlack]` 0, `[BldBlackSum]` 0, `[BldTex]` 0, `[DoorWall]` 0, `[Tree]` 0, `[BldMat]` 0, `[TreeAlpha]` 0, `[TacClass]` 0 in `23:47:54`-`23:48:23`. `[BldBlack]` exists only at `23:47:10`-`23:47:30` (interior) and from `23:48:38` (post-cutscene `sphere`), and all 60 live-run lines are `probe=1` (first-32-draws budget); `[DoorWall]` exists only at `23:47:10` (8 lines). The building-PBR-black class is **silent** in the receipt's own design (`buildingPipe.cpp:3925-3936` documents exactly this case: a black mass whose texture is sampleable, matCol white, ambient healthy).
- **[V] Six state-drift families are live in the cutscene window** - `[PipeState] alpha exit drifted pin` x6 (every 10 s), `[ShadowState]` 61 lines with nonzero `drift=` and `srcA/dstA`/`atest` mismatches at `bld_shadow_in`, `[FlushShieldReapply]` 37 lines (`src dev 5->2`, `7->2`, `dst dev 6->2`, `zen 0->1`, `zw 1->0`), `[ZState] zwrite why=veh_glassLight on=0 (was 1)` x12, `[CMP2]` 15 identical `blend=0 src=1 dst=2 zen=1 zw=0 zf=4 stencil=1` lines, `[VehBlack]` 14 lines (`copcarla92interior128`, `matCol=(0.00,0.00,0.00)`, `base=0.003`, `c22=(0.250,0.040,1.000,0.000)`). **Partially targeted by the landed alpha-exit raw pin (`pipeline_state.cpp:1126,1269-1307`) and legacy sync hook (`shadowContract.cpp:1812-2163`).**
- **[V] Magenta foliage has no receipt evidence in either run.** `[Tree]` = 0 (throttle tag `tree_state`, `bld_receipts.cpp:109`, called from `buildingPipe.cpp:2066,3873`); `[BldMat]` = 0 (`bld_material.cpp:474,550`); `[TreeAlpha]` = 8 lines once, at `23:47:32.995-33.029` only (`kb_ivy2_256`, `planta256` decode `fmt=21` (A8R8G8B8) `dec=ok`, `texA=0/124.9/255` and `0/71.0/255`, `ref=0.392`, `final~=(0.050,0.059,0.026)` / `(0.028,0.035,0.020)` - dark green, **not** magenta). Foliage-related `[TexDbMiss]` exists only as `site=tree tex='veg_bevtreebase' -> faketexinfo` (1 line, 23:49:03) and 4x `sidewgrass1` `-> faketexinfo` at 23:48:13/18. Startup `texdb: texture ... missed` lists 32 names in both runs, including `gras07Si`, `fuzzygrass2`, `veg_leaf`, `Grass`, `hedgealphad1`, `golf_hedge1`, all at `23:47:03.9`-`23:47:07.7` (load phase).
- **[V] Block-grid: no receipt in either run beyond the steady `[GridProbe] ibl_capture tex=480x270` once per 10 s (16 lines per run, identical), which the earlier blockgrid reports already covered.** Not touched by any landed fix.

---

## 1. Run facts

| Fact | 23:34 run (`..._234625.log`) | 23:46 run (`skygfx_dbg.log`) |
|---|---|---|
| Session / pid | `23:34:01.443` `pid=11208` (`:1-3`) | `23:46:25.495` `pid=18268` (`:1-3`) |
| Build | `DrawSMAA-hoist d0886dd+1` | `DrawSMAA-hoist d0886dd+1` |
| End | `23:41:00.054` `DLL_DETACH complete` (`:95357`) | `23:49:49.807` `DLL_DETACH complete` (`:87555`) |
| `[CutsceneHook]` | `23:34:21.024` (`:881`) `skinPipe=07F16088 pAmbient=07F24174 dualPassDefault=0 dualPassPed=0 pedTexResync=1 defaultCbShaderHygiene=1 zwriteThresholdPed=128` | `23:47:10.326` (`:883`) same field values, `skinPipe=07D26088 pAmbient=07D34174` |
| Interior cutscene `currArea=14` | `23:34:21.0`-`23:34:44.0` | `23:47:10.39`-`23:47:32.7` |
| Exterior cutscene/gameplay after | `23:34:44`-`23:41:00` (gameplay interior `23:40:03.6`-`23:40:09.7`) | `23:47:32.7`-`23:48:53.0` cutscene camera, then gameplay to `23:49:49` |
| Shadows | `[Shadows] mode=1 (legacy) from ini=1 contract=0` (`..._234625.log` startup) | same (`mode=legacy(1)`) |
| `[ShadowBias]` | `enabled=0 lift=1.00 slope=1.00` (1 line) | same, `23:46:25.498` (1 line) |
| Warnings/errors | none | none (`grep -E "\[(WARN|ERR|ERROR) *\]"` = 0) |

Screenshot window used below: `23:47:54.000`-`23:48:23.999` in `skygfx_dbg.log` (lines ~36050-54000; `[PostFX] ColourFilter_Modern` frames 4284-~4550).

---

## 2. Counts

Whole-run counts (`grep -c "\[tag\]"`), and window counts (`awk` on the first column, `23:47:54`-`23:48:23` inclusive):

| Tag | 23:34 run | 23:46 run | Cutscene window 23:47:54-23:48:23 | First seen (live) |
|---|---|---|---|---|
| `[BldBlack]` | 75 | 60 | **0** | `23:47:10.326` (42 lines in that second), `23:47:16/20/22/30`, `23:48:38+` |
| `[BldBlackSum]` | 31 | 4 | **0** | `23:47:10.326` (`:906`) |
| `[BldTex]` | 18 | 12 | **0** | `23:47:10.326` |
| `[TexDbMiss]` | 58 | 60 | 5 | `23:47:10.327` |
| `[TacClass]` | 64 | 64 | **0** | `23:47:10.392` |
| `[TACvehSum]` | 29 | 31 | 6 | `23:47:15.396` (`:4296`) |
| `[Tree]` | 0 | 0 | 0 | never |
| `[BldMat]` | 0 | 0 | 0 | never (only `[BldMatSamp]` 13/10) |
| `[BldIblSamp]` | 48 | 50 | 6 | `23:47:10.392` |
| `[WallDepth]` | 2646 (1322 `NODEPTH`) | 63 (29 `NODEPTH`) | 1 (`NODEPTH dt_road_stoplinea`, `:36882`) | `23:47:10.392` |
| `[TreeAlpha]` | 8 | 8 | **0** | `23:47:32.995` (`:16287-16294`) |
| `[PedWhite]` | 59 | 45 | 2 | `23:47:10.329` |
| `[PedTex]` | 17 | 17 | 3 | `23:47:10.329` |
| `[PedAmbient]` | 40244 | 28820 | 5619 | `23:47:10.x` |
| `[PBR-Ambient]` | 22498 | 20676 | 3761 | `23:47:10.x` |
| `[InteriorSun]` | 140 | 154 | 29 (all `active=0 reason=exterior`) | `23:47:10.439` |
| `[SunBasis]` | 141 | 154 | 29 (all `override=0`) | `23:47:10.444` |
| `[CMP2]` | 88 | 94 | 15 | `23:47:10.395` |
| `[ShadowState]` | 305 | 322 | 61 | `23:47:07.773` |
| `[ShadowBias]` | 1 | 1 | 0 | `23:46:25.498` |
| `[FlushShieldReapply]` | 110 | 176 | 37 | `23:47:28.986` |
| `[VehBlack]` (extra) | n/a | 57 | 14 | `23:47:28.979` |
| `[BldShadow]` (extra) | n/a | 64 | 21 | `23:47:10.x` |
| `[ZState]` (extra) | n/a | 183/216 | 42 | `23:47:10.x` |
| `[PipeState]` (extra) | n/a | 33 | 6 | `23:47:10.330` (`:949`) |

Whole-run top tags live (context): `[PedAmbient]` 28820, `[PBR-Ambient]` 20676, `[CamSwap]` 11685, `[TACveh]` 3734, `[PBRConst]` 3508, `[VehiclePBR]` 3248, `[BldDedup]` 3090, `[CopPaint]` 424, `[WheelSpec]` 332, `[ShadowState]` 322, `[VehLight]` 299, `[PostFX]` 217, `[ZState]` 216, `[FlushShieldReapply]` 176, `[SunBasis]` 154, `[InteriorSun]` 154, `[PipeLights]` 152, `[CMP2]` 94, `[BldEntity]` 73, `[TacClass]` 64, `[TexLookup]` 64, `[BldShadow]` 64, `[WallDepth]` 63, `[TexDbMiss]` 60, `[BldBlack]` 60, `[VehBlack]` 57, `[BldIblSamp]` 50, `[PedWhite]` 45, `[PipeState]` 33, `[WallDepthSum]` 31, `[TACvehSum]` 31.

---

## 3. Samples (verbatim, cutscene window unless stated)

### 3.1 `[PedAmbient]` / `[PBR-Ambient]` - per-span split, exterior cutscene

```
[23:47:54.001] [PBR-Ambient] raw=(0.048,0.048,0.048) final=(0.202,0.202,0.202) game=(0.043,0.043,0.043) floor=0.202
[23:47:54.002] [PedAmbient] in=(0.043,0.043,0.043) out=(0.202,0.202,0.202) src=tc
[23:47:54.007] [PBR-Ambient] raw=(0.048,0.048,0.048) final=(0.236,0.236,0.236) game=(0.236,0.236,0.236) floor=0.202
[23:47:54.007] [PedAmbient] in=(0.236,0.236,0.236) out=(0.236,0.236,0.236) src=tc
[23:47:54.007] [PedAmbient] in=(0.246,0.246,0.246) out=(0.246,0.246,0.246) src=game
[23:47:54.022] [PBR-Ambient] raw=(0.048,0.048,0.048) final=(0.202,0.202,0.202) game=(0.000,0.000,0.000) floor=0.202
```
Distribution over 5,619 spans: `out=0.202` 1406 (all `src=tc`, `in=0.039..0.048`), `0.246` 1406, `0.236` 1147, `0.274` 987, `0.262` 573, rest `0.215..0.264` singles. `[PBR-Ambient]` 3,761: `final=(0.202)` 2,248, `0.236` 919, `0.262` 560, `0.248/0.247` 8/8, rest singles; `raw` is `0.048` on every line, `game=(0.000)` on 842 and `game=(0.043..0.048)` on ~1,400.
Same two-value split at `23:47:59.157-162` (`:36004-36018`): `final=0.202` then `final=0.262`, `in=0.262 out=0.262`, `in=0.274 out=0.274`.
Post-cutscene comparison `23:49:00`-`23:49:30`: `in=0.315 out=0.315`, `0.250`, `0.180->0.250`, `0.204->0.250`, `0.426` - the low side is still floored/raised (`0.202`/`0.250`) while the high side is 0.274-0.426, i.e. the split does not end with the cutscene.

Baseline in the 23:34 interior cutscene (`..._234625.log` 23:34:21-44, per sibling doc): `in=0.103 x3492 / 0.000 x3491`, `out=0.202` constant (the floor masks it).

### 3.2 `[VehBlack]` - black vehicle material in the cutscene (present in both runs and all through the window)

```
[23:47:55.209] [VehBlack] frame=33961 tex='copcarla92interior128' surf=174 s1=07D5B0D8 s3=1A1473E8 c22=(0.250,0.040,1.000,0.000) c23=(0.000,0.200,1.000) envEff=1.000 shine=0.900 mask=0 layers=255 ibl=1 base=0.003 matCol=(0.00,0.00,0.00)   (:33272)
```
14 lines in the window, 57 run-wide: almost all `copcarla92interior128`, `base=0.003`, `matCol=(0.00,0.00,0.00)`; also `vehiclegrunge256` (`base=0.000`) and `vehiclepoldecals128` (`base=0.000`). Two lines at `23:47:28.979/31.022` are `tex='' surf=0 matCol=(1,1,1) base=1.000`. Emitted at `vehiclePipe.cpp:3050` when `baseTerm < 0.01f`.

### 3.3 `[PipeState]` alpha-exit drift and `[StateCoh]`

```
[23:47:10.330] [PipeState] alpha exit drifted pin: vtx=1 src=5 dst=6 ref=1 fn=7 op=1 epoch=53      (:949)
[23:47:20.330] [PipeState] alpha exit drifted pin: vtx=0 src=5 dst=6 ref=0 fn=5 op=1 epoch=125569
[23:47:30.329] [PipeState] alpha exit drifted pin: vtx=1 src=5 dst=6 ref=0 fn=5 op=1 epoch=278236
[23:47:40.329] [PipeState] alpha exit drifted pin: vtx=1 src=5 dst=6 ref=2 fn=5 op=1 epoch=461897
[23:47:50.330] [PipeState] alpha exit drifted pin: vtx=1 src=5 dst=6 ref=2 fn=5 op=1 epoch=642720
[23:48:00.329] [PipeState] alpha exit drifted pin: vtx=0 src=5 dst=6 ref=2 fn=5 op=1 epoch=788927   (:36720)
[23:48:10.331] [PipeState] alpha exit drifted pin: vtx=0 src=5 dst=6 ref=0 fn=5 op=1 epoch=932284
[23:48:20.345] [PipeState] alpha exit drifted pin: vtx=0 src=5 dst=6 ref=0 fn=5 op=1 epoch=1062567
```
21 `alpha exit drifted pin` lines run-wide plus 11 `[PipeState] L3 drift: state=.. want=.. live=.. epoch=..` lines (states 14, 19, 22, 24, 25, 27, 168, 207). `[StateCoh] alpha-exit restore!=pin` never printed (only printed when `deviceAtPin` is true, `pipeline_state.cpp:1293-1305`). No `[PipeState]` line falls between `23:47:10.330` and `23:47:20.330` (i.e. none inside the interior cutscene `23:47:10.39`-`23:47:32.7`); the drift starts with the first ped draw at `23:47:10.330` and repeats on a 10 s cadence.

### 3.4 `[ShadowState]` / `[BldShadow]` / `[ZState]` / `[FlushShieldReapply]` / `[CMP2]`

```
[23:48:00.447] [ShadowState] bld_shadow_in | dev stencil(en=0 func=4 ref=1 mask=0xFFFFFFFF wmask=0xFFFFFFFF fail=1 zfail=1 pass=1) z(en=0 func=8 write=0) | drv ... same ... drift=0x200000
[23:48:00.447] [ShadowState] bld_shadow_in | blend dev(en=1 src=5 dst=6 op=1 sepA=0 srcA=5 dstA=6 opA=1 cwr=0x7) atest dev(en=1 ref=1 func=5) | rw(cull=2 zwrite=0 vtxA=1 afunc=5 aref=0)   (:36846)
[23:48:02.454] [ShadowState] bld_shadow_in | blend dev(... srcA=5 dstA=1 opA=1 cwr=0xF) atest dev(en=0 ref=2 func=5) | rw(cull=2 zwrite=1 vtxA=1 afunc=5 aref=2)
[23:48:06.455] [ShadowState] bld_shadow_out | ... atest dev(en=1 ref=2 func=5) | ...
```
Drifts printed in the window (non-`0x000000`): `0x400`, `0x000400`, `0x100400`, `0x200000`; `bld_shadow_in` at `23:48:00.447` enters with `z(en=0 func=8 write=0)` and `aref=0` while rw says `aref=0/afunc=5` with `cwr=0x7`; at `23:48:02.454/04.456` `dstA=1` vs rw `dstA=6` and `atest dev(en=0)` vs `rw afunc=5`. `[BldShadow]` 21 lines: `in=0 out=0 mode=1 mask=00000400/00100400/00200000 tex=00000000` on 8 of them, the others with `mask=00000000 tex=<ptr>`.
`[ZState]` in window: `zwrite why=veh_glassLight on=0 (was 1)` x12; `restore why=rawGeom zen=1 zfunc=8 zwrite=1 (was 0/8/0)` x13; `force why=ped_entry zen=1 zfunc=4 (was 0/8)` x8; `force why=FlushZ zen=1 zfunc=4 (was 0/4|0/8)` x3.
`[FlushShieldReapply]` in window: `src dev 5->2` x8, `src dev 7->2` x6, `dst dev 6->2` x8, `blend dev 0->1` x5, `blend rw 1->0` x2, `zen dev 0->1` x5, `zen dev 1->0` x1, `zw dev 1->0` x2 (`consensus` tags).
`[CMP2]` 15 lines all identical `site=71167F blend=0 src=1 dst=2 zen=1 zw=0 zf=4 stencil=1 sinfunc=8 sref=0 ... cop=3 s0=00000000(null) vcol=27000000`, every 2 s; outside the window the same tag shows other tuples (`src=2 dst=2`, `src=5 dst=6`, `cop=4`).
`[ShadowBias] enabled=0` (1 line at startup, none in window).

### 3.5 `[SunBasis]` / `[InteriorSun]` / `[BldIblSamp]` / `[WallDepth]` in the window

```
[23:47:54.579] [SunBasis] idx=1 sun0=(0.909296 -0.376310 0.177686) basis0=(front -0.91665 0.37935 side 0.19120 0.46200 disp -0.45465 0.18815) stencil0=(-0.7371 0.3050 -0.6031) latched=(-0.7371 0.3050 -0.6031) override=0
[23:47:54.690] [InteriorSun] active=0 reason=exterior
[23:47:54.x]   [BldIblSamp] ibl s3 tex=1A1473E8 levels=1 was min=2 mag=2 mip=0 addr=1/1 -> min=2 mag=2 mip=2 addr=3/3 wrote=1   (5 of the 6 in-window lines are `wrote=1`, 1 is `wrote=0`)
[23:48:00.481] [WallDepth] pbr NODEPTH tex='dt_road_stoplinea' ps=0D036360 matA=255 hasAlpha=0 zw(rw=1 drv=1 dev=1) zen(rw=1 drv=1 dev=1) zf(drv=4 dev=4) atest(dev=1 fn=8 ref=2 | rw fn=8 ref=2) blend(dev=1 src=5 dst=6 | rw vtx=0 src=5 dst=6)   (:36882)
```
All 29 `[SunBasis]` in the window are `override=0`, `sun0=(0.909296 -0.376310 0.177686)`, `stencil0==latched`. All 29 `[InteriorSun]` are `active=0 reason=exterior` - the interior-sun override is not active during the wedges.

`[WallDepth]` run-wide: live 63 lines / 29 `NODEPTH`, 23:34 run 2646 lines / 1322 `NODEPTH`. The 23:34 flood is `NODEPTH tex='sjmhoodlawn41'` x1239, 1299 of them in the `23:40` bucket (first at `:60851` `craproad7_LAe7`, `:61069` `lw_seat2`); in the live run the NODEPTH names are mostly `sjmhoodlawn41` (at `23:48:38` etc.).

### 3.6 `[PedTex]` / `[PedWhite]` (cutscene window)

```
[23:48:00.329] [PedTex] stage0 mismatch cache=07D58C68(white) dev=105CE098 -> mat='g1_copy' ras=1C4F37C0 (atomic=19954630 mats=1)   (:36722)
[23:48:10.331] [PedTex] stage0 mismatch cache=1C4F2E78 dev=1A142580 -> mat='tenpenny' ras=1C4F3DF0 (atomic=1FEF6AB4 mats=1)
[23:48:20.344] [PedTex] stage0 mismatch cache=1C4F2E78 dev=1A142580 -> mat='tenpenny' ras=1C4F3DF0 (atomic=1FEF6AB4 mats=1)
[23:48:15.xxx] [PedWhite] ... postDev=1F4D3DC0 ... name='g1_copy'  (2 lines, only g1_copy in window)
```
`[PedTex]` = the stage-0 cache/device mismatch repair log (`chars_texture.cpp:264`); `[PedWhite]` = white-latch receipt (`chars_texture.cpp:69`), logged when the bind to install would be white/rasterless or the device already holds white. For `g1_copy` the cache holds `white` (`07D58C68`) and the device holds `105CE098` (= gpWhiteTexture's D3D, see `[BldBlack] @hite d3d=105CE098` at `23:47:10.327`): the device held white while the material expects `g1_copy`. `tenpenny` mismatches are cache=device-different-pointer repairs, not white. Run-wide `PedTex` 17 lines: `bogman` (`cache=NULL dev=NULL`), `CJ_CASE_BROWN`, `pulaski`, `stew`, etc.

### 3.7 `[BldBlack]` / `[BldBlackSum]` / `[BldTex]` - interior `23:47:10`-`23:47:30`, then post-cutscene `23:48:38+`

23:46 run, `[BldBlack]` by pipe/why (all `probe=1`): `sphere why=unknown` 19, `interior why=unknown` 9, `pbr why=black-tex` 18, `pbr why=unknown` 14. 23:34 run: `sphere why=unknown` 33, `interior why=unknown` 10, `pbr why=black-tex` 18, `pbr why=unknown` 14.

```
[23:47:10.326] [BldBlack] pipe=sphere why=unknown probe=1 verdict=unknown tex='CJ_AIR_1' ... matCol=255,255,255,255 surfA=1.000 surfD=1.000 c4=(0.2020,0.2020,0.2020) c24=- rawAmb=(0.2020,0.2020,0.2020) tcAmb=(0.000,0.000,0.000) floored=0 vsLum=0.2020..0.8879 n=72 dn=(1.00,0.00) tac=-1 vs=0D0365B8 ps=0D036D88 geom=72/56 r=1.5 dedupe(bind=0 const=0 tex=0) hasAlpha=0 zw(rw=1 dev=1) blend(dev=0 src=5 dst=6) atomic=1FB40380
[23:47:10.392] [BldBlack] pipe=pbr why=black-tex probe=1 verdict=black-tex tex='CJ_AIR_1' ras=19793700 d3d=1B040630 matCol=255,255,255,255 surfA=1.000 surfD=1.000 c24=(0.2020,0.2020,0.2020) rawAmb=(0.2020,0.2020,0.2020) tcAmb=(0.000,0.000,0.000) floored=0 vsLum=0.2020..0.8879 n=72 dn=(1.00,0.00) tac=1 vs=0D036680 ps=0D036360 ibl=1 env=(1.00,0.000,0.150) geom=72/56 r=1.5 dedupe(bind=1 const=0 tex=0) hasAlpha=0 zw(rw=1 dev=1) blend(dev=0 src=5 dst=6) atomic=1FB40380   (:999)
[23:47:10.326] [BldBlackSum] pipe=sphere n=1 material-zero=0 no-texture=0 ambient-zero=0 black-tex=0 unknown=1   (:906)
[23:47:10.326] [BldTex] name='CJ_AIR_1' fmt=827611204 matCol=255,255,255,255 c4=(0.2020,0.2020,0.2020) d3d=1B040630
[23:49:10.568] [BldBlackSum] pipe=sphere n=11 ... ; pipe=interior n=9 ... ; pipe=pbr n=32 material-zero=0 no-texture=0 ambient-zero=0 black-tex=18 unknown=14   (:71888)
```
Notes:
- `pipe=pbr n=32` is the sum of the first-32-draw probe budget (`BLD_RECEIPT_DRAWS = 32`, `buildingPipe.cpp:2722`), **not** a rate: all 32 PBR probe draws happened at `23:47:10` (18 `black-tex`: `CJ_AIR_1` x4, `cj_TILL2` x2, `CJ_red_COUNTER` x2, `cj_sheetmetal2` x2, `CJ_AIRPLOGO` x8; 14 `unknown`: `@hite` x6, `CJ_STROLLY` x8). The other 4 `[BldBlack]` lines before the cutscene window are single `pipe=interior why=unknown probe=1` lines at `23:47:16.334` (`CJ_STROLLY`), `23:47:20.338` (`CJ_AIR_1`), `23:47:22.340` (`CJ_AIR_1`), `23:47:30.352` (`LOD_SFSE_dirt`). `sphere`/`interior` `n=` in `[BldBlackSum]` grows by 1 per throttled verdict window (all `unknown`).
- `why=black-tex` textures are DXT1 (`fmt=827611204` = `0x31545844`), `tac=1` = `TAC_OPAQUE` (`texalpha.h:24-27`), `vsLum` 0.20-0.89 (not black in the VS), so the verdict is the texture side of the taxonomy; `[BldBlackSum]` counts it as `black-tex` on 18 of 32 probe draws, **all interior (`CJ_AIR_*`, `cj_TILL*`, `CJ_red_COUNTER`, `CJ_sheetmetal2`, `CJ_STROLLY`)** - the airport interior set, at `23:47:10`, not at `23:47:54`+.
- `[BldTex]` 12 lines live (18 in 23:34): `CJ_AIR_1` fmt=DXT1, `cj_TILL2` fmt=22 (X8R8G8B8), `@hite` fmt=22, `CJ_red_COUNTER` fmt=22, `CJ_STROLLY` fmt=DXT3 (`861165636`), `LOD_SFSE_dirt` fmt=DXT1.
- `[BldBlack] pipe=sphere` after the cutscene (`23:48:38` `sjmhoodlawn41`, `23:48:55`-`23:49:24` `craproad5_LAe`/`craproad6_LAe`/`cj_sheetmetal`, `23:49:29` `backalley1_LAe`, `23:49:31-35` `sjmhoodlawn9s`) are `why=unknown probe=0` - throttled verdict lines with no test fired.
- `[BldMat]` (per-draw device-readback receipt, `bld_material.cpp:530`) = 0 lines in both runs; it is bound to `buildingPipe_uploadSurfProps` (`:550`) and gated on `diagLevel` (`:474`). `[BldMatSamp]` (sampler-state memo, 32-entry cap) has 10 lines live / 13 in 23:34, all `wrote=0` except none.

### 3.8 `[TexDbMiss]` / `[TacClass]` / `[TACvehSum]` / `[TreeAlpha]`

`[TexDbMiss]` live 60 lines: 56 `site=bld ctx=pbr:no_texinfo -> fallback=faketexinfo`, 1 `site=bld pbr:no_texture -> white` (`'(null)'`), 1 `site=bld sphere:no_texture -> white`, 1 `site=tree ctx=pbr:no_texinfo -> faketexinfo` at `23:49:03.050` `veg_bevtreebase`, 1 `cap reached (32 distinct), further misses throttled to 1 per 5s`. Common repeated names (every 5 s): `sidewgrass1` x4, `dt_road_stoplinea` x4, `craproad5_LAe` x4. In the cutscene window: `dt_road_stoplinea` (23:47:58, 23:48:03), `BBoardBack` (23:48:08), `sidewgrass1` (23:48:13, 23:48:18, `:45154`, `:47735`). The 23:34 run has no `site=tree` line (its 58: 55 bld no_texinfo, 1 bld no_texture, 1 bld sphere no_texture, 1 cap notice at `23:34:44.073`).

`[TacClass]` 64 lines (both runs, identical name set), mostly at `23:47:10` with later ones at `23:47:22.114` (`vehiclesteering128`), `23:47:28.983/985` (`cm_stnsfse02LOD`, `LODoldpaintedyello_b`), `23:47:33.011/015` (`steel64`, `santaco6`): `class=1 dxtA=0 bin=1` (= `TAC_OPAQUE`) 58, `class=2 dxtA=1 bin=0` (= `TAC_CUTOUT`) 2 (`steel64`, `santaco6`), `class=3 dxtA=1 bin=0` (= `TAC_FADED`) 4 (`CJ_STROLLY`, `vehiclesteering128`, `cm_stnsfse02LOD`, `LODoldpaintedyello_b`). Names include `GRASSLOD`, `ASJMSFSE94`, `CJ_AIR_1`, `CJ_AIRPLOGO`, `CJ_STROLLY`, `cj_TILL2`, `cj_sheetmetal2`, `CJ_red_COUNTER`, `LOD_*`, `vehiclegrunge256`, `taxi92interior128`. **`kb_ivy2_256` and `planta256` are not in the list** - foliage is never TAC-classified in these runs.

`[TACvehSum]` (every 5 s): steady misses 0-32 in the interior, then `23:47:35.420` `draws=200681 hits=198951 miss=1730 evict=1178 unique=256` (`:18277`), `23:47:40` `miss=646 evict=582`, `23:48:15` `miss=1620 evict=1589`, `23:48:20` `miss=2048 evict=1993` (cutscene, low hit rate relative to earlier 0-miss windows), `23:48:25` `miss=2264`, then subsides. `unique=256` from `23:47:35` onward = cache capacity reached. 23:34 run mirrors it (`23:34:46` `miss=1576`, `23:35:23` `miss=3757`). `[TACveh]` per-texture lines are budgeted (`4 classification lines suppressed (budget 6/frame)`).

`[TreeAlpha]` (8 lines, live `:16287-16294`, identical text in both runs modulo pointers):

```
draw=1/8 ref=0.004 tex='alleydoor9b' 256x256 fmt=827611204 dec=skip-fmt texA=-1/0.0/-1 ... final~=(0.302,0.302,0.302) (final=vcol: tex rgb not decoded)
draw=2/8 ref=0.004 tex='ws_garagedoor2_green' 128x128 fmt=827611204 dec=skip-fmt ... final~=(0.229,0.229,0.222)
draw=3/8 ref=0.392 tex='kb_ivy2_256' 128x128 fmt=21 dec=ok texA=0/124.9/255 preAvg=(64.7,64.7,64.7) vcol~=(0.366,0.366,0.366) final~=(0.050,0.059,0.026)
draw=4/8 ref=0.392 tex='planta256'   128x128 fmt=21 dec=ok texA=0/71.0/255  preAvg=(42.7,42.7,42.7) vcol~=(0.292,0.292,0.292) final~=(0.028,0.035,0.020)
draw=5..8: kb_ivy2_256 (x1), planta256 (x3), same fields
```
`psBind=0` on all 8 (TreeAlpha PS not bound at those draws), `profile=0`, `mul=1.000`, `ambRaw=c24=(0.202,0.202,0.202)`. Note `final~` for the two foliage textures is dark green (0.03-0.06) with un-premultiplied `vcol~` 0.29-0.37 - the receipt's own formula divides texture alpha into the colour; it is a brightness signal, **not** a magenta signal.

---

## 4. What the logs say about each reported symptom (23:47:54-23:49:49)

### 4.1 Dark peds in the cutscene - **proven mechanism, targeted by the landed freeze**

- `[PedAmbient]` (5,619 spans in window) and `[PBR-Ambient]` (3,761) alternate between the floored `0.202` path and `0.236-0.274` inside the same second, with `raw` fixed at `0.048` and `game=` alternating `0.000`/`0.043-0.048` vs `0.236-0.274`. This is the exterior facet of the same per-span split the sibling report proves for the 23:40 gameplay interior.
- `[PedTex]` `g1_copy` at `23:48:00.329` (`:36722`): cache `white`, device `105CE098` (gpWhite D3D) - the ped material that expected `g1_copy` had white on stage 0 at that sample; `[PedWhite]` fires twice for `g1_copy`. This can render a ped white/untextured, not dark; it is a second, separate ped-path fact in the same window.
- `[PedAmbient] src=tc` spans with `in=0.039-0.048` -> `out=0.202` are the floor (`pbrAmbientFloor=0.202` per sibling doc's `pipeline_ambient.cpp:542-548`); peds on those spans are ~18% darker than the `0.246` spans in the same frame.
- `[PBR-Ambient] game=(0.000)` appears 842 times in the window: the game-owned `pAmbient` is travelling 0.000 on one span, same as interior.

### 4.2 Giant black wedges - **no receipt fires; three live candidates, none proven**

In the window and its immediate lead-in:
1. **Building PBR zero-output (silent by receipt design).** `[BldBlack]` has no line in the window and no `verdict != unknown` line anywhere past `23:47:30`. The code itself documents (`buildingPipe.cpp:3925-3936`) that a black mass with a sampleable texture, white matCol and healthy ambient produces zero `[BldBlack]` lines. The only `black-tex` verdicts are the 18 interior textures at `23:47:10`. The CSS-style evidence is negative, not exculpatory: **cannot separate "building PBR zero-output" from "no alien PBR draw" from these logs.**
2. **State drift at ped/building exits and shadow entry.** `[PipeState]` drift every 10 s starting exactly at the first ped draw (`23:47:10.330`), values `vtx=0|1 src=5 dst=6 ref=0|1|2|100 fn=5|7 op=1` - the restore written on exit differs from the pin the entry left, i.e. the next callback can start with `ALPHATESTENABLE`/`ALPHAREF`/`ALPHAFUNC`/blend other than expected unless the raw pin reapplies. `[ShadowState] bld_shadow_in` at `23:48:00.447` enters with `z(en=0 func=8 write=0)` + `aref=0`/`cwr=0x7`, and at `23:48:02.454`/`04.456` with `dstA=1` and `atest dev(en=0)` while rw says `dstA=6, afunc=5`; `drift=0x200000`/`0x100400`/`0x000400`. `[FlushShieldReapply]` shows `src dev 5->2` / `7->2`, `dst 6->2`, `blend 0->1`, `zen 0->1`, `zw 1->0` inside the window. Whether any of these touch building draws is **not directly observable** (the `[BldEntity] switch_in` receipt is vacuous per `black-mass-consolidation.md` §1.1; `ps=00000000 tex=''` is literal).
3. **Vehicle/cutscene car black.** `[VehBlack]` 14 lines in the window, `copcarla92interior128 matCol=(0,0,0) base=0.003 c22=(0.250,0.040,1.000,0.000)`, present from `23:47:33` to `23:48:51`. This is the cutscene police car's interior/black-trim material, deterministic, not a wedge by itself; but it is the one black-material receipt that is live during the cutscene.
4. **Corona/halo overdraw** cannot be checked: no `[HaloCap]`/`[CoronaWhite]`/`[CoronaDepthExit]` entry tags exist in this pre-fix build (`[CoronaDepthExit]` does exist: 78 lines run-wide, 15 in window - see below). `[CoronaDepthExit]` 15 in window is normal cadence.

### 4.3 Magenta foliage - **unproven; receipts mostly absent**

- `[Tree]` 0, `[BldMat]` 0: the two receipts that carry foliage material verdicts were not emitted (`tree_state` throttle `bld_receipts.cpp:109`; `[BldMat]` needs `diagLevel==0` through `buildingPipe_uploadSurfProps`).
- `[TreeAlpha]` only at `23:47:32.995` (interior→exterior transition), 8 draws, `kb_ivy2_256` and `planta256` are the only foliage-class textures; both decode (`fmt=21`, `dec=ok`), `ref=0.392` (not the `0.004` of the two non-foliage draws), `texA 0..124.9..255` and `0..71..255`. Nothing here predicts magenta; `final~` is dark, which could read as dark foliage but the receipt notes `tex rgb` is used unpremultiplied.
- Foliage texture lookups: `veg_bevtreebase` (`site=tree`, `pbr:no_texinfo -> faketexinfo`, 1 line 23:49:03), `sidewgrass1` (4x, 23:48:13/18 and after), `hedgealphad1`, `golf_hedge1`, `Grass`, `gras07Si`, `fuzzygrass2`, `veg_leaf` among the 32 startup `texdb: texture ... missed` lines (23:47:03-07, identical in both runs). `buildingPipe.cpp:390` names exactly this receipt as the way to attribute "texture misses (magenta / black foliage class G)", so the attribution is still owed to the next run.
- `[TacClass]` never sees the foliage textures (see §3.8), so the alpha classifier is not the discriminator for them in these runs.

### 4.4 Block-grid - **no new receipt, nothing landed**

`[GridProbe] ibl_capture tex=480x270 fmt=113 viewport=480x270 quad=480x270 scissor(raw)=0 camRas=1920x1080` - 8 lines per 80 s in both runs, steady, same as the earlier `blockgrid-receipts.md` finding. No other block/tile-size tag appears in either run. Not targeted by any of the four landed fixes.

---

## 5. Landed fixes: what they should now cover vs what stays unproven

All four are working-tree-only at 01:02-01:07 UTC (no run log after 23:49).

| Landed fix | Code anchor (working tree) | Pre-fix evidence in these logs | Should fix | Does not establish |
|---|---|---|---|---|
| **pipeline_state alpha-exit raw pin** | `src/render/pipeline_state.cpp:1269-1307` (`[PipeState] alpha exit drifted pin` at `:1306-1307`, `[StateCoh] alpha-exit restore!=pin` at `:1293-1305`), "raw pin of the other seven of the twelve alpha states" `:1126` | `[PipeState] alpha exit drifted pin` 21 live / 1 in window at `23:48:00.329` `:36720`, 6 in window overall, values `vtx=0|1 src=5 dst=6 ref=0|1|2|100 fn=5|7 op=1`; 11 `L3 drift` lines; `[FlushShieldReapply]` 37 in window | Exit-after-ped/building alpha state (vtx alpha, blend, ref, func) that disagrees with the entry pin being restored by raw `pipeL3Set` instead of relying on the flush; removes one class of "wrong alpha test/blend on the next draw" | Does **not** touch building PBR constant output (`why=black-tex`), VehBlack `matCol=0`, or the `[Tree]`/`[BldMat]` silence |
| **legacy sync hook** | `src/render/shadowContract.cpp:1812-1821` (doc), `:1836-1860` (columns), `:2092-2163` (`[LegacySync] #n f= drift= fixed= ...` at `:2156`), legacy shadow mode from INI (`[Shadows] mode=1 (legacy)`) | `[ShadowState] bld_shadow_in` at `23:48:00.447` (`:36846`) `z(en=0 func=8 write=0) drift=0x200000`, `23:48:02.454` `dstA=1`/`atest dev(en=0)` vs rw `dstA=6 afunc=5`, `drift=0x100400`; `[BldShadow]` 21 lines incl. `mask=00000400/00100400/00200000 tex=00000000` | Legacy shadow pass (mode=1) entering with a stale rw/driver tuple: syncs rw cache from L1 truth before each pass, receipts L1\|L2\|L3 so the drift is proven; targets the shadow decal/volume state drift that can read as a black/dark patch over geometry | Does **not** touch PBR building shading or foliage alpha; `[ShadowState]` `drift=0x...` at `bld_shadow_in` is measured **before** the legacy pass, so a post-fix run must compare against the new `[LegacySync]` lines, not the old drift field |
| **ambient freeze** | `src/render/pipeline_ambient.cpp:222` (`GameAmbientThisFrame` decl), `:236-355` (frame-frozen game ambient, `GameFrameTick` `:323`, `GameAmbientRollFrame` `:331`); `src/entities/chars_ambient.cpp:9-14,27-54,94-97,234-344` (per sibling `ped-interior-flicker-analysis.md` §0.3) | `[PedAmbient]` 5,619 spans with 1,406 at `out=0.202` vs `0.236-0.274` in the same 30 s; `[PBR-Ambient]` `raw=0.048` `final=0.202` 2,248 / `0.236` 919 / `0.262` 560 / `0.274` 987; `in=0.043/0.046/0.048 -> out=0.202` | Within-frame/ped-span ambient split (dark peds against brighter peds): every span of a game frame gets one frozen value; also removes the `game=(0.000)` half of the `[PBR-Ambient]` alternation | Residual holes per sibling (`frozen` drop on low-only frame; `s_frameAmb` key); the floor `0.202` still applies, so **the absolute level** of a dark ped is not fixed by freezing alone |
| **cone clamp** | `src/render/coronaShield.cpp:952` (`coronaClampSpriteSize(kHaloSiteCone, &w, &h)`), receipt `[HaloCap]` `:736` (`halo_cap_cone` tag), `[CoronaWhite]` `:818`, `[HaloDraw]` `:621/646` | **No observation possible in these logs**: no `[HaloCap]`, `[CoronaWhite]`, `[HaloDraw]` lines exist in the pre-fix build; `[CoronaDepthExit]` 78/15 in window is normal; `[Halo*]` tags absent from both logs | Oversized halo-cone sprites (a solid wedge if blend/alpha is dead) clamped to viewport; next run must produce `[HaloCap] cone clamped to viewport: was (..) now (..) cap=(..)` to prove it fired | Cannot be ranked against the wedges from these logs; it is a candidate for the "giant wedge" shape only (screen-space cone sprite), not for world geometry |

### 5.1 Ranked mechanisms for the three named symptoms

| Rank | Symptom | Mechanism | Evidence strength | Landed fix coverage |
|---|---|---|---|---|
| 1 | Dark peds (cutscene `23:47:54`-`23:48:23`) | Per-span `pAmbient` split (`PedAmbient` `out=0.202` vs `0.236-0.274`, `PBR-Ambient` `raw=0.048` `final` alternating) | **Proven [V]** for the value split; the pixel-level "dark" is the reported observation, the split is its only log correlate | ambient freeze |
| 2 | Giant black wedges | State drift at ped/building exit and shadow entry (`PipeState` drift every 10 s from the first ped draw; `ShadowState` `bld_shadow_in` drift `0x200000/0x100400`; `FlushShieldReapply` src/dst/zen/zw) | **[INF]** co-located in time, not causally linked to a specific geometry receipt | alpha-exit raw pin + legacy sync hook (partial) |
| 3 | Giant black wedges | Building PBR zero-output class, silent by receipt design (`[BldBlack]` 0 in window; `[BldBlackSum]` pbr only 32 probe draws, all interior) | **[U]** cannot be confirmed or excluded - the exact silent case documented at `buildingPipe.cpp:3925-3936` | **none** |
| 4 | Giant black wedges | Cutscene-car black materials (`[VehBlack]` 14 in window, `copcarla92interior128 matCol=(0,0,0) base=0.003`) | **[V]** material is black, **[U]** for being the wedge | none |
| 5 | Giant black wedges | Oversized corona/halo cone sprite | **[U]** no receipt in pre-fix build | cone clamp (`[HaloCap]`-dependent) |
| 6 | Magenta foliage | Texdb miss (`veg_bevtreebase`/`sidewgrass1` -> `faketexinfo`; startup `veg_leaf`, `fuzzygrass2`, `gras07Si`, `Grass`, `hedgealphad1`, `golf_hedge1` missed) or TreeAlpha threshold (`ref=0.392`, `kb_ivy2_256`/`planta256`) | **[V]** misses exist; **[U]** no magenta receipt, `[Tree]`/`[BldMat]` silent, `[TreeAlpha]` shows dark not magenta | **none** |
| 7 | Block-grid | Screen-space overlay (radiosity/grain/SMAA) - per `blockgrid-receipts.md` | **[U]** no new receipt beyond steady `[GridProbe]` | **none** |

---

## 6. Next-run grep / decision table

Run once on the next log after the working tree is built (`skygfx build` string must change from `d0886dd+1`; if it does not, the run did not deploy the fixes).

| # | Grep / check | Expected on fixed build | Decision |
|---|---|---|---|
| 1 | `grep -n "skygfx build" skygfx_dbg.log \| head -1` | build string != `d0886dd+1` and != `DrawSMAA-hoist ...` | If unchanged: run is stale, discard analysis |
| 2 | `grep -c "\[PipeState\] alpha exit drifted pin"` and `grep -c "\[StateCoh\] alpha-exit restore!=pin"` | drift count drops (was 21 live / 6 in window); `[StateCoh]` may print if epoch proof lost | If `alpha exit drifted pin` persists at the same 10 s cadence: raw-pin condition (`deviceAtPin`) still false, inspect `epoch=` growth and `[FlushShieldReapply]` around the timestamp |
| 3 | `grep "\[LegacySync\]" \| head -20` | 6 columns `L1\|L2\|L3` before/after, first 4 passes then on-change >=2 s; `drift=` -> `fixed=` shows whether the legacy pass was the source | If `drift=0` from the first pass: shadow entry drift was not from the legacy pass, look at `[BldShadow]`/`[ZState]` instead |
| 4 | `grep "\[ShadowState\] bld_shadow_in" \| grep -v "drift=0x000000"` | zero or fewer entries than the 61/21 seen; compare `srcA/dstA/atest` fields against rw | Any remaining `dstA=1`/`atest dev(en=0)` vs rw `dstA=6/afunc=5` at `bld_shadow_in` = pre-pass drift outside the legacy sync |
| 5 | `grep "\[PedAmbient\]"` paired per `[PostFX-REPORT] frame=` | one `out=` value per frame; distinct `out=` values per frame = 1 (was `0.202` + `0.236/0.246/0.262/0.274`) | If two `out=` remain in one frame: freeze hole (sibling's §4); if the floor `0.202` is still the common value while `in=` is `0.04-0.05`: level issue, not split |
| 6 | `grep "\[PBR-Ambient\]"` `final=`/`game=` histogram | `game=(0.000)` spans fold into the frozen value; `final` stable within frame | Same as #5 |
| 7 | `grep "\[HaloCap\]"` / `grep "\[CoronaWhite\]"` | first appearance (tag absent from both pre-fix logs); `[HaloCap] cone` if the cone sprite ever exceeds viewport | `[HaloCap] cone` present during a wedge = cone clamp was needed and fired; absent = corona cone not the wedge |
| 8 | `grep "\[BldBlack\] pipe=pbr"` and `grep "\[BldBlackSum\]"` | same 32-draw probe budget; `pipe=pbr n=32` stays 32; watch whether any cutscene-window line appears where none existed | A `[BldBlack]` line inside `23:47:54`-`23:48:23` with `verdict=black-tex/ambient-zero/unknown` at the wedge timestamp = first direct attribution of M1; still zero = the silent class remains, need a new probe (e.g. `[BldMat]` on, or VS floor receipt `[BldBlackVS]` at `bld_receipts.cpp:1071`) |
| 9 | `grep "\[Tree\]"`; `grep "\[BldMat\]"`; `grep "\[TreeAlpha\]"` | `[Tree]` non-zero only if `tree_state` throttle is spent out of the receipt (it is throttled, so may still be 0); `[BldMat] tex='...'` for door/first non-door if diagLevel==0; `[TreeAlpha]` for `kb_ivy2_256`/`planta256` should still show `ref=0.392`, check `psBind=1` (TreeAlpha PS bound) vs 0 in this run | `psBind=1` + `final~` not magenta: shader path changed, compare; `[Tree]` still 0: raise receipt visibility before drawing conclusions |
| 10 | `grep "site=tree" skygfx_dbg.log`; `grep "texdb: texture" skygfx_dbg.log` | `veg_bevtreebase`, `sidewgrass1`, startup 32 names | A `site=tree` miss coincident with a magenta frame = texdb fallback path; if the 32 startup misses are unchanged, they are load-order noise |
| 11 | `grep "\[VehBlack\]"` | `copcarla92interior128 matCol=(0,0,0)` may persist (deterministic material) | If present in the same frame as a wedge and the wedge is car-shaped, treat as VehBlack; if the wedge is world-shaped, ignore |
| 12 | `grep "\[GridProbe\]"` | still 8/80 s `ibl_capture 480x270` | Any change (scissor!=0, size != 480x270) = new block-grid evidence; no change = still unproven |

### INI/source knobs for bisecting the unproven items (do not change in this lane)

No source or INI was edited. Only for the orchestrator's next run sheet: the existing levers referenced by the receipts are `diagLevel` (arms `[BldMat]`, `bld_material.cpp:474`), `treeWind`/TreeAlpha path (`buildingPipe.cpp:1364-1372`), and the shadow mode (`[Shadows] mode=1 (legacy)` from INI; `shadowContractEnable`). Anything beyond that is outside this lane.

---

Fix type: docs | Duration: 01:03-01:09 UTC (2026-12-24) | Files: docs/reports/black-foliage-2346-log-analysis.md
