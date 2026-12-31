# SH-A4 - Depth/stencil state machine audit (shadows)

Lane SH-A4 (read-only; this file is the only write). Date: 2026-12-20/21.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.

Sources read: `src/render/shadowContract.cpp` (515 lines, rev 00:05),
`src/render/statecontract.cpp` (530 lines, rev 00:04), `src/render/statecontract.h`,
`src/render/depthPrepass.cpp` (356 lines, rev 20:49),
`src/render/postfx_temporal.cpp` (rev 20:52), `src/render/postfx.cpp` (rev 00:05),
`src/render/pipelinecommon.cpp`, `src/core/main.cpp` (rev 00:05),
`src/render/buildingPipe.cpp`, `src/render/envmap.cpp`, `src/render/waterPipe.cpp`,
`src/render/vehiclePipe.cpp`, `external/d3d9/rwplcore.h`,
`E:\games\gtasa_skygfx_plus\gta_sa.exe` (1.0 US, 14,383,616 bytes, disassembled with capstone),
`E:\SDKs\gta-reversed\source` (community RE source), `E:\SDKs\rwsdk` (RW headers),
`E:\games\gtasa_skygfx_plus\skygfx.ini` and `skygfx_dbg.log`.

Tags: **[V-SRC]** verified in this tree's source · **[V-EXE]** verified by disassembling the
shipping exe in this lane · **[V-LOG]** seen in the live log at read time · **[V-DOC]** stated in
a prior report/doc · **[INF]** inference · **[U]** unknown / needs a runtime probe.

> Revision caveat: several audited files were being edited by other lanes while this
> audit ran (mtimes above). Line numbers refer to those revisions. Two files changed
> under me mid-read; every claim below was re-checked against the current file.

---

## TL;DR

1. **The stencil buffer exists and is bound during the stencil volume pass.**
   RW 3.6 D3D9 selects `D24S8` for a 32-bit Z surface and sets
   `_RwHasStencilBuffer = TRUE` (`gta-reversed` `WindowedMode.cpp:1680-1806`,
   mirroring the shipping RW driver; global at `0xC97C3C`). The main camera clear is
   `rwCAMERACLEARZ` only (`gta-reversed app_game.cpp:320,419`) and the D3D9 driver
   **adds `D3DCLEAR_STENCIL` whenever it clears Z and `_RwHasStencilBuffer` is set**
   (`WindowedMode.cpp:1145-1165`). So the stencil buffer is also cleared once per
   frame in the normal path. [V-EXE]/[V-DOC]

2. **The D24S8 game DS is restored at every audited bind site on normal paths.**
   The only DS binds in the shadow phase are the game's own; `depthPrepass`,
   `CopyDepthToPrev`, `FxPassToRT`, `RenderLumaPass`, `guardedClearRTAndRestore`,
   `DrawPipeChain`, env-map span, water and neo car pipe all capture
   `GetDepthStencilSurface` and re-bind it. Residual risk is SEH escape paths and
   "restore the split verbatim" doctrine, not a missing restore. [V-SRC]

3. **The best-evidenced depth defect is a three-layer desync at shadow entry, not a
   missing stencil buffer**: the live log shows `dev ZFUNC=ALWAYS(8)` while the RW
   driver cache says `LESSEQUAL(4)` (drift `0x200`), plus `ZWRITE` `dev=0 vs drv=1`
   (`0x400`) and once `ZENABLE` `dev=0 vs drv=1` (`0x100`) at `[ShadowState]`
   probes. The stencil volume pass never writes `ZFUNC` (decoded below), so its
   z-fail mask inherits whatever the device holds. [V-LOG]/[V-EXE]

4. **Cross-frame "stencil mask residue" is not supported as the grey-splotch
   cause** - the per-frame Z clear clears stencil. Within-frame count residue is
   real (the composite pass KEEPs its counts), and is suspect #2. [V-EXE]/[INF]

