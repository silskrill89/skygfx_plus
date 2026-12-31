# Sparkle-dots residual fix — quiet-window corona-atlas additive re-assert

Project: `C:\Dev\shaisse_hub\skygfx_plus` (GTA SA ASI, MSVC).
Evidence: deployed log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (session 2026-12-25
13:49:33–13:55:57, build 2,954,240; second session 14:06:43–14:09:38 on the 14:00 ASI),
`gta_sa.exe` v1.0 US disassembly (pefile+capstone), `SALodLights.asi` image scan.

## 1. Root cause

The residual dots are **corona/LOD-light atlas sprites drawn without additive
blending** — the black square is the atlas's opaque black surround, the tiny coloured
centre dot is the radial glow.

1. **Producer / atlas.** The texture is the 128x128 `X8R8G8B8` (fmt=22, no alpha
   channel → the sampler returns alpha 1) game corona atlas:
   `[SfFlushAddSample] n=5/6/7 ... caller=006FB482/00529350 ... s0(128x128 fmt=22)
   rwTex(128x128 d=32 f=6 ras=08019650 tex=other)` (13:50:20.495, 13:51:40.892;
   same in the 14:06 run at 14:07:25.812).
   `CCoronas::Init` (exe `0x6FAA70-0x6FAAC5`) fills a 10-slot `RwTexture*` array at
   `0xC3E000` with `coronastar`/`coronamoon`/`coronareflect`/`coronaheadlightline`/
   `coronaringb`; `SALodLights.asi` resolves `0x70CE30` (CalcScreenCoors),
   `0x70CF20` (FlushSpriteBuffer), `0x70E780` (RenderBufferedOneXLUSprite_Rotate_Aspect)
   and `0xC3E000` itself (`mov [0x100ec950],0x70cf20` at ASI RVA `0x11ACE`,
   `mov [0x100ec958],0x70e780` at `0x11AE2`, `mov [0x100e50e4],0xc3e000` at `0x11ABA`)
   and flushes its LOD coronas from its own module code.

2. **Caller attribution is unmapped/0 by construction.** SALodLights calls
   `0x70CF20` from its module (base `0x10000000`, outside the stack scanner's
   `0x401000..0x856000` exe range); the scanner walks up and either finds nothing
   (`caller=00000000`) or a stale mid-instruction stack value (`6FB482`, `529350`).
   The per-frame counts confirm the bucket is this producer, not a stray world sprite:
   `[SpriteQuad]` quiet-window `unmapped` is ~1000 quads/frame (3.4 full-buffer
   flushes/frame of ~300 quads at 60 fps, e.g. 14:09:31 `unmapped=314177/1019`),
   and `[SfFlushAddSum] cls=deferred` forced+already equals the unmapped flush count
   (14:09:31: 723+298 = 1021 ≈ 1019). `cls=corona` (CORONA window open, forced
   additive) is only ~12 quads/frame (the game's own CCoronas; its tail `0x6FB621`
   is patched to `RET` by the other module).

3. **Why the dots survived the previous fix.** `spriteFlushAdditiveReassert`'s
   quiet-window shape gate (`src/render/spriteFlushShield.cpp`, added in
   `free-sparkle-dots-iv-analysis-v2` / `angel-sparkle-dots`) forces `SP_AdditiveGlow`
   only when the live device already holds `blend=1 src=5 dst=6 op=ADD`, and SKIPS
   every other shape. The device at these flushes oscillates:
   - `pre(b=1 src=5 dst=6)` → forced additive (correct) — `deferred forced=...`;
   - `pre(b=0 src=5 dst=6)` → **skipped** (`already` tally) — `[FlushDraw] blend=0
     src=5 dst=6 op=1 zw=0 zen=0 zf=8 atest=1 aref=1 s0(cop=3..4) fvf=0x144
     stride=28 ... caller=00000000` at 13:50:12.614, 13:50:14.614, 13:50:48.070,
     13:50:52.071, 13:51:12.087, 13:54:20.454, 13:55:32.588, 13:55:52.631 and
     live 14:07:18.274 / 14:07:20.275 / 14:08:13.452 / 14:09:17.659 (batch up to
     384 = full buffer).
   With `ALPHABLENDENABLE=0` the fixed-function stage output (texture sampled;
   stage-0 consensus even repaired `cop=3 → cop=4`, `[SfStage0] why=bound-texture-
   ignored ... ok=1` at 14:07:18.274-283) is written straight to the framebuffer:
   `X8` alpha=1 → the black surround and the coloured centre replace the scene.
   `blend=1 src=5/6` would do the same (alpha=1); `ONE/ONE` is the authored corona
   contract and shows only the dot.
   The `[SfConsensus]` leak (2 lines, `why=deferred-additive-hold`) and
   `[SpriteWin] frame-close leak coronas=2` confirm the CORONA window is already
   closed when these flushes land (quiet window → `cls=deferred`).

