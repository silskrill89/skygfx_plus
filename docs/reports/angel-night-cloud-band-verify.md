# Night cloud band fix — verification

Lane: Particle-1 (free). Scope: log/report only (no source edits).
Evidence: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
(run 13:09:52.410 → 13:16:07.013 local, 145,576 lines, mtime Dec 25 13:16).
Owner source: `src/render/spriteFlushShield.cpp`.

## Verdict

**Fix effective — cloud band no longer reproduces.**

The quiet-window alpha cloud producer (`caller=0x715EFB`,
`CClouds::RenderBottomFromHeight` tail flush into `0x70CF20`) is no longer
forced to additive ONE/ONE. Every sampled quiet flush kept its authored
SP_Faded block (blend ON, SRCALPHA/INVSRCALPHA, BLENDOP ADD, ZWRITE OFF), and
the 0x715EFB caller never reappears under any additive class.

## Evidence

### 1. `[SfFlushAddSum] cls=cloudalpha` — fix class routes here, never forces

65 lines, 13:10:35.597 → 13:16:06.085, **every one** has `forced=0 fail=0
lastCaller=00715EFB`; total `already=30089`.

| line | time | excerpt |
|---|---|---|
| 15995 | 13:10:39.907 | `cls=cloudalpha forced=0 already=498 fail=0 lastCaller=00715EFB` |
| 21131 | 13:10:44.908 | `cls=cloudalpha forced=0 already=753 fail=0 lastCaller=00715EFB` |
| 144852 | 13:16:06.085 | `cls=cloudalpha forced=0 already=244 fail=0 lastCaller=00715EFB` |

`forced=0` = the pre-state already equals the SP_Faded target, so the hook
takes the no-op "already" path (wrong fix would log `forced>0` and rewrite to
ONE/ONE). `fail=0` = no read-back mismatch.

### 2. `[FlushDraw] caller=00715EFB` — the batch still draws with authored alpha

78 lines; latest:

- 13:16:03.089 `caller=00715EFB win(corona=0 pl=0 clouds=0 body=0 flush=0)
  blend=1 src=5 dst=6 op=1 zw=0 ... atest=1 aref=100`
- 13:16:05.089 same (`nv=40 ni=60 batch=10`, `zw=0`).

`src=5 dst=6` = SRCALPHA / INVSRCALPHA → alpha scales colour and coverage, i.e.
soft cloud puffs, not additive glow.

### 3. `[SfFlushAddSample] caller=00715EFB` — geometry/state receipt

Only 2 samples (bounded 2/caller), both 13:10:34 (lines 12048, 12122):
`caller=00715EFB prim=3 nv=76 ni=114 s0(64x64 fmt=21) rwTex(64x64 d=32 f=5
tex=cloudmasked) atest=1 afunc=5 aref=100 ... vcol=[139,117,97,20|...]`

- `s0 fmt=21` = A8R8G8B8 → `cloudmasked` carries real alpha (not the opaque
  X8 path).
- `vcol` alpha = 20/255 → translucent billboards.
- Under `already` the `[SfFlushAdd]` receipt (write path only) never fires for
  this caller: 0 of 240 `[SfFlushAdd]` lines carry `caller=00715EFB`, and all
  40 printed `ok=1` lines belong to other classes (cloud `0x71422A`,
  deferred `0x00000000`).

### 4. `[SpriteQuad] tag=flush70CF20` — band would show as giant cloud quads

98 lines, 13:10:35.590 → 13:16:06.074; 64 carry `maxWin=cloud` (the
`CClouds::Render` `0x71422A` window), 2 `maxWin=quiet`, 19 `maxWin=corona`.
Quiet-window cloud alpha quads stay small (13:10:30.584 `count=33`,
13:12:24.106 `count=7991`), no runaway `cloudmasked` quad signature — the
giant-quad signature tied to the band is absent for the quiet caller. The
remaining `maxWin=cloud` giant quads (up to `maxSize=2437px` @ 13:14:39.289,
line 121522, `s0fmt=22`) belong to the additive `CClouds::Render` producer,
which is by-design `SP_AdditiveGlow` and not the band class.

### 5. Deferred class no longer claims 0x715EFB

64 `cls=deferred` lines, all `lastCaller=00000000` (0 with `00715EFB`) — the
previous run's `cls=deferred ... lastCaller=00715EFB` misclassification is gone.

## Source map (owner file:line)

| Site | Location | Role |
|---|---|---|
| `kCloudBottomCaller = 0x715EFBu` | `src/render/spriteFlushShield.cpp:1022` | identifies the quiet alpha cloud flush |
| `quietAlpha = (!anyWin && hasBatch && callerSite == kCloudBottomCaller)` | `src/render/spriteFlushShield.cpp:1023-1024` | routes to cloudalpha instead of additive |
| `cls = quietAlpha ? SF_FLUSH_ADD_CLASS_CLOUDALPHA : ...` | `src/render/spriteFlushShield.cpp:1025-1029` | class table (enum `:751`) |
| `prof = quietAlpha ? SP_Faded : SP_AdditiveGlow` | `src/render/spriteFlushShield.cpp:1053` | target profile |
| `if(!nonTarget){ tally(cls,1); return false; }` | `src/render/spriteFlushShield.cpp:1081-1084` | "already" no-op path seen in log |
| `spriteFlushAdditiveReassert` | `src/render/spriteFlushShield.cpp:986-1114` | fix body |
| `spriteFlushAddSampleReceipt` | `src/render/spriteFlushShield.cpp:866-...` | per-caller sampling (2 lines/caller) |
| `tally`/sum emitter | `src/render/spriteFlushShield.cpp:780-812` | produces `[SfFlushAddSum]` lines |

## Residual / caveats

- Log confirms state, not pixels; no screenshot leg in this run.
- `s0fmt=22` (X8R8G8B8) still appears on the additive `CClouds::Render` cloud
  path (`maxWin=cloud`), pre-existing, out of scope for this fix.
- 0x715EFB only got 2 sample lines per run by design; the 65 sum lines cover
  the rest.

## Status

VERIFIED via log counters (forced=0/already=30089/fail=0) — no source edits.