5. The shadow contract is **off in every artifact capture and in the live INI**
   (`shadowContractEnable = 0`, `depthPrepassEnable = 0`, `stencilShadows = 1`), and
   the stencil-pass span is **capture-only** by design (`SP_ShadowVolume` exists in
   `statecontract.cpp:244-264` but has **no caller**). It cannot be the cause of the
   captured splotches today, and enabling it would not canonicalise the volume pass
   anyway. [V-SRC]/[V-DOC]

**3 most likely causes for "grey splotches extending randomly"** (ranked, details in §5):

1. Three-layer render-state desync entering the stencil volume pass (documented for
   `ZFUNC`/`ZWRITE`; same class for blend), so the stencil mask and the composite's
   depth/blend behaviour are computed from stale device state.
2. Stencil-count accumulation: the volume pass never clears its counts, the
   composite tests only bit 2 (`mask=4`) and KEEPs everything, counts wrap mod 256,
   and several stencil passes share one buffer per frame.
3. Non-stencil: a shadow-decal texture-addressing / projection leak (raw sampler
   `WRAP` left on the device while the RW cache believes `CLAMP`), which is the best
   fit for the full-screen tiled grey mosaic class.

`stencil buffer absent / depth-only prepass DS` ranks **low** (§5.5).

---

## 1. Depth-stencil formats: what is actually bound

| Target | Format | Owner / creator | Stencil? | Evidence |
|---|---|---|---|---|
| Main camera Z surface | 32-bit depth -> RW picks `D24S8` (then `D24X4S4`, then `D32`/`D24X8`, then 16-bit) | game / RW 3.6 driver | **yes** (`_RwHasStencilBuffer=TRUE` for D24S8/D24X4S4/D15S1) | [V-EXE] `WindowedMode.cpp:1680-1806`; DXVK conf keeps D24S8 (`docs/DXVK Compatibility.md:48`) [V-DOC] |
| `pRasterFrontBuffer` | 32-bit, 2048x2048 padded | game | (colour only) | [V-LOG] `[SMAA-DIAG] pRasterFrontBuffer ... depth=32` |
| depthPrepass DS | `D24S8`, **`D16` fallback** | `depthPrepass.cpp:170-176` | yes / **no on fallback** | [V-SRC] |
| prev-depth history | `R32F` colour RT | `postfx_temporal.cpp:79-116` | n/a | [V-SRC] |
| velocity | `A8R8G8B8` colour RT | `postfx_temporal.cpp:361-395` | n/a | [V-SRC] |
| env-map DS during sphere span | env Z raster (envMapSize²) | `envmap.cpp:1642-1660` | unknown, restored | [V-SRC] |

The `D16` fallback in `depthPrepass.cpp:174-176` is the only depth-only DS this tree can
create. While it is bound the stencil test is a no-op - but the prepass disables stencil
(`depthPrepass.cpp:281`), draws only PBR building meshes, and `QuarterDepth_End`
(`:324-356`) re-binds the saved DS (RT first, then DS, the correct D3D9 order). It is
**not** bound during the stencil volume pass (different phase; the live INI even has
`depthPrepassEnable = 0`). [V-SRC]

---

## 2. State table per pass

RW 3.6 enum note: this tree's `external/d3d9/rwplcore.h` correctly has
`rwRENDERSTATECULLMODE = 20` and stencil enable at 21 (the RW 3.7 SDK headers are two
ordinals lower from CULLMODE on). All decodes below use the 3.6 order, cross-checked
against `gta-reversed StencilShadows.cpp:131-200`.

### 2.1 Frame boundary - `pipeApplyWorldBaseline` (`pipelinecommon.cpp:2360-2422`)

| Layer | ZTEST | ZWRITE | ZFUNC | Stencil |
|---|---|---|---|---|
| L1 rw | park FALSE->TRUE | park FALSE->TRUE | (no rw twin) | untouched |
| L2 driver | park FALSE->TRUE | park FALSE->TRUE | park ALWAYS->**LESSEQUAL** | untouched |
| L3 device | TRUE (pin) | TRUE (pin) | **LESSEQUAL** (pin) | untouched |