4. **Not the cause (checked and excluded).**
   - `0x701FE9` (`site=flush701FE9`, 2048x2048 fmt=22, `diffA=[0..0]`): vertex
     alpha 0 under `SRCALPHA` is a no-op contribution; `[Flush701FE9]` repair=0.
   - `0x715EFB` cloudalpha: binds `cloudmasked` (fmt=21, has alpha), SP_Faded —
     not a corona texture, still excluded from the additive force.
   - `0x71422A` CClouds: cloud1 + forced additive — unchanged.
   - `CPointLights` glow/cone (`0x700B6B`/`0x700817`): zero `[HaloDraw]` /
     `[CoronaDraw]` receipts in both sessions (no puff draw executes); the
     `[CoronaFlush] site=0x700BCD` tail always sees `quads=0`.

## 2. Fix

`src/render/spriteFlushShield.cpp`
- New `spriteFlushCoronaAtlasSlot()`: reads the bound stage-0 texture raster from
  the rw cache L1 (`rwRENDERSTATETEXTURERASTER`, what the draw commits) and matches
  it against the 10 `RwTexture*` slots at `0xC3E000` (`t->raster`), SEH-guarded,
  reads only. Returns the matching slot (0..9) or -1.
- `spriteFlushAdditiveReassert`: in the quiet-window path, a non-empty batch whose
  bound texture is a corona atlas (`coronaAtlas`) bypasses the normal-alpha shape
  gate and gets `SP_AdditiveGlow` (blend TRUE, ONE/ONE, ADD, ZWRITE FALSE) through
  `pipeDeviceStateSet` + `ZState_ForceZWrite`, with the same pre/post device
  read-back and `spriteFlushAddTally` accounting (`cls=deferred`). `quietAlpha`
  (`0x715EFB`) is excluded when `coronaAtlas` is true (cloudmasked never matches).
  The device already holding the target is still a no-write `already` path;
  incomplete pre-reads still never force.
- New bounded receipt `[SfFlushCorona]` (first 8 per run, POD static, no allocation):
  `n=%d/8 site=%s caller=%08X atlasSlot=%d action=forced|already|prefail
  pre(b= src= dst= op= zw= ok=) post(...) (want b=1 src=2 dst=2 op=1 zw=0)`.

`src/render/spriteflush_consensus.cpp`
- `spriteFlushConsensusStage0`: when the raw device `GetTexture(0)` is null at the
  hook (the flush hook runs before RW commits the L2 texture raster), fall back to
  the rw-cache L1 raster to decide "textured batch". A producer that cleared the
  raster leaves L1 NULL → untextured batches are still untouched.

### Preserved
- `SP_Faded` for `0x715EFB` cloudalpha; cloud additive for `0x71422A`; deferred
  quiet force for `1/5/6` glow batches; the shape gate for non-corona quiet
  batches; consensus device-authority + bounded one-batch hold; legacyFaithful
  bypass (`lf_win()`); all existing receipt formats/caps; SEH guards; no COM
  refcount changes, no heap allocation.

### Hardening
- `spriteFlushCoronaAtlasSlot` reads the game array inside its own `__try/__except`
  and returns -1 on fault; the new receipt state is a POD static (render thread
  only, no dynamic init); no new COM AddRef/Release pairs (the helper reads raw
  pointers, no GetTexture/GetStreamSource).

## 3. Validation

Command: `python tools/fast_build.py --fastest`
- Exit code: `0`
- Shaders: `0 compiled, 96 up-to-date, 0 failed`
- MSBuild Release|Win32 (incremental): ok
- Deployed ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,955,776 bytes**
  (mtime 2026-12-25 14:13)
- Note: the deploy step (`kill_game_process`) terminated a running `gta_sa.exe`
  (pid 14076, the 14:06:43 session) before MSBuild/deploy — the parent brief said
  gta_sa.exe was not running; it had started at 14:06.
- Receipt strings found in the deployed ASI (grep -a): `[SfFlushCorona]`,
  `atlasSlot=%d`, `action=%s`, `prefail`, `(want b=1 src=2 dst=2 op=1 zw=0)`,
  `SfFlushAddSample`, `SfConsensus`, `Flush701FE9` — all present.

## 4. Expected in the next run

- `[SfFlushCorona]` lines show `atlasSlot=0..9` with `action=forced` for quiet-window
  corona-atlas flushes (pre `b=0 src=5 dst=6` and `b=1 src=5 dst=6`) and
  `post(b=1 src=2 dst=2 op=1 zw=0 ok=1)`; `action=already` when already additive.
- `[SfFlushAddSum] cls=deferred forced=...` rises to cover the ~1/3-2/3 of unmapped
  flushes that previously counted `already` as shape-skip; `cls=cloudalpha`
  unchanged (`forced=0 already>0`); `cls=cloud` unchanged.
- Visual: no black squares with coloured centre dots over the dusk horizon
  (SALodLights LOD coronas) / lamps / car lights; clouds unchanged.
- `[FlushDraw]` blend=0 rows for `caller=00000000` still print (the probe is
  pre-force) — read them together with `[SfFlushCorona]`.

Fix type: sparkle-dots | Duration: 2026-12-25T14:00:00Z-2026-12-25T14:13:21Z | Files: src/render/spriteFlushShield.cpp, src/render/spriteflush_consensus.cpp, docs/reports/sparkle-dots-residual-fix.md
