# Black-mass log reconciliation - the 02:28-02:31 session

Lane: read-only (only this file written). Date: 2026-12-21.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Log: `E:/games/gtasa_skygfx_plus/skygfx_dbg.log` (46,189,403 bytes, `02:28:08.882`-`02:31:22.111`).
Captures: ShareX set in `C:/Users/aaaaaaaaa/Documents/ShareX/Screenshots/2026-12/gta_sa_*.png`, 50 files with mtime inside the session window.

Tags: **[V]** verified in the log, **[M]** measured from a capture, **[INF]** inference, **[U]** unverified.

---

## 0. TL;DR

The log does **not** convict the building-material path this time, and it does not clear the shadow family either:

- **[V] The building PBR draw is excluded by dispatch in this session.** `buildingPipe=2 (GTAIV) -> shader=legacy`; the only `[BldDraw]` is `ps2_cb iv=1`; there is no `pbr_cb` line. The mass in these captures cannot be `main_building` PBR output.
- **[V] The legacy building receipt is clean at the input, 88,758 times.** Every `[BldBlack]` line is `why=probe`: `rawAmb` is never below `0.202`, `matCol` is never black, the VS colour floor never goes below `0.202`, `floored=1` never occurs. If the mass is a building draw, the zero is **downstream of everything the receipt reads** (texture content, PS lighting/IBL/fog output).
- **[V] The only positive state evidence at the mass onset is a shadow-pass footprint.** Device ZWRITE left OFF at building callback entry starts at `02:30:07.572` (zero occurrences in the first 2 minutes) and persists; the shadow-site probe shows device/driver ZWRITE and ZFUNC drift; the cloud pass's captured depth leg flips at the same time; and the shadow contract is enabled in this session for the first time in the artifact corpus.
- **[V] No receipt exists at the shadow volume/composite draw** (blend, colour-write). `[ShadowState] shadow_state` logs stencil/z only, and the contract's `SP_ShadowVolume` span produces no receipt: its once-per-second probe never fires, consistent with the stencil pass being nested inside the decal span (`s_depth > 0` -> pass-through) - **[INF]** on the nesting, **[V]** on the missing receipt.

