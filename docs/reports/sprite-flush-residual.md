# Sprite / corona flush residual — quiet-window leak analysis and fixes

Lane scope: `spriteFlushShield.cpp`, `spriteflush_consensus.cpp`,
`spriteflush_state.cpp`, `spriteflush_camera.cpp`, `spriteWindow.cpp`,
`coronaShield.cpp`, `corona_draw.cpp`, `corona_window.cpp`, `corona_state.cpp`.
Log read only: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (23:25 run and the
live 23:47-23:51 session).

## 1. Verdict on the residual `FlushDraw blend=0/zen=0` rows

**They are pre-repair snapshots, not un-repaired draws.** In the 0x70CF20 hook
(`src/render/spriteFlushShield.cpp`, `SpriteFlushIndexedDraw_hook`) the order is:

1. `[FlushDraw]` / `[FlushDraw3L]` probe (reads raw device + L1/L2)
2. `spriteQuadFlushReceipt` (reads)
3. `spriteFlushReapplyConsensus` (5 shared states + stage-0 combine repair)
4. `spriteFlushEntryDepthContract` (corona / point-light window only)
5. `SpriteFlushShield_Capture`
6. `spriteFlushAdditiveReassert` (additive / SP_Faded + depth force)
7. `orig(...)` draw
8. `SpriteFlushShield_Close` (replay)

So every `[FlushDraw] ... blend=0 ... zen=0 zf=8` line is the arriving leaked
state before steps 3/6. The draw-time proof is the post-force read-back of
`[SfFlushCorona]` / `[SfFlushAdd]` and the 5 s tally:

```
23:47:18.726 [SpriteQuad] tag=flush70CF20 count=4 maxSize=2px s0Bound=1 texSize=128x128 col=(2,0,0,255)
             ... win(quads q=4) maxWin=quiet callers(unmapped=4/1)
23:47:18.726 [SfStage0] why=bound-texture-ignored pre(cop=3 ... aop=3) post(cop=4 ... aop=4) ok=1
23:47:18.726 [SfFlushCorona] n=1/8 site=flush70CF20 caller=00000000 atlasSlot=0 action=forced
             pre(b=0 src=5 dst=6 op=1 zw=0 zen=0 zf=8 ok=1)
             post(b=1 src=2 dst=2 op=1 zw=0 zen=1 zf=4 ok=1)
23:47:18.726 [SfFlushAdd] n=1/8 site=flush70CF20 caller=00000000 win(pl=0 corona=0 clouds=0 body=0)
             pre(b=0 src=5 dst=6 op=1 zw=0 zen=0 zf=8) post(b=1 src=2 dst=2 ... zen=1 zf=4) ok=1
...
23:47:23.728 [SfFlushAddSum] cls=deferred forced=279 already=0 fail=0 lastCaller=00000000
23:47:28.171 [SfFlushAddSum] cls=cloud forced=212 already=0 fail=0 lastCaller=0071422A
23:47:28.190 [SfFlushAddSum] cls=cloudalpha forced=0 already=213 fail=0 lastCaller=00715EFB
23:51:23.843 [SfFlushAddSum] cls=deferred forced=112 already=0 fail=0 lastCaller=00000000
```

`fail=0` across the session -> no sampled pre-read failure and no post-read-back
mismatch. Cloud `0x71422A` (additive + depth canonical), cloudalpha `0x715EFB`
(`already`, SP_Faded kept), and quiet SALodLights coronas (`cls=deferred
forced`, atlasSlot=0) all land on the canonical draw state.

`0x701FE9` `[FlushDraw] site=flush701FE9` rows are the HeatHazeFX TempBuffer
family: 720 verts / 2048x2048 / stage-0 canonical `cop=4`. Two shapes appear:
`blend=1 src=5 dst=6 zen=0 zf=8 diffA=[80]` (authored screen-space overlay;
`zw=0`), and `blend=1 src=2 dst=1 zw=1 zen=1 zf=4 diffA=[57..70]` (ONE/ZERO
replace with blend enabled). The second shape is NOT covered by
`postFx701FE9FadedRepair` (which repairs blend-off and ONE/ONE only) — see
residual risk §4.

## 2. Real defect found: Close replayed the dead-depth pair the force cured