This is the only place that heals a `ZFUNC` split, and it runs at frame boundaries
(`main.cpp:2195,2378,2400`; `postfx.cpp:5880` `[Final]`), not before the shadow phase of
the same frame. [V-SRC]

### 2.2 Main camera clear (`RwCameraClear`, `rwCAMERACLEARZ`)

| Item | Value | Evidence |
|---|---|---|
| DS | camera `D24S8`, MSAA | [V-EXE]/[INF] |
| D3D clear flags | `D3DCLEAR_ZBUFFER \| D3DCLEAR_STENCIL` (driver adds stencil) | [V-EXE] `WindowedMode.cpp:1145-1165` |
| stencil content | cleared to the RW stencil clear value (0) | [V-EXE] |
| mirror camera | explicitly `rwCAMERACLEARSTENCIL` at high quality | [V-DOC] `Mirrors.cpp:369` |

Consequence: in the normal path the stencil buffer starts each frame clean, so a mask
from the previous frame cannot survive.

### 2.3 CShadows decal passes - `CShadows::RenderStaticShadows` (0x708300), `RenderStoredShadows` (0x70A960)

| State | Static | Stored | Contract ON (`SP_ShadowDecal`, `statecontract.cpp:227-231`) |
|---|---|---|---|
| ZTEST | on | on | on |
| ZWRITE | off | off | off |
| ZFUNC | inherits | inherits | **ALWAYS** |
| Alpha test | ref 0 | ref 0 | **off**, ref 1 |
| Cull | inherits | **NONE** | **NONE** |
| Blend | inherits | inherits | SRCALPHA/INVSRCALPHA |
| Stencil | not touched | not touched | base block only; stencil untouched |
| Exit | leaves VALPHA FALSE, ZWRITE TRUE (`Shadows.cpp:644-645`) | early-out may skip exit writes | txn restores pre-pass block, then static re-asserts VALPHA FALSE/ZWRITE TRUE (`shadowContract.cpp:216-221`) |

### 2.4 `CStencilShadows::RenderStencilShadows` (0x7113B0) - decoded from the exe

This is the pass the shadow contract hooks (`shadowContract.cpp:367-422`). Verified
instruction by instruction in this lane; it matches `gta-reversed StencilShadows.cpp:131-200`
(including the "WTF is up with these states" block). All writes go through
`RwRenderStateSet` (`[RwEngineInstance+0x20]`); it never touches the device directly.

| Phase | Relevant state written |
|---|---|
| early-out | `if (GetFxQuality() < 1) return false; if (raster->zDepth < 0x20) return false;` (0x7113BD-0x7113D5) |
| volume setup | ZWRITE(FALSE), **STENCILENABLE(TRUE)**, SHADEMODE(FLAT), FOG(FALSE), TEXTURERASTER(NULL), VERTEXALPHA(TRUE), SRCBLEND(ZERO), DESTBLEND(ONE), STENCILMASK(0xFFFFFFFF), WRITEMASK(0xFFFFFFFF), FUNC(ALWAYS), FAIL/ZFAIL/PASS(KEEP), REF(0), ZTEST(TRUE) |
| front volume | ZFAIL(INCR), CULL(FRONT), draw |
| back volume | ZFAIL(DECR), CULL(BACK), draw |
| composite setup | VALPHA(FALSE), ZWRITE(TRUE), ZTEST(TRUE), **STENCILENABLE(FALSE)**, SHADEMODE(GOURAUD), CULL(BACK), ZWRITE(FALSE), ZTEST(FALSE), **STENCILENABLE(TRUE)**, FOG(FALSE), VALPHA(TRUE), SRCBLEND(SRCALPHA), DESTBLEND(INVSRCALPHA), SHADEMODE(FLAT), TEXTURE(NULL), CULL(NONE), REF(1), FUNC(LESSEQUAL), FAIL/ZFAIL/PASS(KEEP), MASK(4), WRITEMASK(1) |
| composite draw | full-screen quad, alpha = `50 * shadowStrength / 256` (`gta-reversed :189-192`) |
| exit | STENCILENABLE(FALSE), ZWRITE(TRUE), ZTEST(TRUE), VALPHA(FALSE), SHADEMODE(GOURAUD), CULL(BACK) |

