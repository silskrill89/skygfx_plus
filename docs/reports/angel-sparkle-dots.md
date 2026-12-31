# Angel sparkle dots — IV preset, latest-run receipt analysis

Docs-only lane. No code edits, no build.

- Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (16.8 MB, written 13:16)
- Session: `[SESSION] === skygfx run 2026-12-25 13:09:52 pid=24240 ===`
  build `DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)`
- Preset: `[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1` (13:09:52.432)
- Receipt window: 13:10:30 – 13:16:08 (all five receipts sampled)

## 1. Receipt inventory (this run)

| tag | lines | notes |
|-----|-------|-------|
| `[FlushDraw]` | 164 | per-flush device snapshot before the 0x70CF20 draw |
| `[CoronaFlush]` | 127 | site 0x700BCD, cloud1 64x64, additive |
| `[SpriteQuad]` | 85 | 5 s interval quad/bounds digest per flush tag |
| `[SfFlushAdd]` | 24 | 8 per producer class, first-N only |
| `[SfConsensus]` | 512 | leak lines, `why=deferred-additive-hold` |
| `[SfFlushAddSum]` | 208 | 5 s tallies per class (steady state) |

## 2. What each producer actually rasterises

**cloudalpha — caller 0x715EFB (CClouds::RenderBottomFromHeight tail)**

```
[FlushDraw] prim=3 nv=40 ni=60 batch=10 shield=1 caller=00715EFB
  win(corona=0 pl=0 clouds=0 body=0 flush=0) blend=1 src=5 dst=6 op=1 zw=0
  zen=1 zf=4 atest=1 aref=100 tf=2E32371D s0(cop=4 ... ) fvf=0x142 stride=24
  diffA=[36..255] n=40                      (13:16:03.089 and every ~2 s)
```
Authored state (5/6 SRCALPHA/INVSRCALPHA), `cloudmasked`, alpha-tested at 100.
`[SfFlushAddSum] cls=cloudalpha forced=0 already=244..340 fail=0 lastCaller=00715EFB`
→ never forced. Correct by contract (spriteFlushShield.cpp:1010-1024).

**cloud — caller 0x71422A (CClouds::Render additive site)**

```
[SfFlushAdd] n=1/8 site=flush70CF20 caller=0071422A win(pl=0 corona=0 clouds=1 body=0)
  pre(b=1 src=7 dst=2 op=1 zw=0 ok=1) post(b=1 src=2 dst=2 op=1 zw=0 ok=1) ok=1
```
`[SfFlushAddSum] cls=cloud forced=204..337 already=0 fail=0 lastCaller=0071422A`
→ the ONE/ONE force is live every window (authored pair is DESTALPHA/ONE,
promoted to ONE/ONE). Receiver class, not the dot source (large quads,
`maxWin=cloud`, 400–572 quads/window at 0x71422A vs 23–40 k unmapped).

**deferred (unmapped quiet-window) — the guard is now working**

```
[SfFlushAddSum] cls=deferred forced=0 already=228..617 fail=0 lastCaller=00000000
```
First 5 s of the run still forced (97 then 480), then 0 forever. The narrow
shape gate at spriteFlushShield.cpp:1096-1103 is in the shipped binary.
No `[SfFlushAdd]` line remains that forces an unmapped batch.

**flush701FE9 — 0x701FE9 sprite-buffer draw site (writer 0x701780)**

