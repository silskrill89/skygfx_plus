# Leak / Backend Hardening Audit — PostFX Colour-Filter / IV-Grade / Final-Effects

Date: 2026-12-24T07:40:04Z
Lane: hardening/leak wave
Scope: `src/render/postfx_colourfilter_modern.cpp`,
`src/render/postfx_colourfilter_dispatch.cpp`,
`src/render/postfx_colourfilter_switch.cpp`,
`src/render/postfx_ivgrade.cpp`, `src/render/postfx_ivgrade_draw.cpp`,
`src/render/postfx_finaleffects.cpp`.

## Summary

Hardening-only changes. No behaviour change on valid in-range configs; all
existing receipts (`[WfStage]`, `[IVGrade*]`, `[PresetOwn]`, `[FxState]`) and
IV preset semantics preserved. `postfx.cpp` and files outside scope untouched.

## Findings and fixes

### 1. `postfx_colourfilter_modern.cpp`

| Finding | Fix |
|---|---|
| **s1 sampler restore skipped on partial `GetSamplerState` failure.** `s1SampSaved` required all four Gets to succeed before any restore ran, yet `SetSamplerState(CLAMP/LINEAR)` ran unconditionally — a single failed Get left stage 1 clamped for later consumers. | Restore is now gated on `s1SampTouched` (we wrote s1); out-params pre-seeded WRAP/LINEAR so a failed Get replays the canonical value, never the CLAMP override. |
| **Scissor not saved/disabled.** A leaked `D3DRS_SCISSORTESTENABLE`/rect clips the full-screen grading and tonemap quads (partial grade / stale remainder). | Raw scissor capture (pre-seeded), disable before pass, restore rect then enable at exit. |
| **NaN/inf timecycle and config floats reach shader constants.** `tcAmbientLuma`, shadow/fog/cloud/sun/street terms, `envMult`, `tonemapMinExposure`, `tonemapMaxExposure`, `tonemapBlackLift`, `tonemapKeyStrength`, curve lows/highs/mid could be NaN/inf (macros `max/min` do not reject NaN) and poison exposure/toe/curve or c5-c8. | Added local `cfFiniteOr()`; sanitized every input before its existing clamp rules and added a final finite/positive exposure guard. Finite in-range values unchanged. |

### 2. `postfx_colourfilter_dispatch.cpp`

| Finding | Fix |
|---|---|
| **GTAIV bypass raw-unbound stage 0 without syncing the rw cache.** `RwD3D9SetTexture(NULL,0)` left rw `applied[]` reporting the previous raster; the next cache-driven bind could be a value no-op sampling an unbound stage 0. | Commit `rwRENDERSTATETEXTURERASTER = NULL` + `_rwD3D9RenderStateFlushCache()` before the raw unbind. Bypass semantics unchanged. |

### 3. `postfx_colourfilter_switch.cpp`

| Finding | Fix |
|---|---|
| **Null `config` deref.** Function read `config->...` directly after `EnsureDeviceResetHook`; a missing config crashed the postfx hook. | Added early `if(!config)` guard (after reset-hook arm) with bounded `cf_nocfg` receipt. |

Reviewed, no change required: `UFB_BeginWindow`/`UFB_EndWindow` are paired on
both the bypass early return and the normal exit; all legacyFaithful gates
(F1-F19 postfx gates) are intact; `s_tonemapIdentityGrade` set/reset pair kept.

### 4. `postfx_ivgrade_draw.cpp`