Facts that matter:

- **ZFUNC is never written** by this pass. Its only RW states are the list above; ZFUNC
  has no RW enum at all. The volume's z-fail counting therefore depends entirely on the
  device `ZFUNC` inherited at entry. [V-EXE]
- **The composite does not clear the counts** - all three stencil ops are KEEP
  (`gta-reversed :182-186` confirms). Counts written by the volume (`INCR`/`DECR`,
  write-mask `0xFFFFFFFF`) stay in the buffer after the pass.
- The exit leaves `FUNC(LESSEQUAL)`, `REF(1)`, `MASK(4)`, `WRITEMASK(1)` behind with
  stencil disabled. The contract's `StencilBlock` (`shadowContract.cpp:63-139`)
  captures and restores this extended block when enabled.
- Two draws use blend `ZERO/ONE` (no colour) and ZWRITE off: **the volume geometry can
  only produce visible pixels if the device blend/zwrite state is out of sync with
  what the pass just requested.** [V-EXE]

### 2.5 depthPrepass (only around PBR building draws, when enabled)

| Item | Value | Evidence |
|---|---|---|
| RT | quarter-res `R32F`/`A8R8G8B8` | `depthPrepass.cpp:154-162` |
| DS | **own non-MSAA `D24S8`** (`D16` fallback), bound with the matching RT | `:168-176, :252-253` |
| clear | `D3DCLEAR_TARGET \| D3DCLEAR_ZBUFFER` - **no stencil** (owned DS, stencil disabled) | `:263-271` |
| Z state | ZENABLE TRUE, ZWRITE TRUE, ZFUNC **LESSEQUAL** | `:273-275` |
| stencil | **disabled** while bound | `:281` |
| restore | RT0 first, then DS, viewport, 11 raw states | `:324-356` |

Note `QuarterDepth_End` restores raw device values captured at Begin. If the three layers
were already split at entry it restores the split verbatim (it does not heal it) - same
doctrine as `StencilBlock`. `if(s_saved.ds || s_saved.rt)` skips the DS restore only when
both were NULL, which cannot happen after a successful Begin (`rt` is non-NULL). [V-SRC]

### 2.6 PostFX depth-history / full-screen passes

| Pass | RT during draw | DS during draw | ZTEST/ZWRITE | ZFUNC side effect | DS restore |
|---|---|---|---|---|---|
| `DrawVelocityBuffer` (`postfx_temporal.cpp:315-571`) | velocity A8R8G8B8 | game DS left bound | off/off (rw) | none | RT only |
| `CopyDepthToPrev` (`postfx_temporal.cpp:151-265`) | prevDepth R32F | **NULL** (`:202`) | off/off (`:190-191`) | none | `oldDS` at `:253` |
| `DrawPipeChain` (`postfx.cpp:8218-8489`) | ping-pong A/B, then `oldRT` | **NULL** for passes 1-2, not re-bound for pass 3 | off/off | none | `oldDS` at `:8468` |
| `FxPassToRT` (`postfx.cpp:~4550-4700`) | dst | **NULL** | off/off | **L2 ZFUNC = ALWAYS** via `FxProfileFullscreenPass` (`:4375`), never restored | RT/DS/VP at end |
| `RenderLumaPass` (`postfx.cpp:1064-1123`) | dst | **NULL** | off/off | none | `oldDS` at `:1119` |
| `guardedClearRTAndRestore` (`postfx.cpp:263-297`) | dst | **NULL** | unchanged | none | `oldDS` in its own `__try` |

