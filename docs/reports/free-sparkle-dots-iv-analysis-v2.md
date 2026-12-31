# Colored sparkle dots in IV preset — v2 receipt analysis

Docs-only. No code edits or builds. Analyzed with `[SpriteQuad]`, `[FlushDraw]`,
`[CoronaFlush]`, `[SfFlushAdd]`, `[SfConsensus]`.

## Run identity

- Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
- IV preset: `[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1` at 11:20:11.265
- Receipt window used: 11:20:42-11:23:xx (post-IV-preset tail)
- Source refs: `src/render/spriteFlushShield.cpp`, `src/render/spriteflush_consensus.cpp`,
  `src/render/coronaShield.cpp`

## Executive summary

The colored sparkle dots are not a single emitter. The five receipts split them into
two main families:

1. **Primary: quiet-window unmapped alpha/FVF sprite flushes promoted to additive.**
   `caller=00000000`, no producer window, `blend=0 src=5 dst=6 op=1 zw=0 zen=0
   zf=8`, stage-0 `cop=3/aop=3` (SELECTARG1 TEXTURE). These are normal alpha
   sprites, but `[SfFlushAdd]` forces them to `src=2 dst=2` (ONE/ONE), so their
   solid 64/128px cloud textures render as bright colored sparkle dots/squares.
2. **Secondary: deferred-batch protection is working as designed but misclassifies
   family (1).** `[SfConsensus]` records `why=deferred-additive-hold` for
   `blend/src/dst` and refuses to heal the caches to the device's normal-alpha
   value while a deferred sprite batch is pending.

Corona point-light tail flushes (`0x700BCD`, cloud1, additive, depth-tested) and
the CClouds additive producer (`0x71422A`) are a different, intended additive
family and are not the quiet-window sparkle emitters.

## Evidence

### A. Quiet-window unmapped alpha sprites (primary sparkle family)

- `src/render/spriteFlushShield.cpp:1248-1273` (`[FlushDraw]`/`[FlushDraw3L]`)
  receipt:

  `[FlushDraw] prim=3 nv=56 ni=84 batch=14 shield=1 caller=00000000
  win(corona=0 pl=0 clouds=0 body=0 flush=0) blend=0 src=5 dst=6 op=1 zw=0
  zen=0 zf=8 atest=1 aref=1 tf=FF969696 s0(cop=3 ca1=2 ca2=0 aop=3 aa1=2
  aa2=0) fvf=0x144 stride=28 diffA=[255..255] n=56`

  `[FlushDraw3L] blend(rw=1 drv=1 dev=0) src(rw=2 drv=2 dev=5)
  dst(rw=2 drv=2 dev=6) zw(rw=0 drv=0 dev=0) zen(rw=1 drv=1 dev=0)`

- `src/render/spriteFlushShield.cpp:663-686` (`[SpriteQuad]`):

  `[SpriteQuad] tag=flush70CF20 count=14 maxSize=4px s0Bound=1
  texSize=128x128 col=(3,0,0,255) flushes=1 batchMax=14
  win(quads c=0 o=0 p=0 q=14) maxWin=quiet fvf=0x144 s0fmt=22
  callers(unmapped=14/1)`

- `src/render/spriteFlushShield.cpp:836-849` (`[SfFlushAdd]`):

  `[SfFlushAdd] n=1/8 site=flush70CF20 caller=00000000
  win(pl=0 corona=0 clouds=0 body=0) pre(b=0 src=5 dst=6 op=1 zw=0 ok=1)
  post(b=1 src=2 dst=2 op=1 zw=0 ok=1) ok=1`

- `src/render/spriteflush_consensus.cpp:549-556` (`[SfConsensus]`):

  `[SfConsensus] leak state=blend why=deferred-additive-hold mask=7
  rw=1 drv=1 dev=0`

  `[SfConsensus] leak state=src why=deferred-additive-hold mask=7
  rw=2 drv=2 dev=5`

  `[SfConsensus] leak state=dst why=deferred-additive-hold mask=7
  rw=2 drv=2 dev=6`

Interpretation:
- The device is in a normal-alpha / blend-off sprite shape, but both caches are
  additive because a deferred batch is pending.
- The flush is a small, solid-alpha (`diffA=[255..255]`), untextured-alpha
  sprite with no depth test.
- Forcing it to ONE/ONE additive makes it a bright colored sparkle dot.
- The producer is unmapped and no corona/pl/cloud window is open, so this is
  not a deferred glow batch and should not receive the additive override.