```
[SpriteQuad] tag=flush701FE9 count=43920..61020 maxSize=75px s0Bound=1
  texSize=2048x2048 col=(255,255,255,0) flushes=244..339 batchMax=720
  win(quads c=0 o=61020 p=0 q=0) maxWin=corona fvf=0x144 s0fmt=22
  callers(unmapped=61020/339)
```
43 k–61 k quads per 5 s, every one unattributed, ≤75 px, sampled vertex colour
`(255,255,255,0)` (alpha 0), source atlas 2048x2048. This site emits **no**
`[FlushDraw]` line and never enters `spriteFlushAdditiveReassert`
(spriteFlushShield.cpp:1046 "The 0x701FE9 HUD/PostFx draw site NEVER calls this
function"). Nothing in the receipts enforces its blend block.

## 3. State desync that turns those quads into colored dots

```
[SfConsensus] leak state=blend why=deferred-additive-hold mask=7 rw=1 drv=1 dev=0   (106x)
[SfConsensus] leak state=src   why=deferred-additive-hold mask=7 rw=2 drv=2 dev=5   (167x)
[SfConsensus] leak state=dst   why=deferred-additive-hold mask=7 rw=2 drv=2 dev=6   (167x)
[SfConsensus] leak state=blend why=deferred-additive-hold mask=7 rw=1 drv=0 dev=0   (22x)
```
Both cache legs (rw/drv) say **ONE/ONE + blend on**; the device really holds
**ALPHABLENDENABLE=0** (and 5/6 for the factors). The hold is taken in
`spriteConsensusHoldAdditive()` — `state == D3DRS_ALPHABLENDENABLE → return
target == 0u` — so the blend-off device leg is deliberately *not* healed
while a batch is pending (`0xC6A158 > 0`) or `g_coronaBodyDone`.

Consequence for the next consumer: RW's `RwRenderStateSet` is change-gated on
its own cache. A sprite producer that sets `ALPHABLENDENABLE=TRUE` (already
cached as TRUE) or `SRC/DEST=SRCALPHA/INVSRCALPHA` never re-issues the state,
so the draw lands with blend off (opaque texel RGB, alpha-test only) or with
ONE/ONE on alpha-0 vertex colours. That is exactly the "colored sparkle dot"
look: small unsaturated-alpha sprites, opaque.

Corroborating `[FlushDraw]` rows with the device unblended (9 in the log):

```
[FlushDraw] prim=3 nv=596 ni=894 batch=149 shield=1 caller=00000000
  win(corona=0 pl=0 clouds=0 body=0 flush=0) blend=0 src=5 dst=6 op=1 zw=0
  zen=1 zf=4 atest=0 aref=1 tf=ECFFFFFF s0(cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0)
  fvf=0x142 stride=24 diffA=[196..255] n=596            (13:12:02.113)
```
Also `diffA=[196..255]` (unblended, alpha-free ramp) at 13:12:54, 13:13:30,
13:13:53, 13:14:17, 13:14:53, 13:15:03 — the unmapped quiet-window family is
drawn with the device blend disabled.

## 4. Owner map

| Reached from | file:line | what it does |
|---|---|---|
| hold predicate | `src/render/spriteflush_consensus.cpp:31-48` | `spriteConsensusHoldAdditive`: returns true for blend-off device leg when a batch is pending |
| hold skip (caches agree) | `src/render/spriteflush_consensus.cpp:180-184` | logs `deferred-additive-hold`, keeps caches additive, no heal |
| hold skip (dev==drv or dev==rw) | `src/render/spriteflush_consensus.cpp:213-217` | same |
| additive force | `src/render/spriteFlushShield.cpp:1107-1113` | ONE/ONE via `pipeDeviceStateSet` |
| shape gate | `src/render/spriteFlushShield.cpp:1075-1103` | refuses only blend-off / non-5-6 shapes |
| 0x701FE9 receipt | `src/render/spriteFlushShield.cpp:1341-1360` | quad receipt only, no FlushDraw, no blend repair |

## 5. Proposed fix (docs only, not applied)

1. `src/render/spriteflush_consensus.cpp:43-44` — never hold the blend leg:
   `if(state == D3DRS_ALPHABLENDENABLE) return false;`
   (the file's own comment says "blend OFF is never the sprite contract").
   That alone removes 128 of the 440 leak lines and re-heals the cache to 0, so
   the next producer's `ALPHABLENDENABLE=TRUE` actually re-issues on the device.
2. `src/render/spriteflush_consensus.cpp:33-41` — bound the hold to the one
   pending batch: clear it when `0xC6A158` reaches 0 (currently the hold
   re-fires 167x for the same src/dst pair). A one-shot flag keyed on the
   batch count turns the hold into "keep additive across this flush only".
3. `src/render/spriteFlushShield.cpp:1341-1360` — add the `[FlushDraw]`
   snapshot to `PostFxFlush_701FE9_hook` (it is the only 40 k+/5 s quad family
   and is currently invisible) and, when the device blend is ONE/ONE or off
   while the batch vertex alpha < 255, re-assert `SP_Faded`
   (blend on, SRCALPHA/INVSRCALPHA, ZWRITE off) before the draw.
4. Keep the existing cloud force (0x71422A) and the cloudalpha SP_Faded path;
   do not widen them — `[SfFlushAddSum]` shows `fail=0` for both.

## 6. Verification after the fix

- `[SfConsensus] ... state=blend ... dev=0` count → 0.
- `[SfFlushAddSum] cls=deferred forced=0 already=… fail=0` unchanged.
- `[SfFlushAddSum] cls=cloud forced>0` and `cls=cloudalpha already>0` unchanged.
- Screenshot: no dot field on peds/car/ground, no square cloud outlines.

## 7. Limits

- Receipts are first-N / 5 s bounded; 0x701FE9 has no `[FlushDraw]` line, so its
  device blend is inferred from `[SfConsensus]` + the `[FlushDraw]` blend=0
  rows, not read directly.
- No screenshot in this lane; the dot-sized match is by quad geometry
  (`maxSize=75px`, `col=(255,255,255,0)`).