The `ZFUNC=ALWAYS` write in `FxProfileFullscreenPass` is **L2-only**; `D3DRS_ZFUNC` is not
in `SaveRawGeomStates`' 9-state list (`postfx.cpp:3817-3827`) and not in the game's
`ImmediateModeRenderStates{Store,Set,ReStore}` 10-state round trip
(exe `0x700CC0/0x700D70/0x700E00`, which only handle texture raster/address, Z test,
shade mode, Z write, filter, src/dst blend, vertex alpha, fog). Nothing in the postfx
path puts the device `ZFUNC` back. [V-SRC]/[V-EXE]

---

## 3. Findings

### F1 - Three-layer ZFUNC/ZWRITE desync at shadow entry  [V-LOG]

From `skygfx_dbg.log` (session 23:40-23:51, later rotated by a new launch):

```
[ShadowState] shadow_state | dev stencil(en=0 func=4 ...) z(en=1 func=8 write=1)
                            | drv stencil(en=0 func=4 ...) z(en=1 func=4 write=1)  drift=0x200
[ShadowState] shadow_state | dev ... z(en=1 func=4 write=0) | drv ... z(en=1 func=4 write=1)  drift=0x400
[ShadowState] bld_shadow_in | dev ... z(en=1 func=8 write=1) | drv ... z(en=1 func=4 write=1) drift=0x200
```

