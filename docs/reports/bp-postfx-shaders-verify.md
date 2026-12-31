# BP postfx shader edits — verification report (Mini-Team B, lane: quiet-window)

**Date:** 2026-12-26 02:38 UTC
**Scope:** verify-only (no shader edits required; both files left unchanged)
**Sources under review** (left uncommitted by the cancelled BP lane):
- `shaders/ps/ColorFilter_CrossMix.hlsl` (modified, 9,095 B)
- `shaders/ps/DOFChain.hlsl` (untracked, 5,814 B)

## Verdict

**Both edits are coherent and safe. No fixes applied.** All guards are identity at
legal values, both shaders compile under SM3.0/ps_3_0, register layouts match the
CPU upload sites exactly, and at the live INI (`dofEnable=0`, vig `.16/.72/1.25`)
**neither edit can produce any visual change** — see "Runtime reachability" below.

## 1. ColorFilter_CrossMix.hlsl — BP vignette gradient

### Register contract (shader header vs code)
| Reg | Declared | Read as | Status |
|-----|----------|---------|--------|
| c0 | (primary, secondary, mix, 0) | filterParams | OK |
| c1/c2 | rgb1 / rgb2 | color1/color2 | OK |
| c3 | (desat, gamma, vigInten, vigRadius) | ivParams1 | OK |
| c4 | (vigContrast, bloom, exposure, 0) | ivParams2 | OK |

### BP vignette gradient math (FilterGTAIV, lines 141-180)
- `sharp = saturate(contrast/2.5)` → `sharpParam = sharp*0.5+0.5` → `g = pow(sharpParam, 2.0)`
  — matches the BP `pow(sharp*0.5+0.5, KF_VIGNETTE_GRADIENT_POWER)` shape.
- **`*500` is deliberately re-based to UV space**, not ported literally: BP's
  mul/add (`g*500+1`, `-(g*500)`) operates in projected space; here
  `bpGradientMul = (1/bpEdgeWidth) * lerp(0.85, 1.25, g)` and
  `bpGradientAdd = -(edgeStart * bpGradientMul)` preserve the mul/add structure
  while normalizing over `vigNormDist = dist/radius ∈ [0,1]`. A literal 500 in UV
  space would saturate the mask instantly (degenerate flat vignette). Coherent.
- **Inner/outer RGB × contrast**: `bpInnerRGB = 1*contrastScale`,
  `bpOuterRGB = 0*contrastScale` with `contrastScale = (1,1,1)` neutral defaults
  (line 175-177). Contrast is applied via `pow(mask, vignetteContrast)` instead —
  equivalent shaping for neutral colours, no division/overflow path. OK.
- **Legacy mask preserved exactly**: new `1 - smoothstep(radius-0.3, radius, d)`
  ≡ old `smoothstep(radius, radius-0.3, d)` for all d (both give 1 below
  radius-0.3, 0 at/above radius). Default-look stability confirmed analytically.
- Live blend: `lerp(legacy, BP, saturate(bpSharpness)*0.30)` with
  contrast=1.25 → `bpSharpness=0.5` → **15% BP / 85% legacy**, then
  `pow(mask, 1.25)`, then `lerp(1, grad, 0.16)`. Bounded, subtle corner shaping —
  intentional, not a regression.

### Guards added by the edit (all identity for legal values)
| Guard | Live value | Identity? |
|---|---|---|
| `max(exposure, 0.0)` | 1.04 | yes |
| `max(denom, 1e-7)` (filmic rcp) | denom ≥ D·F = 0.06 for x≥0 | yes |
| `saturate(desat)` | 0.02 | yes |
| `max(gamma, 1e-3)` | 0.78 | yes |
| `max(vignetteRadius, 0.05)` | 0.72 | yes |
| `pow(max(mask,1e-6), max(contrast,0))` | 1.25 | yes (old `pow(0,·)` also 0) |
| `saturate(mixFactor)` | — | identity for [0,1] |

NaN/zero audit: `length(uv-0.5)` ≥ 0; all divisions guarded
(`vigRadius≥0.05`, `bpEdgeWidth≥1e-4`, `denom≥1e-7`, `gamma≥1e-3`);
every `pow` base ≥ 0 with guarded exponent. No Inf/NaN path at any config value
the CPU-side `IVClampF`/INI clamps can deliver — and none at unclamped ones either.

### ⚠ Premise correction (flag for orchestrator)
The task stated *"ColorFilter_CrossMix is bound for IVGrade (postfx_ivgrade_draw.cpp
uploads c1/c2)"*. **This is not the case in the current tree:**
- `postfx_ivgrade_draw.cpp:426` binds `g_ivGradePSBytes` (embedded
  IVGrade.hlsl bytecode, contract c0={exposure,desat,gamma}, c1={vig…},
  c2={1/w,1/h}) — a *different* shader with a *different* register layout.
- `ColorFilter_CrossMix` is loaded (`pipeline_shaders.cpp:479 ownPS`) but has
  **no draw consumer anywhere** — no `SetPixelShader`/`overrideIm2dPixelShader`/
  `guardedIm2DRender` site references it (matches
  `docs/reports/perf-02h14-audit.md`: "dead handles: ColorFilter_CrossMix").
- `FilterGTAIV` (filterIndex 6) is therefore unreachable; `cfPassGTAIV` in
  `postfx_colourfilter_dispatch.cpp:74` is an unconditional bypass.

