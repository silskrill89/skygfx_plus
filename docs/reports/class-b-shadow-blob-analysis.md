# Class-B shadow blob / black slab analysis — run 2026-12-24 03:57:15–04:02:52

Lane: docs (write scope: this file only; source/INI read-only). Date: 2026-12-24.
Project: `C:\Dev\shaisse_hub\skygfx_plus`. Exe: `E:\games\gtasa_skygfx_plus\gta_sa.exe` (1.0 US).
Run: pid 29968, build `DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)` (log line 4),
`skygfx.asi` 2,849,280 bytes (03:11), log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
(21.5 MB, 167,513 lines, closed). INI: `shadowContractEnable=0` -> contract install SKIPPED
(`03:57:15.148`), read-only composite probe armed + LegacySync entry hook installed
(`03:57:15.148`, log lines 47-52).

Captures correlated (ShareX `2026-12\`, text descriptions):
`4DxxQOoEB1` 03:59:18 (garage driveway: flat black over car right side + ground, black mass on
roof) · `4O3juLSmlI` 03:59:49 (top-down red car: pure-black polygon slab over right half of car,
extends down-right) · `qOxXNQeIk2` 04:00:02 and `qPjWMyuvol` 04:00:12 (top-down red convertible:
giant black ordered-dither/stipple-edged organic blobs over most of the road around the car;
street/peds normal outside).
Earlier class-B reference: `eF2jZBNO9m` (12-05), `docs/reports/shadow-black-analysis.md`,
`shadows-master.md`, `shadow-bias-model.md`, `black-mass-owner-map.md`,
`rw36-state-defer-analysis.md` (the deferred-state model this run tests).

Tags: **[LOG]** this run's log slice/whole-run counts · **[SRC]** tree source ·
**[EXE]** exe/`gta-reversed` fact carried from prior reports · **[INF]** inference ·
**[U]** unmeasured.

---

## 0. TL;DR

1. **The composite's authored alpha is healthy in this run.** `[CMP2]` reads the CRGBA argument
   at `0x71167F`: `vcol=13000000..18000000,27000000` -> alpha **19..39/255** in all 149
   whole-run samples (81x `0x17` = 23 during the 03:59-04:00 window; `0x27` = 39 earlier).
   `(50 * [0xB7C4E8]) >> 8` is behaving; the "39/255" in the dispatch is 23/255 here.
   **Mechanism (d) strength saturation is ruled out.**
2. **`[CMP2]`'s `blend=1 src=1 dst=2 ... stencil=1 sinfunc=8 sref=0` is NOT the composite's
   state.** The probe runs before the exe's pending `RwRenderStateSet` writes are flushed
   (`rw36-state-defer-analysis.md` §3.1-3.2): the device still shows the *volume draws'*
   tuple. In 122/149 samples it is now `blend=1 src=1(ZERO) dst=2(ONE) zw=0 stencil=1
   sinfunc=8(ALWAYS) sref=0` — i.e. the LegacySync build **fixed the volume-draw blend**
   (01:56 run was `blend=0` on the same tuple, 123/150). The volume draws are now a
   `ZERO/ONE` dst no-op; they are not the painter in the sampled frames.
3. **LegacySync reconciled pass entry in every logged pass and stayed stable.**
   16 `[LegacySync]` lines = install + 15 receipts; latest `#3440` 03:58:47.225 after which
   the on-change signature never moved again through 04:02:52: entry `src=5|5|2 dst=6|6|2
   zw=1|1|0` -> after `2|2|2 / 2|2|2 / 0|0|0`, `latch=0->0 vtx=0 des27=0 app27=0 dirty=0`,
   zero `latch guard` lines. The pass-entry split is real but repaired every pass.
4. **What `[CMP2]` never reads is the remaining alpha path**: stage-0 `ALPHAOP/ALPHAARG1/2`,
   `TEXTUREFACTOR`, `D3DRS_COLORVERTEX/DIFFUSEMATERIALSOURCE`, the device pixel shader, the
   RW `desired/applied` slots, and **any post-flush/post-draw state**. The one stage field it
   does read, `cop` (COLOROP), is **`3 = SELECTARG2` in 134/149 samples** (it flips from
   `cop=4 MODULATE` on the last `[FlushDraw]` at `04:00:01.383` to `cop=3` on the `[CMP2]`
   1 ms later — set by the shadow/volume draw path, inherited by the composite).
5. **Device blend-off drift still exists outside the synced stencil pass.**
   `[FlushShieldReapply] state=blend layer=rw 1->0 / layer=drv 1->0 why=dev authority`
   at `04:00:01.206` (19 blend-off events in the 75 s slice): the **device** held
   `ALPHABLENDENABLE=0` while the rw+drv caches said 1, 177 ms before the 04:00:01.383
   composite. `[PipeState] alpha exit drifted pin vtx=1` + `[StateCoh] alpha-exit
   restore!=pin vtx=1/0` recur every ~10 s. LegacySync hooks only `0x7113B0`; the **decal
   passes** (`0x708300` RenderStaticShadows, `0x70A960` RenderStoredShadows -> `shad_car` /
   `shad_ped` stipple textures) have no sync and no receipt in legacy mode.
6. **Mechanism ranking for the 03:59-04:00 black shapes** (details §4):
   1. **Stored-shadow decal pass drawn with device blend off / stale stage-0** [INF/LOG] —
      best fit for the **stipple/ordered-dither edges** (those are the `shad_car`/`shad_ped`
      textures + alpha test, not a stencil mask) and the "around the car" extent; un-synced,
      and blend-off-while-cache-says-on is measured live in the same slice.
   2. **Composite source alpha forced to 1** by inherited stage-0 alpha combine
      (`ALPHAOP/ARGs`/`TEXTUREFACTOR`) or `COLORVERTEX=FALSE` [INF/LOG] — best fit for the
      **sharp polygon slab** (`4O3juLSmlI` 03:59:49, `4DxxQOoEB1` 03:59:18) if that shape is
      the stencil mask; supports: vcol 23 is ignored only on this leg, `cop=3` proves
      non-canonical stage-0 state at the composite, `tf` values seen include `FF000000`
      (alpha 255); no field measured yet.
   3. **Composite blend still 0 at the draw via latch re-arm / desired overwrite**
      [INF] — rank below 1-2 because entry latch is proven 0 and volume draws show device
      blend=1; not measured at the actual draw.
   4. **Composite drawn >1x per frame** — unlikely (`[ShadowDark]` note: one `0x727B60` call
      per `0x7113B0`; mirror gate `MIRROR_TYPE_NONE` at 03:59:49.363; probe cadence 1/2 s).
   5. `[BldEntity] switch_in tex='' ps=00000000` as a null-shader draw — **ruled out** (§3).
   6. Strength saturation / volume-not-noop — **ruled out** (§0.1, §0.2).
7. **Question 2 answer:** the 03:59:49.915 `[BldEntity] switch_in tex='' ps=00000000
   flags=0x0091` line is **not** a null-texture/null-shader draw. It is the building
   pipeline *Switch callback entry* receipt (`buildingPipe.cpp:4564`) printed with deliberate
   NULL/sentinel arguments (`material=NULL, ps=NULL, hasAlpha=-1, vtxA=-1`,
   `bld_receipts.cpp:240-311`) **before** dispatch and **before** any per-mesh material/PS
   bind. It fires at most once per 2 s for every model whose model-info flags lack the
   cull bit (`bld_receipts.cpp:249-253`), i.e. ~35 lines in 75 s regardless of captures. The
   real per-mesh bind lines in the same window carry real data
   (`[BldEntity] pbr_mesh tex='laxrf_rbigcrate_LAS' ps=0CFFCA58 ...`, `04:00:01.918`).

---

## 1. Log slice census (03:59:15–04:00:15, plus whole-run checks)

Slice extract `03:59:10–04:00:29`: 43,729 lines; the shadow/state tags in that span:

| Tag | Slice lines | Notes |
|---|---:|---|
| `[CMP2]` | 35 (~2 s cadence) | all `blend=1 src=1 dst=2 zw=0 zf=4 stencil=1 sinfunc=8 sref=0 smask=FFFFFFFF swmask=FFFFFFFF cop=3 s0=00000000(null) vcol=17000000` |
| `[BldEntity]` | 35 (~2 s cadence) | `switch_in tex='' ps=00000000 flags=0x0091/0x0491/0x0031/0x0490/0x0C93` + `pbr_mesh tex='...' ps=...` |
| `[ShadowState]` | 147 | `bld_shadow_in/out` x2 pairs; `shadow_state` at 10 s |
| `[BldShadow]` / `[StateCoh]` / `[PipeState]` / `[ZState]` | 40 / 9 / 8 / 79 | |
| `[LegacySync]` | **0** | channel bounded; last receipt `03:58:47.225` |
| `[SV-*]`, `[ShadowDark]`, `[DecalOpacity]`, `[ShadowAlpha]`, `[ShadowBias]` | **0** | contract off; bias model off (`enabled=0 lift=1.00 slope=1.00` at 03:57:15.142) |
| `[FlushDraw]` / `[FlushDraw3L]` / `[FlushShieldReapply]` | 32 / 32 / 174 | sprite shield only |

Whole-run `[CMP2]` distribution (149 lines, 2 s throttle after the first 16 full draws;
`shadowContract.cpp:1584-1589, 1670-1679`):

| Count | Tuple |
|---:|---|
| 122 | `blend=1 src=1 dst=2 zen=1 zw=0 zf=4 stencil=1 sinfunc=8 sref=0` (volume-draw state, blend ON) |
| 20 | `blend=0 src=5 dst=6 zen=1 zw=1 zf=4 stencil=0 sinfunc=4 sref=1` |
| 7 | `blend=0 src=2 dst=2 zen=1 zw=0 zf=4 stencil=0 sinfunc=4 sref=1` |

`s0` is `00000000(null)` in 149/149; `cop=3` in 134/149, `cop=4` in 15/149;
`vcol` alpha: `0x13` x10, `0x14` x11, `0x15` x7, `0x16` x9, `0x17` x81, `0x18` x3, `0x27` x28.
No sample shows the composite's authored tuple (`blend=1 src=5 dst=6 ... func=4 ref=1`) —
expected, because the probe reads the device before the composite's deferred writes flush
(`rw36-state-defer-analysis.md` §3.1 items 2-4; `[EXE]` flush `0x7FC200` runs per draw
inside DrawRect, `[SRC]` `shadowContract.cpp:1627-1637`, `:1668-1735`).

`[ShadowState] shadow_state` (10 s, whole run): `drift=0x000` x21, `0x100` x4, `0x300` x3
(device vs driver: ZENABLE/ZFUNC pending). Compare Dec 22-23 logs: `0x200/0x400` dominant.

`[ZState] force why=ped_entry zen=1 zfunc=4 (was 0/8)` at `03:59:17.079`, `03:59:21.090`,
…: the **device** frequently arrives at ped/3D passes with ZENABLE=0 and `ZFUNC=ALWAYS(8)`
(postfx fullscreen pass leaves L2/L3 `ALWAYS`; `shadows-master.md` §2.1). The stencil pass
never writes ZFUNC (`[EXE]`; `shadows-master.md:83-84`) and `kLegacySyncStates` does not
contain ZFUNC (`[SRC]` `shadowContract.cpp:1917-1934`) — residual hazard for the *z-fail
count* (missing/aliased shadows), not for opacity.

---

## 2. What each mechanism can and cannot explain now

### 2.1 Volume draws (`CStencilShadows::Render`, `0x710D50`, in the `0x7113B0` span)

`[EXE]` pass setup writes `VERTEXALPHAENABLE TRUE (0x71141B)`, `SRCBLEND ZERO`,
`DESTBLEND ONE`, `ZWRITE FALSE`, `STENCILENABLE TRUE`, `STENCILFUNC ALWAYS`, `REF 0`,
`MASK/WRITEMASK 0xFFFFFFFF`, `KEEP` ops, then `CULL FRONT + ZFAIL INCR` draw and
`CULL BACK + ZFAIL DECR` draw with vertex colour `CRGBA(0,0,0,255)`
(`gta-reversed StencilShadows.cpp:132-200`; `shadows-master.md` §2.1).
With blend **on** and `ZERO/ONE` the draw is a destination no-op; with blend **off** the
`(0,0,0,255)` volume faces pass the depth test in front of geometry and paint black polygon
slabs (rw36-analysis W1). In this run 122/122 steady-state `[CMP2]` samples show
`blend=1 src=1 dst=2` on the device after the volume draws — **fixed for the volume draws**
by LegacySync (`latch=0->0` at entry, `vtx=0`; `shadowContract.cpp:2285-2338`). The two odd
`[CMP2]` tuples (`blend=0 src=5 dst=6 ... stencil=0`) are pre-pass/other-draw leftovers, not
the volume tuple.

### 2.2 Composite draw (`CSprite2d::DrawRect` via `0x71167F`)

`[EXE]` composite block (`shadow-black-analysis.md` §1.2): `VERTEXALPHA FALSE (0x711519)`,
`ZWRITE FALSE`, `ZTEST FALSE`, `STENCILENABLE TRUE`, `VERTEXALPHA TRUE (0x71159B)`,
`SRCALPHA/INVSRCALPHA (0x7115A2/0x7115AE)`, `SHADE FLAT`, `TEXTURERASTER(NULL) (0x7115CD)`,
`CULL NONE`, `REF 1`, `FUNC LESSEQUAL`, `KEEP`; colour `CRGBA(0,0,0,(50*strength)>>8)`.
Alpha reaches the blend only through the Im2D diffuse/vertex alpha (no texture; `s0=null`
in all 149 samples).

Reachable ways `alpha = 23` still renders pure black:

| # | Mechanism | Fit to captures | What is measured / missing |
|---|---|---|---|
| M2-a | **Stage-0 alpha combine / TFACTOR inherited** (`ALPHAOP=SELECTARG2` with `ALPHAARG2=TEXTUREFACTOR`, `tf` alpha `0xFF`; or `ALPHAARG1=TEXTURE`; texture unbound -> `(1,1,1,1)` sample) -> source alpha = 1; or `D3DRS_COLORVERTEX=FALSE`/`DIFFUSEMATERIALSOURCE!=COLOR1` -> diffuse treated white | **sharp polygon slab over car/ground** (`4O3juLSmlI`, `4DxxQOoEB1`); whole stencil region turns pure black | [LOG] `cop=3` at the composite in 134/149 (non-canonical stage-0 state is there); `tf` has been seen `FF000000` (alpha 255) at `03:59:49.367` and `0F1F1E19` at `04:00:01.383`; [U] `ALPHAOP/ALPHAARG1/2`, `D3DRS_TEXTUREFACTOR`, `D3DRS_COLORVERTEX/DIFFUSEMATERIALSOURCE`, device pixel shader at the composite; the probe reads none (`shadowContract.cpp:1627-1639`) |
| M2-b | **Composite blend still 0 at the draw** (latch re-armed before `0x71159B`, or pending `desired[ALPHABLENDENABLE]` overwritten) | pure black masked region | [LOG] entry latch 0, device blend=1 at volume draws (122/122) -> lower rank; [U] latch/desired at `0x71167F` and device state **after** the draw; `stateTxn`-free legacy path has no per-draw receipt |
| M2-c | **Stale pixel shader bound on device** (FFP replaced; PS output alpha governs) | opaque, but likely not pure black unless the PS writes ~0 RGB | [U] `dev->GetPixelShader()` never read; `[PostFX-REPORT] overridePS=00000000` only proves our override is clear (`04:00:00.894`); volume draws and composite are both unmeasured here |
| M2-d | **Composite drawn >1x/frame** (stacked 23/255 multiplies) | would need ~25 draws for near-black; soft, not slab | [LOG] one probe per 2 s; `[ShadowDark]` note: one `0x727B60` per pass (`shadowContract.cpp:1548-1550`); `[MirrorPass] gate: MIRROR_TYPE_NONE` at `03:59:49.363` -> unlikely |
| M2-e | Strength saturation (`[0xB7C4E8]`>=1306) | - | **ruled out** (`vcol` alpha 19..39) |

### 2.3 Stored-shadow decal passes (`0x708300` / `0x70A960`, `shad_car`/`shad_ped` textures)

`[EXE]` `CShadows::RenderStoredShadows` (`gta-reversed Shadows.cpp:757-955`): sets
`ZWRITEENABLE=rwNARENDERSTATE`, `ZTESTENABLE=TRUE`, `VERTEXALPHAENABLE=TRUE` **before** the
per-shadow texture bind (line 772 vs 791), `FOG=FALSE`, `TEXTUREADDRESS=CLAMP`,
`CULL=NONE`, `ALPHATESTFUNCTIONREF=0`, `TEXTUREFILTER=LINEAR`; per shadow
`SetRenderModeForShadowType` (`:221-243`: `SRCALPHA/INVSRCALPHA` for default, `ONE/ONE`
additive, etc.) then `RwRenderStateSet(TEXTURERASTER, shad_car/shad_ped)`; geometry is
`RwIm3D` quads with per-vertex `RGBA = (r,g,b,(uint8)(m_nIntensity*0.6f))` flushed by
`RenderBuffer::RenderStuffInBuffer` (`0x707800`). Static/local shadows go through
`0x708300`.

Why this path is a strong fit for the 04:00:02/04:00:12 captures:

- **Stipple/ordered-dither edge** = the `shad_car`/`shad_ped` texture alpha pattern cut by
  alpha test (texture RGB is black); a stencil mask edge is a hard aliased polygon, not a
  stipple.
- **Around the car / under the car** = the per-vehicle stored blob quad.
- **No sync, no receipt in legacy mode.** LegacySync hooks only the stencil pass entry at
  `0x7113B0` (`shadowContract.cpp:2441-2489`); the decal passes are hooked only on the
  contract-on path (`ShadowStatic_hook`/`ShadowStored_hook`, `shadowContract.cpp:762-790`,
  `:2492-2732`). With `shadowContractEnable=0` the decal pass draws with whatever RW L1/L2
  cache says, and the device is measurably out of sync:
  - `[FlushShieldReapply] state=blend layer=rw 1->0`, `layer=drv 1->0`, `why=dev authority`
    at `04:00:01.206` (device `ALPHABLENDENABLE=0`, caches `1`); 19 blend-off events in the
    75 s slice (`13+6` rw/drv `1->0`, plus is `dev` authority).
  - `[PipeState] alpha exit drifted pin: vtx=1 src=5 dst=6 ref=0 fn=5 op=1` and
    `[StateCoh] alpha-exit restore!=pin: vtx=1/0 ...` at `03:59:14.945`, `03:59:24.939`,
    `03:59:34.945`, `03:59:44.947`, `03:59:54.942`, `04:00:04.950`, `04:00:14.942`
    (`[LOG]`): the L1 `VERTEXALPHAENABLE` restore and the L3 pin disagree by 1 repeatedly —
    the exact state family (`blend` on in cache, off on device) that makes an un-synced
    blend-alpha draw opaque.
  - Latency hazard: the decal pass writes `VERTEXALPHAENABLE(TRUE)` **before** binding its
    alpha-bearing texture; with the RW latch (`[0xC9A4EC]`) set by the previous texture the
    `VERTEXALPHAENABLE` write can take the silent leg (`rw36-state-defer-analysis.md` §1
    I5) — the same latch problem LegacySync was built to park around for the volume pass.
- **Not decal** for the 03:59:49 `polygon slab` unless the vehicle's blob quad is that slab:
  the decal quad is a texture-stippled blob, the 03:59:49/03:59:18 shapes are described as
  flat polygon slabs with straight edges — these sit closer to the stencil composite (M2-a)
  or a static/cast shadow (`0x708300` static polys, which are also blocky). Both are
  unmeasured; the deciding probe is the same.

---

## 3. The 03:59:49.915 `[BldEntity] switch_in` line — not a null draw

What the log shows (identical shape every ~2 s all run):

```
[03:59:49.915] [BldEntity] switch_in tex='' ps=00000000 flags=0x0091(culled=0 noZWrite=0)
  matA=0 hasAlpha=-1 vtxA=-1 dn=0.50 wet=0.00 | cull(rw=1 drv=1 dev=2)
  zwrite(rw=1 drv=1 dev=1) alpha(rw fn=5 ref=2 vtx=1 | drv fn=5 ref=2 test=1 blend=1
  src=5 dst=6 | dev fn=5 ref=2 test=1 blend=1)
```

Source truth:

- Emitted only from `buildingPipe_logEntityState("switch_in", (RpAtomic*)object, NULL, NULL,
  -1, -1)` at `src/render/buildingPipe.cpp:4564`, the first statement of
  `CCustomBuildingDNPipeline__CustomPipeRenderCB_Switch` (`buildingPipe.cpp:4519`) after the
  `[BldShadow]`/`bld_shadow_in` snapshot (`:4554-4559`) and **before** the shield, the cull
  capture and the `switch(config->buildingPipe)` dispatch (`:4566-4595`).
- `material=NULL`, `ps=NULL`, `hasAlpha=-1`, `vtxA=-1` are the probe's own sentinels; the
  formatter prints `tex=''` and `ps=00000000` from those NULLs
  (`src/render/bld_receipts.cpp:240-311`, dbglog at `:285`). This is the *entry receipt*, not
  a draw call; the real though still throttled per-mesh receipts are the
  `[BldEntity] pbr_mesh tex='...' ps=0x...` lines (`04:00:01.918` `tex='laxrf_rbigcrate_LAS'
  ps=0CFFCA58`; `03:59:51.915` `tex='planta256' ps=0CFFCA58`), emitted from inside the PBR
  callback after material/PS selection.
- `flags=0x0091` are `CBaseModelInfo::m_flags`: bit3 `bDontWriteZBuffer` = 0, bit6
  `bIsBackfaceCulled` = 0. The probe returns early only for `bCulled && !noZWrite`
  (`bld_receipts.cpp:249-253`), so non-culled model classes (the wire/cable/pole/entity
  class the comment names) always pass; the line is periodic (`dbglog_throttle("bld_entity")`,
  `:253`) and appeared 35x in 75 s, including every timestamp around all four captures.
- The state columns at 03:59:49.915 show `rw=drv` for alpha/blend/cull (`blend=1 src=5
  dst=6`, `ref=2 func=5`) and `dev=2` for cull (cull maps rw 1 -> d3d 2; pending) — nothing
  here says an untextured/black draw was issued.

Conclusion: **question 2 = no.** The 03:59:49 slab is not explained by this line; it matches
the class-B shadow family (M2-a or a decal-pass draw) like the 04:00:02 blobs.

---

## 4. Mechanism ranking (this run)

| Rank | Mechanism | Why | Confidence |
|---:|---|---|---|
| 1 | **Decal pass (`0x70A960`/`0x708300`) drawn with device blend off or stale stage-0 alpha** (un-synced; `shad_car/shad_ped` stipple + alpha test) | stipple/dither edge + around-the-car extent; device blend=0 while cache=1 measured at `04:00:01.206` (19 events/slice); `[PipeState] alpha exit drifted pin vtx=1` recurring; LegacySync covers only `0x7113B0`; no decal receipt in legacy mode | medium-high (family), medium (specific draw) |
| 2 | **Composite source alpha = 1 through inherited FFP alpha input** (stage-0 `ALPHAOP/ARG`/`TFACTOR`, or `COLORVERTEX`/`DIFFUSEMATERIALSOURCE`) | vcol 23 is healthy; blend chain now reconciled at entry; `cop=3` SELECTARG2 measured at composite (non-canonical inherited state); `tf` alpha 255 observed in slice; fits hard polygon slab | medium |
| 3 | **Composite blend still off at the draw** (latch re-arm / desired overwritten between sync and `0x71167F`) | entry latch proof + device blend=1 on 122/122 volume tuples argue against; unmeasured at the draw (pre-flush probe) | low-medium |
| 4 | Stale pixel shader bound at the composite/decal draw | `dev->GetPixelShader()` never read; `overridePS=0` only covers our override; pure-black unlikely unless PS writes 0 RGB | low |
| 5 | Composite/decals drawn multiple times per frame | pass callers main+mirror, mirror gate NONE at 03:59:49.363; one `0x727B60` per pass | low |
| - | Strength saturation (alpha 255) | `vcol` alpha 19..39 in 149/149 | ruled out |
| - | Volume draws painting black | device `blend=1 src=1(ZERO) dst=2(ONE)` on 122/122 steady-state samples | ruled out for sampled frames |
| - | `[BldEntity] switch_in` null-shader draw | entry receipt, sentinel args, periodic (§3) | ruled out |

Bridging note for the "large" part of "too black/large": blob size/shape is set by the game
(vehicle/stencil shadow extent, sun angle, timecycle strength). The log shows strength healthy
(alpha 23 = ~9 % darkening intended). A blob that reads near-100 % black at that alpha is
either not blended (rank 1/3) or has a 255-alpha source (rank 2). Re-shoot the same frame
with `stencilShadows=0` later to split stencil-pass from decal-pass ownership once the receipt
below is in.

### Minimal receipt / probe for the next run (read-only; no INI change)

**P-A — extend `Cmp2_ReadDevice` + `DrawRectProbe_hook` (`shadowContract.cpp:1611-1735`):**

1. Pre-call (same line, extra fields after `vcol=`):
   - `aop=%u aa1=%u aa2=%u cop=%u ca1=%u ca2=%u tf=%08X` via
     `dev->GetTextureStageState(0, D3DTSS_ALPHAOP/ALPHAARG1/ALPHAARG2/COLORARG1/COLORARG2)`
     and `dev->GetRenderState(D3DRS_TEXTUREFACTOR)`.
   - `cvtx=%u dms=%u at=%u af=%u ar=%u ps=%p` via `dev->GetRenderState(D3DRS_COLORVERTEX,
     D3DRS_DIFFUSEMATERIALSOURCE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHAFUNC, D3DRS_ALPHAREF)`,
     `dev->GetPixelShader(&ps)` (release).
   - `latch=%u des27=%u app27=%u dirty=%u l1vtx=%u l2src=%u l2dst=%u l2abl=%u` via the raw
     reads already used by LegacySync (`0xC9A4EC`, `0xC991D0+27*8`, `0xC98E88+27*4`,
     `0xC9A5EC`, `0xC9A4E8`) and `RwD3D9GetRenderState(SRCBLEND/DESTBLEND/ALPHABLENDENABLE)`
     — all `__try`-guarded like `Cmp2_ReadDevice`.
2. **Post-call** (new `[CMP2-POST]` line, same 2 s gate, emitted right after
   `s_origDrawRectProbe(rect, rgba)` returns in `DrawRectProbe_hook`): re-read the 11 device
   states + the six stage-0 states + `ps`. This is the **applied** composite state after the
   in-DrawRect flush (`0x7FC200`), which is what the probe has never seen.
3. Add `frame=%u drawsThisFrame=%u` (increment `s_cmp2Draws` per `RWSRCGLOBAL(renderFrame)`)
   to rule out multi-composite stacking.

Decision table (one line): `POST blend=1 src=5 dst=6` + `aop/aa1/aa2` selects `TFACTOR`
with `tf` alpha `FF` (or `cvtx=0`) -> **rank 2** (fix stage-0/colorvertex around the
composite); `POST blend=0` (while pre `des27=1`) -> **rank 3** (desired/latch lost before
the draw); `POST blend=1 src=5 dst=6` and stage-0 `MODULATE(TEXTURE,DIFFUSE)`/`SELECTARG2
(DIFFUSE)` with `ps=null` -> composite is correct, the class-B black is **not** the composite
-> rank 1 (go to P-B).

**P-B — decal-pass receipt (read-only sibling probe, legacy path):** hook the stored/static
pass entries (`0x70A960` via callers `0x53E0C8`/`0x53DDF2`, `0x708300` entry — sites already
in `shadowContract.cpp:2718-2732`) and emit one 2 s-throttled line at entry and one after
the pass returns: device `blend/src/dst/zw/zen/at`, stage-0 `cop/ca1/ca2/aop/aa1/aa2/tf`,
`ps`, bound stage-0 texture name/alpha flag, count of quads this pass, and the vertex-alpha
min/max of the batch (hook `RenderBuffer::RenderStuffInBuffer` 0x707800 or sample the
`TempBufferVertices` range). Discriminates rank 1 directly: `blend=0` or stage-0 selecting
TFACTOR with `tf` alpha `FF` at the decal draw convicts it.

### Safest fix candidate (do not apply from this lane)

Extend the **existing LegacySync** (`shadowContract.cpp:2441-2489`, `2285-2416`) to the two
decal pass entries (`0x70A960`, `0x708300`) exactly as it wraps `0x7113B0`: reconcile the
same 16 columns to L3 truth and park stage-0 through white->NULL to clear the latch before
the pass's `VERTEXALPHAENABLE(TRUE)`. Rationale: same proven mechanism, zero semantic change
(device truth, existing bounded receipt), no INI key, one file. Only after P-A/P-B receipts
name the failing column; if P-A shows stage-0 `ALPHAOP/ARG`/`TFACTOR` instead, the minimal
repair is a scoped stage-0 write around the composite (the `main_scene.cpp:161-175`
`MODULATE(TEXTURE,DIFFUSE)` / `SELECTARG2(DIFFUSE)` idiom) with the same save/restore shape
as `DrawRect_hook`. Do not change shadowDarkness/DecalOpacity blend settings before the
receipts (the darkness clamp can only lower alpha; default leaves the exe byte unchanged,
`shadows.cpp:643-658`; `[DecalOpacity]`/`[ShadowAlpha]` are zero in this run because the
contract path is off and the boot receipt only prints at init).

---

## 5. Side notes (doc-only)

- Stale line numbers in `rw36-state-defer-analysis.md` §2.4 for `shadowContract.cpp` (they
  refer to a pre-split numbering; current tree: `Cmp2_ReadDevice :1611-1665`,
  `DrawRectProbe_hook :1667-1736`, `DrawRect_hook :1151-1295`, `ShadowLegacySync_hook
  :2421-2439`, `kLegacySyncStates :1917-1934`, `LegacySync_Reconcile :2285-2416`).
- `rw36-state-defer-analysis.md` §3.1 says the steady `[CMP2]` tuple had `blend=0`; this run
  shows `blend=1` on the same tuple after LegacySync — the build changed the volume-draw
  blend, as intended, and the tuple itself is still the volume state (pre-flush).
- `ShadowFix` line absent from the run header? `[ShadowBias] enabled=0 lift=1.00 slope=1.00`
  at `03:57:15.142` confirms the runtime bias model is off; static bias sites stay vanilla.
- In the slice `[BUILDING] alpha/blend layer-3 drift repaired (mask=0x046 ...)` fires at
  `03:59:49.025` and `04:00:01.030` — the layer-3 drift family is still active for building
  switches, not just the shadow pass.

---

objective | Correlate the 2026-12-24 03:57:15-04:02:52 run (pid 29968, build d0886dd+1) log slice 03:59:15-04:00:15 with class-B screenshots (4DxxQOoEB1/4O3juLSmlI/qOxXNQeIk2/qPjWMyuvol) and determine: (1) is the blob the stencil composite drawing near-opaque and via what factor; (2) is `[BldEntity] switch_in tex='' ps=00000000` a null draw; (3) rank mechanisms with evidence, minimal next probe, safest fix candidate | findings: (1) composite authored alpha is healthy (vcol alpha 19-39/255, 0x17=23 in window; strength saturation ruled out); `[CMP2]` `blend=1 src=1 dst=2 stencil=1 sinfunc=8 sref=0` is the pre-flush volume-draw device tuple (122/149; blend now 1 vs 0 in 01:56 run -> LegacySync fixed volume blend; volume ZERO/ONE now dst no-op); LegacySync entry reconciled every pass (steady pre `src=5|5|2 dst=6|6|2 zw=1|1|0` -> `2|2|2`, latch=0->0 vtx=0 des27=0 app27=0 dirty=0, no latch guard); probe never reads stage-0 ALPHAOP/args/TFACTOR/COLORVERTEX/PS/desired[] or post-draw state while `cop=3` SELECTARG2 in 134/149; device blend-off drift still live outside the synced pass (`[FlushShieldReapply] blend rw/drv 1->0 why=dev authority` at 04:00:01.206, 19 events/slice; `[PipeState] alpha exit drifted pin vtx=1` + `[StateCoh] alpha-exit restore!=pin vtx=1/0` every ~10s); decal passes 0x70A960/0x708300 un-synced and unreceipted in legacy mode; ranking: 1) stored-shadow decal pass with device blend off/stale stage-0 (stipple edges = shad_car/shad_ped), 2) composite source alpha=1 via inherited stage-0 alpha/TFACTOR/COLORVERTEX (sharp slab), 3) composite blend still off at draw (low-medium), 4) stale PS (low), 5) multi-draw (low); ruled out: strength saturation, volume painting, null draw; (2) `[BldEntity] switch_in` is the building Switch entry receipt with sentinel NULL args before dispatch (buildingPipe.cpp:4564, bld_receipts.cpp:240-311), periodic 2s, not a draw; (3) probes P-A extend [CMP2] pre fields + post-draw [CMP2-POST] + per-frame draw count, P-B read-only decal entry/post-pass receipt; safest fix candidate = extend LegacySync reconcile to decal pass entries (same 16 columns + stage-0 latch park), alt scoped stage-0 repair around composite only after receipts | file:line evidence: src/render/shadowContract.cpp:1608-1777 (Cmp2_ReadDevice/DrawRectProbe_hook/InstallCompositeProbe), :1151-1295 (DrawRect_hook), :1352-1363, :1917-1934, :2171-2251, :2285-2489, :2706-2713, :762-790, :1548-1550; src/render/buildingPipe.cpp:4519,4554,4564; src/render/bld_receipts.cpp:239-311; src/render/shadows.cpp:571-590,643-658,1293-1402; src/render/state_profiles.cpp:86-155; src/core/main_scene.cpp:140-178; gta-reversed StencilShadows.cpp:132-200, Shadows.cpp:221-243,757-955, RenderBuffer.cpp:21-59; docs/reports/rw36-state-defer-analysis.md:30-95,170-196,229-308; docs/reports/shadow-black-analysis.md:61-149,195-221,328-351; docs/reports/shadows-master.md:65-87,163-168; log E:\games\gtasa_skygfx_plus\skygfx_dbg.log lines 47-52,03:58:47.225 LegacySync #3440, 03:59:49.915 BldEntity, 04:00:01.206 FlushShieldReapply, 04:00:01.383 FlushDraw/CMP2, 03:59:49.381 CMP2, 03:59:14.945/24.939/34.945/44.947/54.942/04:00:04.950/14.942 PipeState/StateCoh, 03:59:17.079/21.090 ZState | status: report written only, nothing built (docs only), no source/INI changed

Fix type: docs | Duration: 2026-12-24 04:13:08-04:15:10 UTC | Files: docs/reports/class-b-shadow-blob-analysis.md