Ranking (surviving hypotheses): **(b) stencil/shadow composite** > **(a') legacy building draw output** > **(d) sky/cloud plane** > **(c) shadow decal**; **(e) IBL** has no receipt and no dispatch in this session, and **(a) building PBR** is excluded.

---

## 1. Session facts

| Fact | Value | Source |
|---|---|---|
| Build | `skygfx build DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)` | log head **[V]** |
| Pipeline | `pipeline=4 buildingPipe=2 vehiclePipe=9 colorFilter=7` | `[02:28:08.883] Config:` **[V]** |
| Building path | `[PIPE] buildingPipe=2 (GTAIV) -> shader=legacy` | `[02:28:12.545]` **[V]** |
| Vehicle path | `[PIPE] vehiclePipe=9 (GTAIV) -> CCustomCarEnvMapPipeline__CustomPipeRenderCB_GTAIV` | `[02:28:12.545]` **[V]** |
| Shadow contract | `shadowContractEnable=1, auto=0`, 3/4 static sites hooked, stencil pass hooked | `[02:28:08.884]` **[V]** |
| INI (live) | `stencilShadows=1 fixShadows=0 depthPrepassEnable=0 shadowContractEnable=1 bldEnvReflect=1 pbrIblAmbientWeight=1.753` | `skygfx.ini` **[V]** |
| In-game time | frozen at 06:30 (`h=6:30:00 t=6.5000 slot=2->3 blend=0.00`, `tcAmb=0.048`, `tcSkyTop=(90,175,241)`) | `[WxHour]`, 77 lines **[V]** |
| Log volume | 144,887 timestamped lines; `[BldBlack]` 88,758; `[BldIblSamp]` 35,512; `[BldDedup]` 5,674; `PS2Building` 11,350 | counts **[V]** |

The log is heavily throttled: most tags print once per 2 s, `shadow_state` once per 10 s, `[BldBlack]` is 8 mesh draws per pipe per frame plus verdict lines. Absence of a line in a ±2 s window is therefore weak evidence - only the *unconditional one-shot* receipts (`[BldDraw]`, `[PIPE]`, contract install) are conclusive when absent.

---

## 2. Step 1 - every distinct line type in the window

### 2.1 `[BldEntity]` - 87 lines

Distinct shape (all 87 identical after normalisation):

```
[BldEntity] switch_in tex='' ps=00000000 flags=0x....(culled=0 noZWrite=0) matA=0 hasAlpha=-1 vtxA=-1 dn=.. wet=..
  | cull(rw=1 drv=1 dev=2) zwrite(rw=1 drv=1 dev=1)
  alpha(rw fn=5 ref=2 vtx=1 | drv fn=5 ref=2 test=1 blend=1 src=5 dst=6 | dev fn=5 ref=2 test=1 blend=1)
```

- `cull(rw=1 drv=1 dev=2)` in **81/87** lines; `dev=1` in 6. `rw=1` is CULLNONE, `dev=2` is D3DCULL_CW: the entity asks for no culling and the device culls CW. It hides back faces; it cannot create black.
- `zwrite(rw=1 drv=1 dev=1)` in all 87.
- `tex='' ps=00000000` is a literal in the call (`buildingPipe_logEntityState("switch_in", atomic, NULL, NULL, -1, -1)`), not a measurement - per `black-mass-consolidation.md` §1.1.

### 2.2 `bld_shadow_in` / `bld_shadow_out` drifts - 178 pairs

Drift mask over the 23-field table (`stEn..atFn`, `buildingPipe.cpp:4019-4047`):

| drift | count | bits |
|---|---|---|
| `0x000000` | 128 | clean |
| `0x100400` | 29 | `zWr` (dev 0 vs drv 1) + `atEn` (dev 0 vs drv 1) |
| `0x000400` | 13 | `zWr` |
| `0x200000` | 6 | `atRef` |
| `0x300800` | 1 | `atRef` + `atEn` + `blEn` |
| `0x200800` | 1 | `atRef` + `blEn` |

Exit deltas are the documented canonicalisations: `delta in->out: zWr 0->1; dstA 1->6; atEn 0->1` (and `zWr 0->1` alone). An empty delta means the shield is balanced. The `blEn` drift appears once, at `02:28:31.631`, not in the mass window.

### 2.3 `[ShadowState] shadow_state` (real shadow sites) with drift != 0

19 lines total, one per 10 s. Non-zero:

| time | drift | dev vs drv |
|---|---|---|
| 02:28:19.894 | `0x300` | z: dev en=0 func=8 write=0 vs drv en=1 func=4 write=0 |
| 02:28:49.880 | `0x400` | z: dev write=0 vs drv write=1 |
| 02:28:59.882 | `0x200` | z: dev func=8 (NEVER) vs drv func=4 |
| 02:29:09.889 | `0x400` | z write 0 vs 1 |
| 02:29:19.883 | `0x200` | z func 8 vs 4 |
| 02:29:29.882 | `0x200` | z func 8 vs 4 |
| 02:29:39.886 | `0x400` | z write 0 vs 1 |
| 02:29:49.885 | `0x400` | z write 0 vs 1 |
| 02:29:59.881 | `0x200` | z func 8 vs 4 |
| 02:30:19.895 | `0x400` | z write 0 vs 1 |
| 02:30:29.895 | `0x400` | z write 0 vs 1 |
| 02:30:49.908 | `0x400` | z write 0 vs 1 |
| 02:30:59.907 | `0x400` | z write 0 vs 1 |

Clean (`0x000`) at 02:28:29, 02:28:39, 02:30:09, 02:30:39, 02:31:09, 02:31:19.
`stencil(en=0 ...)` in every line - the stencil test is disabled in the block the shadow code inherits. The probe does **not** log blend or colour-write.

### 2.4 `[FlushDraw3L]` divergences - 76 lines

| count | shape |
|---|---|
| 38 | `blend(rw=1 drv=1 dev=1) src(5/5/5) dst(6/6/6) zw(0/0/0) zen(1/1/1)` - no divergence |
| 18 | `blend(1/1/1) src(rw=2 drv=2 dev=7) dst(2/2/2) zw(0/0/0) zen(0/0/0)` - device src=DSTALPHA(7) vs ONE |
| 5 | same, `zw(0/0/1) zen(0/0/1)` |
| 5 | `src(2/2/5) dst(2/2/6) zw(0/0/1) zen(0/0/1)` |
| 4 | `blend(rw=1 drv=1 dev=0) src(2/2/5) dst(2/2/6) zw(0/0/0) zen(1/1/0)` |
| 2 | `src(2/2/5) dst(2/2/6) zw(0/0/0) zen(0/0/0)` |
| 2 | `src(2/2/2) dst(2/2/2) zw(0/0/0) zen(0/0/1)` |
| 1 | `src(2/2/2) dst(2/2/2) zw(0/0/0) zen(1/1/1)` |
| 1 | `blend(1/0/0) src(2/2/5) dst(2/2/6) zw(0/0/1) zen(1/1/1)` |

The `dev=0` blend lines are the only "colour can escape" ones. They are on 12/20-vertex Im2D batches (`[FlushDraw] prim=3 nv=20 ni=30 batch=5` / `nv=12 ni=18 batch=3`), not on world geometry: `02:28:41.602`, `02:28:43.607`, `02:30:39.958`, `02:30:41.942`.

### 2.5 `[CoronaShield]` / `[CoronaSrc]`

- `[CoronaShield]`: 12 lines, all `additive drift (forced)`:
  - 9x `was src=5 dst=6 blend=0 op=1 zw=0 atest=1 ztest=0->1` (02:28:22.992-02:28:41.007).
  - 3x `was src=2 dst=2 blend=0 op=1 zw=0 atest=1 ztest=1->1` (02:28:59.032, 02:29:01.037, 02:29:05.048).
- `[CoronaSrc]`: **0 lines**, although the receipt exists (`coronaShield.cpp:717-827`) - it is per distinct source and never fired.
- `[CoronaBlend]` (88) shows `dev blend=1 src=2 dst=2` at corona draws.

### 2.6 `[WxHour]` sample (77 lines, all identical in hour)

```
[02:30:07.572] [WxHour] vanilla h=6:30:31 t=6.5086 slot=2->3 ti=0.509 w=14->14 wi=0.509 blend=0.00
 | tcAmb=(0.044,0.044,0.044) tcSkyTop=(90,175,241) tcSkyBot=(193,145,100) dir=(1.000,1.000,1.000)
```

The hour is frozen at 6:30 for the whole session; only seconds and `tcAmb` (0.044-0.048) move. Sky colours are never black.

### 2.7 `[PostFX-REPORT]` smaa/filter lines - 177 lines

All 177 identical except `frame=`:

```
[PostFX-REPORT] frame=N filter=7 pipeline=4 pRasFB=075C9C28(2048x2048) camRas=075C81B0(1920x1080)
  gradingPS=0CC69EA8 overridePS=00000000 SSAO=0 smaa=1 normalBuf=0 pipeChain=0
  bPBRVS=0CCACF70 bPBRPS=0CCAC480 vPBRVS=0CAD6A30 vPBRMod=0CCF8400
```

`[SMAA]` 40 lines: `DrawFinalEffects: entering SMAA` 19x, `Pass3 skipped: motion vectors unavailable (velEnable=1 velTex=00000000 produced=0)` 18x, 2 init skips, 1 raster-deferred. `[SMAA-DIAG]` 98 lines are per-pass rasters; the only one-shot `RESOLUTION CHANGE 0x0 -> 1920x1080` is at init (`02:28:19.937`), not in the mass window.

### 2.8 Extra receipts that matter for the verdict

- `[BldDraw]` (one-shot): `[02:28:22.980] [BldDraw] ps2_cb iv=1 meshes=1 amb=(0.202,0.202,0.202) atomic=1F7EB590`. **No `[BldDraw] pbr_cb` ever.**
- `[BldBlack]` field census (88,758): `why=probe` 100%; `rawAmb=(0.2020,0.2020,0.2020)` 100%; `floored=1` 0; `matCol=255,255,255,255` 86,263 / `150,150,150,255` 2,433 / `128,128,128,255` 62; every line `ps=0CCAD038 vs=0CCAD740 hasAlpha=0 blend(dev=0 src=5 dst=6)`; `dn=(0.50,0.50)` 67,600, `dn=(1.00,0.00)` 20,510, then 0.51-0.57 mixtures; `tex='(none)'` 2,774, all in the 02:28 minute. (Whole-log `ps=` census also holds `00000000` x87 on `[BldEntity]` and `1062A940` x18 on the `[FX]` CA pass.)
- `[PBR-Ambient]` (10 s): `final=(0.202,...) floor=0.202 raw=(0.000,...)` throughout; `interior=1` only at 02:28:29 and 02:28:39, `interior=0` for the whole mass window.
- `[BUILDING]` / `[VEHICLE]` **ZWRITE off/desynced on entry (rw=1 drv=1 dev=0) - forcing TRUE**: first at `02:30:07.572`, then 13 more (02:30:11, 13, 21, 23, 37, 41, 45, 53, 55, 57, 02:31:01, 02:31:11, 02:31:13) and one inverse (`rw=0 drv=0 dev=1`) at 02:31:21. **Zero before 02:30:07.**
- `[CloudShield] ZFUNC guard: captured dev zfunc=8 zen=0 -> canonical` until `02:30:03`; from `02:30:13` on it is `captured dev zfunc=4 zen=1`.
- `[water]` / `[SkyRT] water.draw`: only `02:30:28`-`02:30:45` (7 water lines). `FOG rw=0 drv=0 dev=1` in each.
- `[WVP] driver projection desync ... far=-0.00 ... driver wider - kept`: 11 times (4 in 02:28, 6 in 02:29, 1 in 02:30).
- `[Dump] colorfilterVerts`: four verts spanning 2048x2048 with `color=0x00000000` (black, alpha 0).
- `[PostFX] CF-SRC: effective pipeline=4 override=-1 bp=2 vp=9 colorFilter=7 ivMode=1` and `ColourFilter_switch: filter=7 pipeline=4 smaa=1 ssao=0 motionBlur=0` (`02:31:03.167`).
- `[PostFX] DrawIVGrade: desat=0.00 gamma=0.78 exposure=0.98 vig=(0.60,1.41,2.26) bloom=0.80` (`02:30:07.582`).

---

## 3. Step 2 - captures against the log

### 3.1 Capture classification (measured)

Method: PIL, 480x270 (or 240x135) resize; `black = max(R,G,B) <= 8`; `skyBlue = B>120 and B>R+40`; edge profile = first black row per column. Overlay text in the captures confirms capture time = file mtime (±0.5 s).

- 50 captures in the window.
- **24 captures with >40 % black**, one continuous run `02:30:08.951`-`02:31:00.029` plus `02:31:05`-`02:31:07`. Peak 92.1 % (`jBCIF1PrzK`, 02:30:46).
- In 21 of those 24, the non-black remainder is bright (mean luminance 40-173): a black mass over a lit scene, not a dark scene.
- **`02:30:29` and `02:30:32` are the same frame** (`Vp7ip82xPw`/`ptard5O3R6`: identical black %, identical top-edge profile).
- The mass edge is world-anchored: across `02:30:54/56/58` the top edge at x=40 moves `48 -> 52 -> 55` rows while the rest of the scene changes. A fixed screen-space overlay would not move.
- Visual ground truth (3 captures read):
  - `Yvkod8Atsm` (02:30:16): one razor-straight black edge, sky gradient visible top-right, uniform black over the rest.
  - `5GDpEvkGUP` (02:30:54): blue sky above, correctly lit textured road in front, black mass between; distant city lights drawn in front of the mass.
  - `jBCIF1PrzK` (02:30:46): near-total black, only coronas/street lights visible.

### 3.2 Per-capture ±2 s table (black-mass captures)

`BB` = `[BldBlack]` lines in ±2 s (all `why=probe`); `VSmin` = minimum of `vsLum` lower bounds; `SS` = `shadow_state` drift; `BS` = most frequent `bld_shadow` drift; `F3L` = `[FlushDraw3L]` lines with device blend=0; `ZW` = `[BUILDING] ZWRITE` desync lines; `WX` = `[WxHour]` tcAmb.

| capture | time | black% | BB | VSmin | SS | BS | F3L | ZW | WX |
|---|---|---|---|---|---|---|---|---|---|
| T0SE7STHST | 02:30:08 | 56.5 | 1408 | 0.202 | - | 0x100400, 0x0 | 0 | 1 | 0.044/0.048 |
| hUP6ccucd2 | 02:30:12 | 44.0 | 1616 | 0.202 | - | 0x0, 0x400 | 0 | 2 | 0.048 |
| HyfBwjYV9V | 02:30:14 | 83.5 | 1360 | 0.202 | - | 0x400 | 0 | 1 | 0.048 |
| Yvkod8Atsm | 02:30:16 | 85.0 | 1157 | 0.202 | - | 0x0, 0x400, 0x200000 | 0 | 0 | 0.048 |
| b9V8mMNYON | 02:30:18 | 76.0 | 944 | 0.2178 | - | 0x0, 0x200000 | 0 | 0 | 0.048 |
| MsdkDLFKQN | 02:30:20 | 51.9 | 888 | 0.2178 | - | 0x0 | 0 | 1 | 0.048 |
| jYC7IW5YUw | 02:30:21 | 45.1 | 831 | 0.2178 | - | 0x0 | 0 | 1 | 0.048 |
| lnsH6bxRva | 02:30:22 | 84.3 | 888 | 0.202 | - | 0x0 | 0 | 2 | 0.048 |
| pcFCkrslXx | 02:30:24 | 61.2 | 1096 | 0.202 | - | 0x0, 0x100400 | 0 | 1 | 0.048 |
| Vp7ip82xPw | 02:30:29 | 75.1 | 1200 | 0.202 | - | 0x0, 0x100400, 0x400 | 0 | 0 | 0.048 |
| ptard5O3R6 | 02:30:32 | 75.1 | 1408 | 0.2693 | - | 0x0 | 0 | 0 | 0.048 |
| 6DXQJppo8B | 02:30:41 | 53.1 | 1325 | 0.2405 | - | 0x200000, 0x400 | **2** | 1 | 0.048 |
| iySmFwJRv8 | 02:30:43 | 68.6 | 1128 | 0.2405 | - | 0x0, 0x400 | **1** | 1 | 0.048 |
| jBCIF1PrzK | 02:30:46 | 92.1 | 1368 | 0.202 | - | 0x0, 0x400 | 0 | 1 | 0.048 |
| N3oCU3DAxB | 02:30:48 | 90.4 | 1160 | 0.202 | - | 0x400 | 0 | 0 | 0.048 |
| XKtHzy6B5Z | 02:30:50 | 40.5 | 1040 | 0.202 | - | 0x400 | 0 | 0 | 0.048 |
| TvRywLtynS | 02:30:51 | 71.4 | 904 | 0.202 | - | 0x400 | 0 | 1 | 0.048 |
| lhm4aCSWzf | 02:30:53 | 89.3 | 920 | 0.202 | - | 0x0, 0x400 | 0 | 1 | 0.048 |
| 5GDpEvkGUP | 02:30:54 | 74.1 | 1029 | 0.202 | - | 0x0 | 0 | 2 | 0.048 |
| 9VwANGlHBT | 02:30:56 | 73.3 | 1019 | 0.2405 | - | 0x0, 0x400 | 0 | 2 | 0.048 |
| 2Y1Hib2wMq | 02:30:58 | 68.3 | 1008 | 0.2405 | - | 0x0, 0x400 | 0 | 1 | 0.048 |
| BMYOTLBxeo | 02:31:00 | 61.0 | 1072 | 0.2405 | - | 0x0, 0x100400 | 0 | 1 | 0.048 |
| RhL75klDKr | 02:31:05 | 43.7 | 840 | 0.202 | - | 0x100400 | 0 | 0 | 0.048 |
| M1Mpl6CCpd | 02:31:07 | 43.6 | 744 | 0.202 | - | 0x100400 | 0 | 0 | 0.048 |

Controls (same receipts, no mass): `5Gj2KKp7LI` 02:29:31 black=1.0, `AeedIx6XSO` 02:30:00 black=14.0, `IDOEk6lMa7` 02:31:02 black=6.6.
`[ShadowState] shadow_state` lines only land at the 10 s marks: `02:30:19.895`, `02:30:29.895`, `02:30:49.908`, `02:30:59.907` with drift `0x400`, and `02:30:09.882`, `02:30:39.900` clean. Because of the 10 s throttle this is 6 receipts over the whole mass run, not per capture.

What the table shows: **no field separates mass captures from controls** except the ZWRITE-desync onset (`ZW`) and the general shadow-state churn. `[BldBlack]` is as clean at 02:30:46 (92 % black) as at 02:29:31 (1 % black): `why=probe`, `rawAmb=0.202`, `VSmin=0.202`.

---

## 4. Step 3 - what receipt each hypothesis needs, and which exist

### (a) Building PBR draw (material/ambient zero)

- Receipt that would have to exist: `[BldDraw] pbr_cb ...`, then a `[BldBlack] why=amb|mat|notex|vs|starved` (input side) or a c24/IBL readback (output side).
- Which exist: `[BldBlack]` 88,758, all `why=probe`; **no `pbr_cb` line at all**.
- Verdict: **excluded as stated** - the PBR building callback is not dispatched in this session (`buildingPipe=GTAIV -> shader=legacy`). Whatever the mass is, it is not `main_building` PBR output here.

### (a') Legacy GTAIV building draw output black (PS/texture/IBL/fog stage)

- Receipt that would have to exist: a PS-output readback or a constant receipt for the legacy shader (there is none), or `[BldBlack]` firing on `tex`/`matCol`/`rawAmb`/VS floor (there is).
- Which exist: `[BldBlack] pipe=iv` every frame; inputs clean (`matCol>=128`, `rawAmb=0.202`, `VSmin>=0.202`, `tex` bound except the 02:28 `(none)` run). `[Tree] ps2 tex=... ps=0CCAD038 | rw(...) dev(...)` shows the same shader/state on tree draws. `[BldEntity]` shows cull dev=2 vs rw=1 (81x).
- Verdict: **not excluded, but no positive receipt**. The same PS (`0CCAD038`) also draws the near road that is correctly lit in `5GDpEvkGUP`, so a global shader failure is contradicted; a per-draw constant/texture zero remains possible and unobservable.

### (b) Stencil volume / stencil mask composite drawn opaque

- Receipt that would have to exist: at the volume or composite draw, `blend`, `src/dst`, `colour write`, and the stencil test state; the contract's `[ShadowContract] probe ... baseDrift/extDrift` receipt; or `SP_ShadowVolume` applied.
- Which exist:
  - `[ShadowState] shadow_state` (19): stencil **en=0** in the inherited block, ZWRITE/ZFUNC device-vs-driver drift (`0x400`, `0x200`, `0x300`), no blend/cwr columns.
  - `[ShadowState] bld_shadow_*` (178 pairs): ZWRITE and alpha-test-enable drift at building entry (`0x100400` 29x), `atRef` drift at exit (6x), one `blEn` drift at 02:28:31.
  - `[BUILDING]/[VEHICLE] ZWRITE off/desynced on entry` begins exactly at the mass onset (`02:30:07.572`) and runs through the mass window.
  - `[FlushDraw3L] blend(... dev=0)` at 02:30:39.958 and 02:30:41.942 (Im2D batches, not world geometry).
  - `[ShadowContract]`: install lines only. `ShadowContract_ProbeReceipt` is unconditional once per second inside the stencil-pass hook and never appears -> either the hook body never runs or `ShadowContract_Enter()` returns false every time; the design (`s_depth > 0` -> pass-through, `shadowContract.cpp:322-329`) makes nesting under the decal txn the likely reason the `SP_ShadowVolume` span is never applied. **[INF]**
- Verdict: **not excluded; the only family with positive state correlation at the onset.** No receipt at the actual draw of the volume/composite, so the mechanism is unproven.

### (c) Shadow decal with wrong blend

- Receipt that would have to exist: the decal draw's blend after `SP_ShadowDecal` is applied, and a decal-shaped silhouette.
- Which exist: the contract is enabled and `SP_ShadowDecal` is run around `RenderStaticShadows`/`RenderStoredShadows` (`shadowContract.cpp:522-533`); `[ShadowState] bld_shadow_*` records the building-side state; no decal-specific line exists; `[CoronaSrc]` (which would name a source) never fires.
- Verdict: **not excluded, but shape evidence is against**: a ground-projected decal cannot produce a sky-covering wedge with a straight top edge (`5GDpEvkGUP`) or a near-total frame (`jBCIF1PrzK`). The earlier proven decal cases are small vehicle skirts.

### (d) Sky / cloud plane

- Receipt that would have to exist: sky draw colour/state; cloud pass state with the drawn colour.
- Which exist: `[WxHour]` shows non-black sky colours all session (`tcSkyTop=(90,175,241)`, `tcSkyBot=(193,145,100)`, `tcAmb=0.048`); `[CloudShield]` shows the cloud pass's captured depth leg flipping from `zfunc=8 zen=0` to `zfunc=4 zen=1` at the same onset as the ZWRITE regime change; no receipt logs the cloud colour or texture.
- Verdict: **weak survivor**. Where the sky is visible in the captures it is correct, so the mass is drawn in front of the sky rather than being the sky; a black cloud layer in front of the world is not excluded by any receipt.

### (e) Sky/IBL capture black

- Receipt that would have to exist: `[BldIblSamp]` for the IBL bind plus the IBL texture identity/weight per draw (c20 `pbrIblAmbientWeight`), or the PBR `[BldDraw] pbr_cb`.
- Which exist: `[BldIblSamp]` 35,512 - but in this build that tag is the **s1/s2 env-map/detail sampler force** (`buildingPipe.cpp:574-582`, tag = texture name), not the s3 IBL bind. The s3 IBL bind lives in the PBR callback (`buildingPipe.cpp:3355-3365`), which does not run here.
- Verdict: **no receipt in this session**; a sub-case of (a') at best.

---

## 5. Step 4 - ranking and verdict

| rank | hypothesis | evidence for | evidence against | status |
|---|---|---|---|---|
| 1 | **(b) stencil volume / mask composite opaque** | flat untextured `(2,2,2)`; straight silhouette edges that move with the camera; can cover sky; ZWRITE-off regime starts at the mass onset; shadow site shows ZWRITE/ZFUNC drift; contract enabled for the first time; the pass contains a full-screen black composite rect masked by stencil (`shadowContract.cpp:585-590`) | no blend/cwr receipt at the draw; no `SP_ShadowVolume` receipt (the contract probe never fires); the ZWRITE desync persists after the mass ends | **surviving, leading** |
| 2 | **(a') legacy building draw output black** | mass window is full of building draws (LOD/road textures); the receipt at the input is clean but blind to PS output | same shader draws the lit near road; no output receipt; no per-draw constant receipt | **surviving** |
| 3 | **(d) sky/cloud plane** | CloudShield depth-leg flip at the onset | visible sky is correct; no colour receipt | **weak survivor** |
| 4 | **(c) shadow decal** | contract active, decal blend applied | no decal receipt; shape cannot cover sky | **unlikely for this mass** |
| 5 | **(e) IBL capture black** | - | no IBL receipt; PBR callback not dispatched | **undecidable here** |
| - | **(a) building PBR draw** | - | `[PIPE] buildingPipe=GTAIV -> shader=legacy`; no `pbr_cb` | **excluded this session** |

**Verdict.** The log reclassifies the mass: it is **not** a building PBR material draw in this session, and the building receipt that was expected to catch it is clean on all 88,758 draws. The surviving family with positive state evidence is the **stencil-shadow family** (volume and/or the stencil-masked full-screen composite) - flat black, untextured, straight-edged, sky-covering, and accompanied by the only state regime change at the onset (ZWRITE left off, alpha-test off, cloud depth leg flip). It remains unproven because no receipt records blend/colour-write at that draw. The legacy building output remains a co-equal alternative with zero receipts on its output stage.

**Next probe (one run, minimal changes).** At the same corner (`5GDpEvkGUP` / `jBCIF1PrzK`, daylight, mass in frame):
1. Add an unthrottled receipt **inside** `StencilPass_hook` before/after `s_stencilTrampoline()`: `D3DRS_ALPHABLENDENABLE`, `SRCBLEND`, `DESTBLEND`, `COLORWRITEENABLE`, `STENCILENABLE`, `STENCILFUNC/REF`, `ZWRITE`, `ZFUNC` (the existing probe already reads most of these columns).
2. Re-run with `shadowContractEnable=0` (contract off) and then `stencilShadows=0` (volume pass off) at the identical camera; a mass that disappears in either run convicts the family.
3. If the mass survives both, force `buildingPipe=BUILDING_PS2` with the same `buildingPipe` textures; if it survives that too, add a PS-output readback on the first black mesh (render one mesh to a 1x1 RT and log the pixel) to close the building-output question.

Do not change the ambient floor, the grade or the decal blend before this run: each has already been tried and can mask the receipt that decides.