| Finding | Fix |
|---|---|
| **COM pixel-shader leak / stale handle on device re-creation.** `s_ivGradePS` was never Released when the device object changed (old `IDirect3DPixelShader9` leaked, new device inherited stale handle); failure path also ignored a non-NULL handle on failure. | Track owning `s_ivGradePSDevice`; on device change `Release()` old handle and clear the failure latch; create into a local `IDirect3DPixelShader9*`, release it if `CreatePixelShader` fails or returns NULL. |
| **Transient failure latched permanently.** `EnsureIVGradePS` set `s_ivGradePSFailed = true` when `d3d9device` was still NULL, disabling IV grade for the process. | No device yet now returns NULL without latching; retry on a later frame. |
| **Stage-0 bind cache desync.** `RwRenderStateSet(TEXTURERASTER, s_ivGradeRas)` could be a value no-op if the cache still reported the same raster after a raw stage-0 clear. | NULL → `_rwD3D9RenderStateFlushCache()` → `s_ivGradeRas` bind doctrine (same as `cfModernBindStage0`); raw `dev->SetTexture(0,NULL)` in cleanup. |
| **Non-finite / unbounded IV slider constants.** `ivDesaturation`, `ivVignetteIntensity`, `ivVignetteContrast`, `ivBloomIntensity` were unguarded; `ivExposure`/`ivGamma` accepted `+inf` and absurd finite values. | Added `IVClampF()` mirroring `clampIvGradeParams` ranges (with finite fallbacks); preserved the existing `<=0.01` exposure / `<=0.05` gamma neutral fallbacks and the `ivVignetteRadius` clamp + `[IvVignette]` receipt. |
| **Scissor not saved/disabled.** Leaked scissor rect would clip the grade. | Raw scissor capture (pre-seeded), disable, restore rect then enable after ReStore/RawGeom restore. |
| **Stale blend block could darken/no-op the full-frame grade.** `ImmediateModeRenderStatesSet` leaves vertex-alpha blending on and does not reset BLENDOP/BLENDFACTOR. | Force replace (`ONE/ZERO`, `ALPHABLENDENABLE FALSE`) via rw cache + raw device; pre-pass block restored by existing `RestoreRawGeomStates`. |

Reviewed, preserved: camera End/Begin copy is already inside `__try/__finally`
with volatile latches; `guardedIm2DRender` contains faults and resets
`overrideIm2dPixelShader`; `s_ivGradeRas` is destroyed on size change and by
`ReleaseDefaultPoolResources` on device reset; `ivGradeMask`/`IVGradeEffectiveMask`
tonemap precedence and receipts untouched.

### 5. `postfx_finaleffects.cpp`

| Finding | Fix |
|---|---|
| **Null `config` derefs** in SMAA/FXAA/debug-menu/Forward+ gates. | Added `config &&` guards; stateBaseline check already guarded. |
| **YCbCr pass could draw with NULL `gradingPS` or NULL `pRasterFrontBuffer`.** NULL override falls through to Im2D fixed-function (zero vertex colour → black quad); NULL FB samples unbound stage 0. | Skip with bounded `ycbcr_skip` receipt when either is missing. |
| **YCbCr stage-0 cache desync.** Direct FB bind after `UpdateFrontBuffer()` (raw stage-0 clear site) could be a value no-op. | NULL → flush → FB bind doctrine before the draw. |
| **YCbCr scissor not saved/disabled.** | Raw capture (pre-seeded), disable, restore rect then enable after draw. |
| **NaN `m_cbScale`/etc. config floats** could poison the YCbCr matrix constants. | Added `feFiniteOr()` with canonical fallbacks for all six matrix coefficients. |

Reviewed, preserved: `UFB_BeginWindow`/`UFB_EndWindow` paired with no early
returns; YCbCr rw state snapshot (pre-seeded) is restored exactly as before;
all existing overlay/receipt call order unchanged.

### 6. `postfx_ivgrade.cpp`

Data-only TU (bytecode + state). No changes needed: `s_ivGradeRas` reset
release lives in `postfx.cpp` `ReleaseDefaultPoolResources`; PS lifetime is
owned by `EnsureIVGradePS` (now device-tracked/released in
`postfx_ivgrade_draw.cpp`).

## Other review notes (out of scope, not modified)

- `ReleaseDefaultPoolResources` (`postfx.cpp`) destroys `s_ivGradeRas` but
  does not drop `s_ivGradePS`. D3D9 shader objects survive Reset on the same
  device (per `FxResetShaderLatches` comment), and device re-creation now
  Releases the stale handle inside `EnsureIVGradePS`, so no per-Reset leak is
  left in the audited path.
- Immediate/tonemap shader constants (c0-c9) are uploaded per pass and not
  restored; all consumers re-upload their own constants before drawing.

## Validation

Command:
```bash
python tools/fast_build.py --fastest
```
Exit code: `0`
Result: shaders `0 compiled, 96 up-to-date, 0 failed`; MSBuild
`Release|Win32 (incremental)` succeeded; deployed
`E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,912,768 bytes**.
Errors: none (verbatim MSBuild warning/error output: none).

Fix type: hardening | Duration: 2026-12-24T07:18:00Z-2026-12-24T07:40:04Z | Files: src/render/postfx_colourfilter_modern.cpp, src/render/postfx_colourfilter_dispatch.cpp, src/render/postfx_colourfilter_switch.cpp, src/render/postfx_ivgrade_draw.cpp, src/render/postfx_finaleffects.cpp, docs/reports/leak-audit-postfx-colour-iv.md