**Provable leak.** The quiet corona-atlas flushes arrive with
`zen=0 zf=8` (SALodLights / leaked screen-space state). `spriteFlushAdditiveReassert`
forces `zen=1 zf=4` for the draw (post read-back proves it), but
`SpriteFlushShield_Capture` runs BEFORE the force and captures the leaked
`zen=0 zf=8`; `spriteFlushShieldReplay` restored capture verbatim. Net effect:
every repaired quiet flush drew correctly and then immediately re-installed
`zen=0 zf=8` on the device for the next consumer (the recurring
`[CloudShield] ZFUNC guard: captured dev zfunc=8 zen=0` and `[ZState] force
why=ped_entry zen=1 zfunc=4 (was 0/8)` after a 0x701FE9 row).

Consensus even reinforced it first: `[FlushDraw3L] ... zen(rw=1 drv=1 dev=0)`
-> device-authority consensus healed rw/drv to 0 before Capture.

### Fix (in scope)
- `src/render/spriteflush_state.cpp`: new POD flag `s_spriteFlushDepthHealed`
  (+ `SpriteFlushShield_NoteDepthHealed()`), reset at outermost Capture, on
  the no-device replay path, on normal replay end, on replay `__except`, and in
  `SpriteFlushShield_ReleaseLeakedCapture` (frame-boundary leak net).
- `src/render/spriteFlushShield.cpp` `spriteFlushAdditiveReassert`: after the
  depth force, when `!cloudWin` (CClouds sky-authored ZTEST=off still replays
  verbatim) and the pre-read differed from canonical `TRUE/LESSEQUAL`, call
  `SpriteFlushShield_NoteDepthHealed()`.
- `spriteflush_state.cpp` `spriteFlushShieldReplay`: when the flag is set and
  the captured leg is the dead-depth pair (`zenable==FALSE` or
  `zfunc==ALWAYS|NEVER`, or the same on drv/rw cache legs), rewrite the
  captured depth block to canonical `TRUE / LESSEQUAL` on all three legs. This
  is the same "captured REPLACE -> canonical normal-alpha" rewrite discipline
  already used for blend, applied to the depth family. Font/Im2D / 0x701FE9
  Z-off spans never take the force, so their capture replay is unchanged.

## 3. Caller-mapping defect (SALodLights attribution)

`[SfFlushCorona]` logged `caller=00000000` and `[SpriteQuad]` counts the quiet
producer as `unmapped=7380/171`. Root cause is by design: SALodLights.asi
resolves 0x70CF20 and flushes from its own module (base `0x10000000`, outside
the exe scanner range). However `spriteFlushScanCaller` skipped the immediate
caller return and walked up to 64 stack dwords, so it could attribute a stale
exe value (`6FB482`/`529350` mid-instruction stack noise, as documented in
`sparkle-dots-residual-fix.md`).

### Fix
- `spriteFlushScanCaller`: 0x70CF20 is a 5-arg cdecl callee with no prologue,
  so the immediate caller return sits at `sp[6]` from the hook's return slot.
  If that value is outside exe `.text` (`0x401000..0x856000`) and non-zero,
  return 0 (unmapped external module) instead of walking deeper frames; the
  walk now starts at `sp[6]`.
- New SEH-guarded `spriteFlushLooksCall` accepts E8 rel32 plus FF /2 forms
  (`call r/m32`, `[reg+disp8]`, `[mem]/[reg+disp32]`), so direct exe callers
  are still attributed.

`[SfFlushCorona]` budget remains first-8-per-run; the 8 lines were consumed
at 23:47:18.726-18.825 by the first SALodLights burst, after which only
`[SfFlushAddSum] cls=deferred forced=... fail=0` proves the repair continues.
Budget unchanged (bounded receipts only); the tally is the steady-state proof.

## 4. Why `spriteFlushAdditiveReassert` can skip, and stage-0 dots

- `lf_win()` (legacyFaithful) — intentional W8 bypass.
- `!anyWin && !hasBatch` — unreachable from the current hook (the hook only
  calls it when `spriteBatch > 0`); empty flushes draw nothing (see 0x70CF20:
  both draw sites are guarded by `[0xC6A158] > 0`).
- `!anyWin && !preOk` — incomplete device read: no force (`prefail` receipt),
  never observed in the log (`fail=0`).
- `nonTarget == false` — already canonical (`already`, e.g. cloudalpha).
- cloudalpha (`0x715EFB`) keeps authored SP_Faded (never additive).
- quiet non-corona asset with blend=0: falls back to SP_Faded + canonical
  depth (not additive), so no opaque through-wall planes.

