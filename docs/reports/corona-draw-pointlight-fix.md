# Corona / point-light draw depth hardening (2026-12-25)

## Scope
- `src/render/corona_draw.cpp` (fix)
- `src/core/main_lights.cpp`, `src/core/main_misc.cpp` (inspected; no change needed)
- Out of scope (not edited): `src/render/coronaShield.cpp` captures `s_poolInheritedZf` at CPointLights body entry.

## Symptom / log
User report: flashing lights / 2D corona-light planes showing through buildings.
Log (19:52-19:54): `[PtLightBody] additive block applied ... blend=1 src=5 dst=6 op=1 zw=1 zen=1 zf=4 ...`; `[PtLightWin] enter corona=1 pl=1 body=1 flush=0 depth=1`; `[CoronaFlush] ... tex=cloud1 ... quads=0 blend=1 src=2 dst=2 op=1 zw=0 zen=1 zf=4 ... body=1`; `[PtLightDiag] CPointLights_body n=0 coneBranch=0 glowBranch=0`.

## Defects fixed (provable)

1. **Cone/pool "inherit-vanilla" ZFUNC could inherit a non-occluding compare (`ALWAYS`/`NEVER`/out-of-range) and draw through geometry.**
   - `coronaPoolDepthPolicy()` (cone site 0x700817, `pinLessEqual=false`) applied `s_poolInheritedZf` verbatim. If the captured/inherited compare was `D3DCMP_ALWAYS` (or `NEVER`/0), the cone/pool sprite rasterised with depth test effectively disabled / wrong, making 2D light planes visible through buildings.
   - Fix: sanitize inherited compare in `coronaPoolDepthPolicy()`; fall back to `D3DCMP_LESSEQUAL` when compare is `ALWAYS`/`NEVER`/out-of-range. Real depth-testing compares (LESS/EQUAL/LESSEQUAL/GREATER/NOTEQUAL/GREATEREQUAL) are preserved.
   - Evidence: `src/render/corona_draw.cpp:coronaPoolDepthPolicy` now validates `wantZf` before `ZState_Force` / L2+L3 write.

2. **Cone depth read-back assert could false-fail and mismatch sanitized policy.**
   - `coronaAssertConeDepthAtDraw()` compared device ZFUNC to raw `s_poolInheritedZf`; with a bad inherited value this would report failure even after policy repaired state.
   - Fix: compare against the same sanitized expected ZFUNC (`inherited-sanitized`).
   - Evidence: `src/render/corona_draw.cpp:coronaAssertConeDepthAtDraw`.

3. **Per-draw depth-test force was gated by `coronaBlendShield` (comment said blend/ZWRITE only).**
   - `coronaDrawRawShield()` forced ZENABLE/ZFUNC only inside the `coronaBlendShield` block, so disabling blend shield also disabled depth occlusion repair for additive sprite draws.
   - Fix: keep blend/ZWRITE/BLENDOP under `coronaBlendShield`; move `coronaForceDepthTest(where)` outside that block (still window-gated, still respects `lf_win()` inside the force helper). Depth test is required for occlusion independent of blend repair.
   - Evidence: `src/render/corona_draw.cpp:coronaDrawRawShield`.

## Not changed / verified
- Glow-dot site 0x700B6B keeps strict `LESSEQUAL` policy (`pinLessEqual=true`).
- Cone site 0x700817 keeps inherit-vanilla policy, but sanitized against non-occluding compares.
- `coronaDrawRawShield` still gates on `coronaShieldWindowActive()` and preserves additive ONE/ONE + ZWRITE=0 + sprite-state/stage-0 repair; no SP_AdditiveGlow contract change.
- `coronaForceDepthTest` / `coronaReplay*` / `SpriteWindow` ownership remain unchanged (out of scope / no provable defect in-scope).

## Validation
- `python tools/fast_build.py --fastest` (clean compile result: 0 compiled, 96 up-to-date, 0 failed; MSBuild Release|Win32 incremental succeeded).
- Output ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` (3,205,120 bytes).
- `tasklist` check attempted from bash; Windows command quoting failed in shell, but build/deploy completed and produced the ASI.
