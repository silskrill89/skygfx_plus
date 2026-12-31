# Corona window depth/ztest fix (2026-12-25)

## Symptom (from log)
- `[CoronaShield] additive drift (forced), was src=5 dst=6 blend=1 op=1 zw=0 atest=1 ztest=0->1` (entry logged ztest as forced but did not enforce it).
- `[CoronaDepthExit] CCoronas_exit dev zen=1 zf=4 expect zen=1 zf=4 capture zen=0 zf=8 replayed=0 OK` (capture was screen-space ZENABLE=0/ZFUNC=ALWAYS; replay correctly skipped; canonical contract ended OK).
- `[ZState] zwrite why=CoronaWindow_Close on=0 (was 1)` (close replayed captured pre-window zwrite=0 by design).
- Result: corona/point-light 2D quads could show through buildings when depth test was disabled during the body/draw window.

## Findings (provable)
1. `src/render/corona_window.cpp` CCoronas entry hook: when blend drift was detected it forced blend/ZWRITE and logged `ztest=0->1`, but never enforced ZENABLE/ZFUNC. When blend was already additive but ztest drifted, it only logged ("log-only assert"). This left screen-space depth state (zen=0, zf=ALWAYS) active into the corona body.
2. `src/render/coronaShield.cpp` CPointLights body hook: snapshot/pin block was gated on `coronaBlendShield && !lf_win()`. That coupled depth-contract enforcement to blend shielding; with `coronaBlendShield==0` the code skipped depth capture/enforce/replay, allowing ZTEST-off leaks through buildings. Comment claimed blend-only gating.
3. Exit/close depth capture semantics were already correct: screen-space capture (zen=0 or zf=ALWAYS/NEVER) is not replayed; canonical ZTEST=1/ZFUNC=LESSEQUAL is enforced. `replayed=0 OK` is expected for that capture class.

## Fix (scope-only)
- `corona_window.cpp`: on CCoronas entry, enforce `coronaForceDepthTest()` when `coronaZtest` target is ON (PC vanilla) in both cases: broken blend drift and depth-only drift. Keeps PS2 mode (`coronaZtest==0`) and `legacyFaithful` behavior (helper returns early under legacyFaithful). Log now reports `enforced=1/0` and repairs depth-only drift.
- `coronaShield.cpp`: split point-light body gate. Capture+bodyOwned now run when `d3d9device && !lf_win()`; blend/ZWRITE/BLENDOP pin runs only when `doBlend` (`coronaBlendShield` on); `coronaForceDepthTest("CPointLights_body")` always runs (not under legacyFaithful). Preserves additive ONE/ONE, ZWRITE-off for additive, and legacyFaithful skip.
- `corona_state.cpp`: no code change needed; existing `coronaForceDepthTest`/`spriteEnforceDepthContract` already enforce canonical ZENABLE/ZFUNC with 3-layer write/read-back.

## Not changed / out of scope
- `corona_draw.cpp` per-draw shield still gates depth force behind `coronaBlendShield` (same coupling pattern) but is outside write scope; entry/body fixes reduce exposure.
- `spriteFlushShield.cpp` additive drift/flush handling not modified (out of scope); build currently blocked there by unrelated compile error.

## Validation
- `python tools/fast_build.py --fastest` (2026-12-25T20:03:17Z): shaders 0 compiled/96 up-to-date; MSBuild FAILED on out-of-scope `src/render/spriteFlushShield.cpp(1256,4)` `spriteFlushCoronaAtlasReceipt` arg-count mismatch (not caused by this patch). No new ASI produced.
- Existing deployed ASI (pre-fix): `E:\games\gtasa_skygfx_plus\skygfx.asi` 3,203,584 bytes (Dec 25 19:55).

## Runtime confirmation needed
- After out-of-scope build blocker is fixed, confirm log shows `[CoronaZ] ztest drift repaired ...` or `[CoronaShield] ... enforced=1` and no coronas/point-light quads visible through buildings.
