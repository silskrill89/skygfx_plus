# Night glow-band / faint square outline at quiet flush caller 0x715EFB

Lane: fixer. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Evidence: `gta_sa.exe` v1.0 US (base 0x400000) disassembled with pefile+capstone,
`E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (run 04:55:46-05:00:34 UTC, build
2,862,592), cross-check against gta-reversed `Clouds.cpp` (`RH_ScopedInstall`
address table).

## 1. Caller 0x715EFB identified [EXE]

`0x715EFB` is `call 0x70CF20` (`CSprite::FlushSpriteBuffer`) at the end of

**`CClouds::RenderBottomFromHeight`** - function `0x7154B0`..`0x715F3D`
(gta-reversed: `RH_ScopedInstall(RenderBottomFromHeight, 0x7154B0)`; the
disassembly matches the reimplemented body line for line).

- Only caller: `0x53E121` (`call 0x7154b0`), inside the scene render function
  `0x53DF40` (the same function that calls `CClouds::Render` 0x713950 at
  0x53DFA0).
- `0x7154B0` prologue `sub esp, 0x44`; ends `0x715F3D ret`.
- **Geometry (28 cloud quads)**: loop `0x715693`-`0x715B07` (bound `cmp edx,0x1c`
  at 0x715B04 = 28 quads) fills `0xC4D958`/`0xC4B958`; drawn via
  `RwIm3DTransform 0x7EF450` at `0x715B1D` with flags `0x19` =
  `rwIM3D_VERTEXUV|rwIM3D_VERTEXXYZ|rwIM3D_VERTEXRGBA`, indices
  `RwIm3DRenderIndexedPrimitive 0x7EF550` at `0x715B36`, `RwIm3DEnd 0x7EF520`
  at `0x715B3E`.
- **Geometry (30 cloud billboards)**: `CSprite::InitSpriteBuffer` (`call
  0x70CFB0`) at `0x715B57`; loop `0x715B80`-`0x715EF5` (`cmp ebx,0x1e` at
  0x715EF2 = 30 sprites); tables `0x8D5818` (X), `0x8D57A0` (Y), `0x8D5658`
  (random, 80 entries, `idiv 0x50`); heights LOW_Z=160 (0x71557D stores
  0x43200000) / HIGH_Z=190 (0x715585 stores 0x433e0000); per-sprite screen
  test `0x70CE30` at `0x715E8B`, submission
  `CSprite::RenderBufferedOneXLUSprite 0x70E4A0` at `0x715EDF`; flush
  `call 0x70CF20` at **`0x715EFB`**.
- **Texture bound on stage 0**: `0x715640`-`0x715651`
  `mov edx,[0xC6AA7C]; mov eax,[edx]; RwRenderStateSet(1 /*TEXTURERASTER*/,
  eax)` -> `gpCloudMaskTex` = **`cloudmasked`** (loaded from the `particle`
  TXD in `CClouds::Init` at `0x7138F3`-`0x71390C` into `0xC6AA7C`; the
  `0xC6AA78` `cloud1` raster is used by `CClouds::Render` 0x713950 and
  `CPointLights::Render`). Log confirms 64x64, `s0fmt=21/22`
  (A8R8G8B8/X8R8G8B8), `col=(109,36,31,255)` = timecycle
  fluffy-cloud-bottom colour (`[SpriteQuad]` 04:56:42.671).
- **Blend / render-state block the exe sets before the flush**
  (`RwRenderStateSet(state, value)` is `call [RwEngineInstance 0xC97B24+0x20]`;
  enum values from `external/d3d9/rwplcore.h:5066`):
  | Site | State | Value |
  |---|---|---|
  | `0x7155EE`/`0x7155F0`/`0x7155FE` | 8 `rwRENDERSTATEZWRITEENABLE` | 0 (FALSE) |
  | `0x715601`-`0x71560A` | 6 `rwRENDERSTATEZTESTENABLE` | 1 (TRUE) |
  | `0x71560D`-`0x715617` | 12 `rwRENDERSTATEVERTEXALPHAENABLE` | 1 (TRUE) |
  | `0x71561A`-`0x715624` | 14 `rwRENDERSTATEFOGENABLE` | 0 (FALSE) |
  | `0x715627`-`0x715630` | 10 `rwRENDERSTATESRCBLEND` | **5 = rwBLENDSRCALPHA** |
  | `0x715633`-`0x71563D` | 11 `rwRENDERSTATEDESTBLEND` | **6 = rwBLENDINVSRCALPHA** |
  | `0x715640`-`0x715651` | 1 `rwRENDERSTATETEXTURERASTER` | `*0xC6AA7C` (`cloudmasked`) |
- **Post-flush restore** (`0x715F00`-`0x715F30`, right after the 0x715EFB call):
  state 1 = NULL (0x715F00/02/0A), state 0xc = 0 (0x715F0D/12/16), state 8 = 1
  (0x715F19/1F/21), state 6 = 1 (0x715F26/2C/2E). The function does NOT
  restore SRCBLEND/DESTBLEND/FOGENABLE/CULLMODE (same leak family documented in
  `src/render/env_shared.h:58-69`).

So this is a **normal alpha-blended cloud** pass matching `SP_Faded`
(blend TRUE, SRCALPHA / INVSRCALPHA, BLENDOP ADD, ZWRITE FALSE), the same
profile `state_profiles.cpp:20` (`SP_Faded`). It is NOT an additive ONE/ONE
producer. (`CClouds::Render` 0x713950 is the additive ONE/ONE function:
`0x713996`-`0x7139A7` sets src=2 dst=2, and its flush sites are
0x714019/0x71422A/0x714387 -> 0x70CF20.)

Note the inherited alpha test at the flush: `[FlushDraw]` logs `atest=1
aref=100`; `0x7154B0` never sets ALPHATEST/ALPHAREF, so those come from
upstream state.

## 2. Why the previous run showed glow dots + faint squares

At the 0x715EFB flushes the live state was already the authored alpha block:

- `04:56:44.278 [FlushDraw] prim=3 nv=72 ni=108 batch=18 caller=00715EFB
  win(0/0/0/0/0) blend=1 src=5 dst=6 op=1 zw=0 ... atest=1 aref=100 ...
  fvf=0x142 stride=24 diffA=[0..255]`
- same timestamp `[FlushDraw3L] blend(rw=1 drv=1 dev=1) src(rw=5 drv=5 dev=5)
  dst(rw=6 drv=6 dev=6) zw(rw=0 drv=0 dev=0)` (also 04:56:46.282,
  04:56:56.398).

`spriteFlushAdditiveReassert` however classified every quiet-window flush with
`hasBatch` (`0xC6A158 > 0`) as a deferred additive producer: pre 5/6 is
"non-additive" vs ONE/ONE, so it wrote `SP_AdditiveGlow`. The
`[SfFlushAddSum] cls=deferred forced=720..1083 already=0 fail=0
lastCaller=00715EFB` lines (e.g. 04:56:42.683) prove every one of these
flushes ran with `post(b=1 src=2 dst=2 op=1 zw=0)`.

With ONE/ONE the source factor ignores both vertex alpha (`diffA=[0..255]`
fade toward the sprite edge) and texture alpha: every texel that passes the
inherited alpha test adds its RGB. At dusk/night the fluffy-cloud-bottom colour
is yellow/orange (`col=(109,36,31,255)` in the receipt, brighter variants in the
screenshots), and the `cloudmasked` RGB border/filter-edge texels are non-zero,
so the result is a band of yellow/orange glow dots with faint square outlines.
With the authored SRCALPHA/INVSRCALPHA block, alpha scales both colour and
coverage -> soft translucent cloud puffs (the previous opaque black squares
came from the blend-off/REPLACE path: `src`/`dst` are ignored when
`ALPHABLENDENABLE=FALSE`, painting cloudmasked RGB directly).

## 3. Fix applied [SRC]

`src/render/spriteFlushShield.cpp`:

1. `spriteFlushAdditiveReassert`: quiet-window caller `0x715EFB`
   (`hasBatch && !anyWin && callerSite == 0x715EFB`) is routed to class
   `cloudalpha` (`SF_FLUSH_ADD_CLASS_CLOUDALPHA`) with target profile
   **`SP_Faded`** (blend TRUE, SRCALPHA/INVSRCALPHA, BLENDOP ADD, ZWRITE FALSE)
   instead of `SP_AdditiveGlow`. Pre-state matching the target is a no-op
   (`already`, no device write); only an actual drift is rewritten (via
   `pipeDeviceStateSet` L1+L2+L3 and `ZState_ForceZWrite`). Additive
   producers (point-light/corona/cloud windows, deferred buffered batches)
   keep `SP_AdditiveGlow`, so the fixed black-square class is unchanged.
   `spriteFlushAddReceipt` now takes explicit want values (prints
   `want b=1 src=5 dst=6 ...` for cloudalpha, `want b=1 src=2 dst=2 ...` for
   additive) instead of hard-coded ONE/ONE.
2. `spriteFlushAddSampleReceipt`: per-caller budget. `callerSite == 0`
   (startup 128x128 flushes that burned all 8 slots at 04:56:32.671-04:56:32.764)
   is skipped and never consumes a slot; up to 8 distinct callers get up to 2
   lines each (total still capped at `SF_FLUSH_ADD_SAMPLE_MAX` = 8 lines/run).
   The hook also invokes the sample when caller==0x715EFB && spriteBatch>0 even
   if the force was a no-op (already authored), so the next run receipts the
   cloudmasked + alpha-test + vcol state of this caller.
3. Comments corrected: 0x715EFB is not one of `CClouds::Render`'s sites.

`legacyFaithful` bypass (`lf_win()` early return in `spriteFlushAdditiveReassert`
and the hook's `flushShield && !lf_win()`) is untouched.

Out of scope / residual observation: the 28-quad Im3D part of
`RenderBottomFromHeight` (drawn at `0x715B13`-`0x715B43`, before the sprite
flush) shares the same authored 5/6 state but is not behind the flush hook; if
a future log shows state drift at that Im3D draw it would need a separate
producer-window hook around `0x7154B0`.