### B. Large quiet-window batches (same misclassification, bigger artifacts)

- `[FlushDraw]` large unmapped batches also show `caller=00000000`,
  `blend=0 src=5 dst=6`, `cop=3`, `zen=0 zf=8`, forced to additive.
- `[SfFlushAddSum] cls=deferred forced=1033/720/471/... lastCaller=00000000`
  (`src/render/spriteFlushShield.cpp:801-807`)
- `[SpriteQuad]` shows unmapped quads dominating interval counts, e.g.
  `unmapped=163347/719`, `maxSize=2338px`, `col=(109,36,31,255)`,
  `texSize=64x64`, `s0fmt=21/22`.

These are the same promotion path as (A), just larger batches: colored square
glow fields rather than 4px dots.

### C. CClouds additive producer (intended, not sparkle family)

- `[FlushDraw] caller=0071422A win(... clouds=1 ...) blend=1 src=7 dst=2`
  forced/reasserted to `src=2 dst=2` by `[SfFlushAdd]`.
- `[SpriteQuad] maxWin=cloud`, large quads, `col=(109,36,31,255)`.

This is the authored additive cloud path. It is visually glow-like, but it is
not the quiet-window misclassification.

### D. Corona point-light tail flushes (intended additive, separate TF leakage)

- `src/render/coronaShield.cpp:1221-1234` (`[CoronaFlush]`):

  `[CoronaFlush] site=0x700BCD s0=... tex=cloud1 64x64 ... fmt=0x6
  quads=0 blend=1 src=2 dst=2 op=1 zw=0 zen=1 zf=4 cop=4 aop=4
  tf=DFFFFFFF body=1 win(corona=1 pl=1 ...)`

- These are depth-tested additive cloud1 glows. The leaked `tf=` values are a
  real receipt symptom, but stage-0 is `MODULATE` (`cop=4/aop=4`), so the
  `tf` leakage is not by itself proof that it tints these draws. Treat as a
  separate diagnostic, not the primary sparkle-dot cause.

### E. Consensus summary

- `[SfConsensusSum]` aggregates the `deferred-additive-hold` events per 5s
  window (`src/render/spriteflush_consensus.cpp:483-504`).
- The hold is intentional: it prevents a deferred sprite batch from being locked
  to the normal-alpha value that the producer's exit-restore wrote into the
  device. The cost is that quiet alpha sprites in the same device state are
  promoted to additive by `[SfFlushAdd]`.

## Root cause

`spriteFlushAdditiveReassert()` assumes that any non-empty `0x70CF20` flush whose
device state is the documented exit-restore normal-alpha shape
(`blend=ON + SRCALPHA/INVSRCALPHA + ADD`) is a SilentPatch-deferred glow batch.
In the IV run, quiet/unmapped alpha and FVF sprite producers also land in that
shape. They are therefore forced to `ONE/ONE` additive. Their source textures are
64/128px cloud sprites with solid vertex alpha, so the result is bright colored
sparkle dots/squares on peds, cars, and ground.

## Fix status

- The source tree now contains a narrowed guard at
  `src/render/spriteFlushShield.cpp:1096-1103`: deferred additive force is skipped
  unless the pre-force device state is exactly
  `blend=ON + SRCALPHA/INVSRCALPHA + ADD`. Blend-off and other non-matching
  shapes are skipped and tallied as no-op/skip. The `0x715EFB` `SP_Faded`
  quiet-alpha path is preserved.
- The captured 11:20-11:23 run shows pre-guard behavior
  (`[SfFlushAdd] pre(b=0 src=5 dst=6 ...)` forced to additive), so either the
  deployed binary predates the guard or the guard was inactive. Re-run after
  deploying the current source to verify:
  - deferred-class forced count for blend-off alpha sprites drops to 0;
  - cloud (`0x71422A`) and corona (`0x6FB482`/`0x700BCD`) remain additive;
  - `[SfConsensus] deferred-additive-hold` may still appear (expected).
- Vehicle-side colored sparkle dots from the IV env/spec FX pass
  (`vehPs2FxPass`, c22/c23 NaN/Inf) are a separate defect tracked in
  `iv-vehicle-black-body-analysis.md` and are not covered by these five tags.

## Limits

- Docs only; no build or run performed in this lane.
- Only sampled receipts from a 16MB log; no screenshots were available here.
- The `tf=` leakage in `[CoronaFlush]` remains a separate diagnostic.