`drift=0x200` is the ZFUNC bit (index 9 of the probe's 11-state list), `0x400` ZWRITE,
`0x100` ZENABLE. The probe runs at the top of the shadow code (`GetFxQuality_stencil`,
`main.cpp:1541-1561`, call sites `0x7113B8/0x711D95/0x70F9B8`). Because the probe is
throttled per tag, a given line may come from any of the three sites, but every source
is shadow code and the split is persistent across samples.

Mechanism: `FxProfileFullscreenPass` (`postfx.cpp:4375`) leaves L2 `ZFUNC=ALWAYS`; the
next draw flushes it to the device; a later L2-only restore back to `LESSEQUAL` (corona,
mirror, transparency, sprite-shield all restore per-layer snapshots) moves the cache
without a flush, leaving device `ALWAYS` vs cache `LESSEQUAL`. No pass owns `ZFUNC` at
L3, so the split can persist across the shadow phase.

Consequence for the volume pass (`ZFUNC` is never written there):
- device `ZFUNC=ALWAYS` -> every volume fragment passes depth -> `ZFAIL INCR/DECR` never
  fires -> stencil mask stays 0 -> the composite (`LESSEQUAL`, ref 1, mask 4) passes
  everywhere (`0 <= 0`) -> full-screen dark veil and **no cast shadows**. This matches
  the "missing ground shadows" class and the "whole scene dark" frames better than it
  matches the black wedges.
- device stuck on any other compare (e.g. GREATER) -> front/back counts no longer
  cancel -> counts like 4/8 appear outside true shadows -> bit 2 sets -> the composite
  paints grey, volume-shaped regions: "splotch extending randomly".

### F2 - Stencil counts accumulate; the composite never clears them  [V-EXE]

The composite tests bit 2 only (`mask=4`) and keeps all counts. A count of 4, 8, 12 ...
aliases to "in shadow"; 255+1 wraps to 0. Several stencil passes can run in one frame
(main view, mirror view at high quality, vehicle stencil shadows). The only reset is the
camera Z clear (which does clear stencil, see §2.2). Any pass that changes how many
fragments fail depth (F1, depth bias, a different DS) changes the net count and hence
the aliased mask. This is a vanilla fragility, but it is exactly the mechanism that turns
a state error into a geometric grey region.

### F3 - The game DS restore sites are complete on normal paths, thin on faults  [V-SRC]

Every `GetDepthStencilSurface` in the tree has a matching `SetDepthStencilSurface` on the
normal path (postfx `:272/:299`, `:1191/:1243`, `:4551/:4674`, `:6401/:6508`,
`:7557/:7687`, `:7881/:8031`, `:8324/:8468`; `postfx_temporal.cpp:180/:253`;
`depthPrepass.cpp:231/:331`; env-map span `:1648-1660/:1823`; water `:603/:2276`;
neo car pipe `:546/:719`). Exceptions:
- `FxPassToRT` / `RenderLumaPass` have no enclosing SEH around the body; a fault outside
  `guardedIm2DRender` would skip the restore. They run in the postfx tail, after the
  shadow phase, and the camera re-binds its DS next frame.
- `PostFX_CopyDepthToTexture` is dead with the depthhook removed (`g_intzTex == NULL`
  early return, `postfx.cpp:6400`).

### F4 - The shadow contract's stencil block is sound in order, blind in faults  [V-SRC]

`StencilBlock_Transfer(StencilRestore)` (`shadowContract.cpp:87-110`) restores L1, then
L2, then `_rwD3D9RenderStateFlushCache()`, then L3 - the documented three-layer order.
But if it faults between the L2 flush and the L3 pin, the SEH in
`ShadowContract_Restore` (`:175-204`) logs and continues to `stateTxnEnd`; the block is
then half-restored (device may hold the pass's value while the cache holds the captured
one). Only reachable with `shadowContractEnable=1`, which no artifact had.

### F5 - The contract preserves pre-existing layer splits by design  [V-SRC]

`stateTxnEnd` (`statecontract.cpp:400-419`) restores L2 then flushes then pins the captured L3. If the entry split was `L2=LESSEQUAL, L3=ALWAYS`, the flush writes LESSEQUAL and the pin re-writes ALWAYS - the split survives the span. That is deliberate ("each layer from its own domain"), but it means enabling the contract will not heal F1, and the `divergence` receipt counts it without acting.

### F6 - SP_ShadowVolume is defined but has no caller  [V-SRC]

`statecontract.cpp:244-264` encodes the volume as one two-sided block
(`cull NONE, FUNC ALWAYS, ZFAIL INCR / CCW DECR, ZFUNC LESSEQUAL`) and
`kScExtendedOwned` (`:272-281`) enables it. `grep SP_ShadowVolume` shows only declarations/comments: `StencilPass_hook` still uses `stateTxnBeginCapture` (`shadowContract.cpp:386`). As-is the volume pass is never canonicalised - it is only captured and restored.

### F7 - "Residue between frames" contradicts the RW clear path  [V-EXE]

The D3D9 driver clears stencil with Z whenever `_RwHasStencilBuffer` is set
(`WindowedMode.cpp:1145-1165`), and RW sets that flag for the D24S8 main depth. The
grey-splotch hypothesis "stencil mask residue survives between frames" therefore needs
one of: the camera clear running against a non-stencil DS (not reachable in the audited
order), `_RwHasStencilBuffer` being FALSE (only on D32/D24X8/D16 hardware - not our
D24S8), or the residue being *within* a frame (F2, supported).

---

## 4. Answers to the audit questions

| Question | Answer |
|---|---|
| Does the stencil buffer exist? | Yes on the shipping path: RW 3.6 prefers `D24S8` at 32-bit Z and sets `_RwHasStencilBuffer=TRUE`; only exotic format fallbacks lose it. [V-EXE]/[V-DOC] |
| Is it bound during the stencil volume pass? | Yes - the camera DS is bound; no code in that phase rebinds DS. The depth-only `D16` prepass DS is bound only during building PBR draws and restored by `QuarterDepth_End`. [V-SRC] |
| Does the D24S8 game DS get restored? | Yes at all audited sites on normal paths; fault paths in `FxPassToRT`/`RenderLumaPass` can skip it (after the shadow phase). [V-SRC] |
| Is ZFUNC/ZWRITE correct per pass? | ZFUNC is correct in the world baseline and wrong (desynced) at shadow entry: log shows device ALWAYS vs cache LESSEQUAL. ZWRITE drifts too (0x400). The volume pass sets ZWRITE/ZTEST itself but never ZFUNC. [V-LOG]/[V-EXE] |
| Can stencil mask residue survive between frames? | Not across frames in the normal path (Z clear clears stencil). Within a frame, yes - the composite KEEPs its counts. [V-EXE]/[INF] |

---

## 5. Ranked suspects for the grey splotches

Weights: evidence strength x fit to "grey splotch extending randomly".

### 5.1 Suspect 1 - Three-layer render-state desync at the stencil volume pass (HIGH)

- Evidence: F1 log drift (`ZFUNC 0x200`, `ZWRITE 0x400`); L2-only `ZFUNC=ALWAYS` writer (`postfx.cpp:4375`); ZFUNC absent from both save/restore lists (`postfx.cpp:3817-3827`; exe `0x700CC0` block); volume pass never writes ZFUNC [V-EXE].
- Fit: with `ZFUNC=ALWAYS` the mask is empty and the composite covers the screen (grey veil); with a stale non-ALWAYS compare the counts alias and the composite fills volume-shaped regions (grey splotch). Also explains black slabs if blend is desynced (volume geometry is ZERO/ONE "invisible" only when the device honours it).
- Confidence: **high** that the desync exists, **medium** that it produces the splotches.
- Cheap test: log `ZFUNC/ZWRITE/ZENABLE/SRCBLEND/DESTBLEND` at `StencilPass_hook` entry and after each volume draw; then force `pipeApplyWorldBaseline` immediately before `0x7113B0` and re-shoot.

### 5.2 Suspect 2 - Stencil-count accumulation / aliasing (MEDIUM)

- Evidence: F2; composite KEEP + bit-2 test; no per-pass clear; per-frame clear is the only reset [V-EXE].
- Fit: counts of 4/8 from unbalanced or mixed volume passes set bit 2 outside the true shadow; the composite is a soft grey quad, so the artifact is grey and follows volume silhouettes. Explains why the artifact "extends randomly" with caster geometry and scene position.
- Confidence: **medium**.
- Cheap test: `Clear(..., D3DCLEAR_STENCIL, ...)` on the shadow DS at `StencilPass_hook` entry (experiment only) and compare; or read back the stencil buffer after the pass and histogram it.

### 5.3 Suspect 3 - Shadow-decal texture addressing / projection leak (MEDIUM, non-stencil)

- Evidence: many raw sampler `WRAP` writes/restores (`waterPipe.cpp:2115-2143`, `chars.cpp:532-535`, `utilitynoise.cpp:407-409`, `vehiclePipe.cpp:1279-1292`, `buildingPipe.cpp:3082-3091`); RW `TEXTUREADDRESS` written L1-only in building/vehicle branches (`vehiclePipe.cpp:1821/2274`, `buildingPipe.cpp:1643/1861`); stored-shadow pass expects CLAMP (`Shadows.cpp:774`). A device left at WRAP while the cache says CLAMP makes the game's CLAMP a no-op -> shadow texture repeats across the projected quad [V-SRC]/[V-DOC].
- Fit: best match for the full-screen tiled grey block mosaic (class B `mvpGzagyoH/8WLsByjbke`); weaker for the black blob class.
- Confidence: **medium** for the mosaic, **low** for the blobs.
- Cheap test: force `rwRENDERSTATETEXTUREADDRESS=CLAMP` and `D3DSAMP_ADDRESS*` CLAMP on all stages right after the world phase; compare the mosaic.

### 5.4 Suspect 4 - Opaque composite / blend leak (MEDIUM, overlaps #1)

The composite quad is dark grey with alpha ~`50*shadowStrength/256`; if `SRCALPHA/INVSRCALPHA` is not honoured on the device (L3 stale ZERO/ONE from the volume block), the quad becomes an opaque black/grey shape. Same desync family as #1, different state bits. The S1 batch log had `[BUILDING] alpha/blend layer-3 drift repaired ... dev d3d=7`, showing blend drift is live in this build. [V-DOC]

### 5.5 Suspect 5 - Stencil buffer absent / depth-only prepass DS (LOW)

- Would require the camera DS to be depth-only (D32/D24X8/D16) or the prepass `D16` DS to be bound during the volume pass.
- Contradicted by: D24S8 preference and `_RwHasStencilBuffer=TRUE` (§1); the prepass runs in the building phase and restores; `depthPrepassEnable=0` in the live INI and all captures; the stencil pass even early-outs when the raster Z depth `< 0x20` (`0x7113CA`). [V-EXE]/[V-SRC]
- If it did happen: stencil test always passes -> composite covers everything (uniform veil), not geometric splotches.
- Confidence: **low**.

### 5.6 Suspect 6 - Contract stencil-restore half-fault (LOW)

Only with `shadowContractEnable=1` (no artifact had it), and only if the restore faults mid-way (F4). Worth keeping SEH-hardened, not a suspect for the captures.

---

## 6. Recommended probes (ordered by information per unit cost)

1. Extend `pipeProbeShadowState` to also read `SRCBLEND/DESTBLEND/BLENDOP` and to run at `StencilPass_hook` entry **and** after the two volume draws (unthrottled first N frames) - separates F1 from F2.
2. Apply `SP_ShadowVolume` via `stateTxnBegin` instead of `stateTxnBeginCapture` in an experimental build (it pins `ZFUNC=LESSEQUAL`, two-sided INCR/DECR, colour-write none) and A/B the artifact.
3. Histogram a stencil readback (SYSTEMMEM copy) after the pass over a few frames - tests F2 directly.
4. Force sampler `CLAMP` after the world phase - tests suspect 3 cheaply.
5. Bisect `shadowContractEnable` 0/1 and `stencilShadows` 1/0 in the same scene as `shad-A1-captures.md` #7 to keep the decal half and the volume half separate.

---

## Appendix - file:line index

- Stencil block / restore: `shadowContract.cpp:63-139`, `:175-204`; span: `:242-422`; install `:424-515`.
- Profiles / columns: `statecontract.cpp:76-140` (mapping), `:146-265` (table), `:227-231` (`SP_ShadowDecal`), `:244-264` (`SP_ShadowVolume`), `:272-281` (extended ownership), `:327-347` (apply), `:400-419` (txn end); `statecontract.h:60-97` (`ScState`).
- Depth prepass: `depthPrepass.cpp:168-176` (DS create), `:206-319` (Begin), `:263-271` (clear), `:324-356` (End).
- Depth history: `postfx_temporal.cpp:79-116` (prev-depth RT), `:151-265` (`CopyDepthToPrev`), `:315-571` (`DrawVelocityBuffer`); call order `postfx.cpp:5308-5344`.
- Raw-state guard / ZFUNC leak: `postfx.cpp:3817-3838`, `:4375`, `:8468`.
- Device-state chokepoint / probe / baseline: `pipelinecommon.cpp:1649-1671`, `:2299-2332`, `:2360-2422`.
- Probe hook: `main.cpp:1541-1561`, `:5789-5791`.
- Exe decode: `0x7113B0-0x7116D8` (volume pass), `0x700CC0/0x700D70/0x700E00` (immediate block), `0x53E0B2-0x53E159` (CShadows dispatcher); anchors `E:\SDKs\gta-reversed\source\game_sa\StencilShadows.cpp:131-200`, `Shadows.cpp:557-563,644-645,770-777`, `Mirrors.cpp:369`, `app\platform\win\WindowedMode.cpp:1145-1165,1680-1806`.