**Latent hazard (documented, not fixable in scope):** if CrossMix were ever bound
through `ColourFilter_Generic` (uploads only c0/c1 = rgb1/rgb2), its c2-c4 would
be stale device constants → `gamma` could read 0 → guarded to 1e-3 → `pow(x,1000)`
→ black frame. The in-shader `max(gamma,1e-3)` / `max(exposure,0)` guards added by
this edit are exactly what make that failure mode non-whiteout — they are defence
in depth, not dead weight.

## 2. DOFChain.hlsl — BP 4-plane DOF

### CoC focal semantics vs task spec (lines 60-64)
```
near = saturate((A.y - depth) * B.y)   ✓ exact
far  = saturate((depth - A.z) * B.z)   ✓ exact
coc  = saturate(max(near, far) * B.x)  ✓ (spec t = max(near,far)*B.x, clamped)
```
CPU side (`postfx_fx_passes.cpp:660-674`): `c0 = {nearBlur, focalNear, focalFar,
farBlur}` projected via `projectFocal` with monotonic ordering enforced, then
`invNearRange = 1/(A1-A0)` (0 when degenerate), `invFarRange = 1/(A3-A2)`,
`B = {1.0, invNear, invFar, 0}`. Inner planes drive the blend, outer planes shape
the inverse slopes — matches the BP 4-plane model and the shader header contract
exactly. **No register mismatch.**

### Per-pass bind contracts (all verified against `postfx_fx_passes.cpp`)
| Pass | Shader reads | CPU uploads | Match |
|---|---|---|---|
| CoC | s0 scene, s1 depth, c0=A, c1=B | `FxPassToRT(FB raster, …, g_ssaoDepthTex)`, c0/c1 | ✓ |
| Bokeh | s0=CoC, c0=(radius,1/hw,1/hh,0), c3=feather | c0 `bokP`, c3 `bokFeather={1,…}`, src0=CoC tex | ✓ |
| Tent | s0=bokeh, c0=(1/hw,1/hh,0,0) | c0 `tentP`, src0=bokeh tex | ✓ |
| Combine | s0 scene, s1 tent, s2 CoC, c0=(maxBlur,…) | `FxFramePass(combine, tent, coc)` → s1/s2 raw binds | ✓ |

`c3` is read only by `main_bokeh`; uploaded immediately before the bokeh draw
(`postfx_fx_passes.cpp:688-689`). Tent/Combine never touch c1/c3 — no stale-constant
exposure.

### Guards
- `saturate(depth)` on raw INTZ; `if(!(coc>=0.0)) coc=0` NaN fallback (SM3.0 NaN
  propagates as black otherwise); `max(B.x,0)` on amount; CPU pre-clamps all four
  dof* config values and zeroes degenerate inverse ranges.
- `max(wsum, 1e-5)` in bokeh; `max(params0.xy, 1e-7)` in tent; `saturate(maxBlur)`
  in combine. No unguarded division anywhere.

### Runtime reachability at live INI
`DrawDOF` returns at `postfx_fx_passes.cpp:586` (`!config->dofEnable` → live
`dofEnable=0`) **before** any RT, constant or draw work. Zero visual change, zero
cost. Same for CrossMix (no consumer). The edits are compile-validated only.

## Performance note (taps/loops)

| Shader entry | Taps/loop | Resolution | Live cost |
|---|---|---|---|
| `main_coc` | 2 tex2D (scene+depth) | half-res | 0 (DOF off) |
| `main_bokeh` | **17 tex2D** — 1 + `[loop] BOKEH_TAPS 16` golden-angle disk | half-res | 0 (DOF off) |
| `main_tent` | 9 tex2D (3×3 [1 2 1] separable-equivalent) | half-res | 0 (DOF off) |
| `main_combine` | 3 tex2D | full-res | 0 (DOF off) |
| CrossMix `main` | 1 tex2D, no loops; ~4 `pow` + `length` + `smoothstep` | full-res | 0 (no consumer) |

If DOF were enabled: ≈ 28 half-res + 3 full-res reads ≈ **10 full-res-equivalent
taps/frame** — modest for SM3.0; the 16-tap `[loop]` is the dominant term (the
known trade-off documented in `docs/reports/atom-07-postfx.md:276`).

## Validation

```
python tools/fast_build.py --check-shaders
→ 113 passed, 0 failed (3.00s) — includes
  ColorFilter_CrossMix.hlsl, DOFChain.hlsl [main_coc|main_bokeh|main_tent|main_combine]
```
`fast_build --fastest` **not** run, per instruction.

## Obvious issues surfaced (out of write scope, not fixed)

1. **Stale contract comment** `src/render/postfx_newfx.cpp:162-165`: documents
   `DOF_CoC c0={focusDistance, focusRange, maxBlur,0}, c1={nearPlane, farPlane,
   1/halfW,1/halfH}` — the *old* window-model layout. Actual uploads are the BP
   4-plane `{A0..A3}` / `{amount, invNear, invFar, 0}`. The shader header
   (`DOFChain.hlsl:8-27`) is correct; the newfx comment contradicts it and should
   be updated by the owning lane.
2. **Orchestrator premise**: CrossMix is *not* bound for IVGrade (§1 above).

## Change log

- `shaders/ps/ColorFilter_CrossMix.hlsl` — **unchanged** (verified coherent)
- `shaders/ps/DOFChain.hlsl` — **unchanged** (verified coherent)
- `docs/reports/bp-postfx-shaders-verify.md` — this report (created)

Fix type: verify+shading | Duration: 2026-12-26 02:28–02:38 UTC | Files: shaders/ps/ColorFilter_CrossMix.hlsl, shaders/ps/DOFChain.hlsl, docs/reports/bp-postfx-shaders-verify.md
