# Sprite Flush Depth Fix (corona-atlas quiet-window)

## Symptom
- Flashing 2D corona planes showing through buildings.
- Log: `[SfFlushCorona] ... pre(b=0 src=5 dst=6 op=1 zw=0 ok=1) post(b=1 src=2 dst=2 op=1 zw=0 ok=1)` every ~14ms (quiet/deferred corona-atlas batch, caller=00000000, atlasSlot=0, action=forced).
- `[CoronaDepthExit] ... capture zen=0 zf=8 replayed=0` confirms leaked screen-space depth pair (zen=0, zf=ALWAYS/8) was captured but not replayed by corona exit.

## Root cause
- `spriteFlushAdditiveReassert()` (spriteFlushShield.cpp) forced blend/src/dst/op/zwrite only. It did NOT force ZENABLE/ZFUNC.
- Quiet-window deferred corona-atlas batches bypass entry depth contract (`spriteFlushEntryDepthContract()` is a no-op outside corona/point-light windows), so leaked `zen=0 zf=ALWAYS` survived into the draw.
- Result: additive glow forced correctly but depth test off -> corona quads rendered through buildings.
- "Already" decision also ignored depth, so a blend-correct but depth-broken state could be skipped.
- Capture/close replayed depth verbatim (spriteflush_state.cpp). Close replay of captured zen=0/zf=8 restores broken depth after each flush, making the next flush see broken depth again (deterministic per-flush toggle; draw was the visible failure). Fix makes force always re-assert depth when non-target.

## Fix (scoped)
- `src/render/spriteFlushShield.cpp`
  - `spriteFlushAdditiveReassert`: added canonical depth target `zen=1 zf=D3DCMP_LESSEQUAL(4)` for forced world-sprite batches (additive glow + quiet alpha SP_Faded preserved). Reads pre zen/zf; includes zen/zf in nonTarget/ok; forces via `pipeDeviceStateSet(D3DRS_ZENABLE/ZFUNC)` (all 3 layers, same chokepoint as `SpriteEnforceDepthContract`).
  - `spriteFlushCoronaAtlasReceipt`: added depth columns (`pre/post zen,zf`, want shows `zen=1 zf=4`). Bounded (8 lines/run).
  - `spriteFlushAddReceipt`: added depth columns (`zen,zf` in pre/post/want/ok). Bounded per class.
- `src/render/spriteflush_consensus.cpp`: audited; no code change needed (consensus already handles zen/zf/ZENABLE 3-layer reapply; it cannot undo a coherent 3-layer force, only resolves disagreement).
- `src/render/spriteflush_state.cpp`: audited; no code change needed. Close replay remains verbatim by design (safe for 2D/post-fx 0x701FE9); the per-flush toggle is neutralized because reassert now treats depth mismatch as nonTarget and re-forces before draw.

## Safety / invariants preserved
- 0x715EFB SP_Faded quiet-alpha path preserved (shape gate unchanged; depth enforcement applies as world-sprite depth-test, no blend change).
- 0x71422A / cloud additive / deferred force preserved.
- Corona-atlas shape gate preserved (only coronaAtlas bypasses blend-off shape gate).
- device-authority consensus/hold untouched.
- legacyFaithful: no capture/replay/force under `lf_win()` (existing gates unchanged).
- ZWRITE remains module-owned via `ZState_ForceZWrite`.

## Validation
- `python tools/fast_build.py --fastest`: shaders 0 compiled / 96 up-to-date / 0 failed. MSBuild compile failed on pre-existing unrelated `src/core/menu_native.cpp(1310,3): error C3861: 'NativeMenu_StepReceipt': identifier not found` (not in scope; no sprite-flush compile errors).
- Manual MSBuild `/m -clp:ErrorsOnly` showed no `error C*` compile diagnostics; link failed with garbled LNK1181 unrelated to touched files.
- ASI bytes: not produced this run (link blocked by pre-existing menu_native.cpp error). Existing deploy target `E:\games\gtasa_skygfx_plus\skygfx.asi` not updated by this run.

## Evidence to confirm on next run
- `[SfFlushCorona] ... pre(... zen=0 zf=8 ...) post(... zen=1 zf=4 ...) ok` (or action=already with zen=1 zf=4).
- No corona planes through buildings; no per-frame flashing from depth flip-flop.