Stage-0 SELECTARG2 + blend off: yes, that pair can produce flat opaque texel
RGB / bright centre dots when blend is off or 5/6 on an X8 atlas. Observed at
23:47:18.726: `cop=3` + `blend=0` pre; `spriteFlushConsensusStage0` repairs
`cop=3 -> 4` (ok=1) before `spriteFlushAdditiveReassert` forces ONE/ONE +
`zen=1 zf=4`. The draw state is additive over a textured chain, so the dots are
not drawn. 0x701FE9 does not call consensus, but its sampled rows already had
`cop=4 ca1=2 ca2=0`.

## 5. Residual risk (not changed — not provable from this log alone)

- **0x701FE9 ONE/ZERO shape**: two rows (`23:48:50.621`, `23:51:14.889`) show
  `blend=1 src=2 dst=1 zw=1 zen=1 zf=4 diffA=[57..70]`. `postFx701FE9FadedRepair`
  repairs blend-off and ONE/ONE only; ONE/ZERO (blend-enabled REPLACE) still
  ignores sub-opaque vertex alpha. It may be an authored screen-copy state or a
  leak; needs an A/B run before widening the repair. Not modified.
- `0x701FE9` remains Z-off/ZF=ALWAYS by design; its capture replay restores
  the pre-state. With the depth-heal 0x70CF20 no longer re-installs the leak,
  but the postfx chain itself can still leave `zen=0 zf=8` between frames
  (out of this lane's file list).
- `spriteFlushCoronaAtlasSlot` matches only the L1 rw texture raster (raw-device
  bind fallback would require mapping `IDirect3DTexture9*` to RwRaster).

## 6. Hardening / leak / fault-cleanup pass

- New flag reset on every Close path (normal, no-device, `__except`,
  frame-boundary leak release); no state survives a faulted replay.
- `coronaShield.cpp` `coronaReplayPointLightSnapshot`: excluded
  `ZFUNC=NEVER` from the 3D depth replay (same rule as
  `coronaRestoreDepthExit`, which already excludes ALWAYS and NEVER); NEVER now
  falls into the canonical `ZState_ForceDepthTest` path.
- Existing refcount hygiene re-audited: `spriteQuadStage0`,
  `spriteFlushAddSampleReceipt` `GetTexture` AddRefs are hoisted out of SEH and
  released on all paths; `GetStreamSource`/`GetIndices` capture refs are
  released by `spriteFlushReleaseGeometry` in replay and its `__except`; the
  frame-boundary leak net calls `SpriteFlushShield_ReleaseLeakedCapture`.
- No heap allocation added (POD statics only); SEH fences preserved; no COM
  refcount changes; legacyFaithful gates kept.

## 7. Preserved invariants

SP_Faded cloudalpha (`0x715EFB`), additive cloud (`0x71422A`), quiet
corona-atlas additive + canonical depth, deferred quiet SP_Faded fallback,
consensus device-authority + one-batch `deferred-additive-hold` (including
blend-not-held), stage-0 bound-texture-ignored consensus, window-close
canonical resync, camera nets, per-draw shields, byte-verified hook install.

## 8. Validation

Command (tasklist gta_sa checked before each attempt; none running):

`python tools/fast_build.py --fastest`

- Attempt 1 (~23:55 UTC): **exit 1** — `LINK : fatal error LNK1104: cannot open
  file 'E:\games\gtasa_skygfx_plus\skygfx.dll'` (concurrent sibling build /
  link lock; our three scoped objs compiled clean first).
- Attempt 2 (~23:56 UTC): exit 0, objs rebuilt 23:56:07-24,
  `E:\games\gtasa_skygfx_plus\skygfx.asi` 2,743,808 bytes (superseded by
  concurrent sibling link).
- Attempt 3 (~23:57 UTC): exit 0, output 2,760,192 bytes (sibling relinked at
  23:57:38 to 2,760,704).
- Attempt 4 (23:58 UTC): **exit 0** — shaders 0 compiled / 96 up-to-date /
  0 failed; MSBuild incremental Release|Win32 3.34 s; deploy already deployed;
  `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,760,704 bytes**, mtime
  **2026-12-25 23:58:18 UTC**; no compile/link errors from this lane.

Skips: no shader recompiles; no runtime/game validation performed (quiet
window — gta_sa not running; log read only).

Fix type: effects | Duration: 2026-12-25 23:47-23:58 UTC | Files: src/render/spriteFlushShield.cpp, src/render/spriteflush_state.cpp, src/render/coronaShield.cpp, docs/reports/sprite-flush-residual.md
