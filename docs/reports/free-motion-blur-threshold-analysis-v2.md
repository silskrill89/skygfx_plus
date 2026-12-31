# Free Motion Blur Threshold Analysis v2

**Lane:** free-tier docs-only (no code edits, no builds, no paid model).
**Lane objective:** Analyze the current motion-blur early-out thresholds and the `[MBOut]` receipt scale/units, and document how to read them in logs.
**Scope:** `src/render/postfx_temporal.cpp` (`CPostEffects::DrawMotionBlur`, lines 881-1350), `shaders/ps/MotionBlur_Burnout.hlsl`, config defaults in `src/core/main_config.cpp` (HIGH/ULTRA presets).
**Status:** docs only; no implementation changes.

## 1. Executive summary

- The motion-blur pass has **three C++ early-outs** (`speed_ramp_low`, `strength_deadzone`, `no_depth_tex`) plus **two shader early-outs** (`blurAmountPx <= 0`, `< 0.5 px`). The C++ gates are permissive (speed ramp 0.002, strength 1e-4); the shader's 0.5-px gate is the real visibility floor for the camera term.
- The `[MBOut]` receipt reports `strength` as **effectiveStrength** (0..~0.4 at ULTRA defaults), `camTerm` as a **dimensionless** camera weight, and `rawPx`/`camPx` as **pixels** capped at `maxBlurPx=32`. These three fields are on **different scales** and must not be compared directly.
- Heavy-blur log lines with `fullF=1.00` and low `strength` come from the **velocity-buffer term** (`motionMagnitude * effectiveStrength`) and the **full-frame lens weight**, not from the camera term alone.
- The anisotropic `maxBlurUV` width-only clamp flagged in v1 is now **mitigated in the final step** (pixel-space `dirPx` normalization in the shader), but the velocity-buffer *input* clamp (`Temporal_ClampVelocity(..., maxBlurUV)`) remains width-based and conservative.

## 2. Threshold map (current code)

### 2.1 C++ gates (`postfx_temporal.cpp`)

| Gate | Location | Condition | Meaning |
|---|---|---|---|
| `speed_ramp_low` | :1021-1025 | `speedRamp < 0.002f` | Camera (lin+ang) below deadzone → skip whole pass |
| `strength_deadzone` | :1070-1074 | `effectiveStrength < 1e-4f` | `effectiveStrength = cfgStrength * speedRamp * nativeScale` too small |
| `no_depth_tex` | :1081-1086 | `!mbDepthTex` | No INTZ and no fallback → skip before front-buffer sync |

Constants (`:935-939`):
- `kLinVelDead = 2.0f` u/s, `kLinVelFull = 12.0f` u/s
- `kAngVelDead = 0.10f` rad/s, `kAngVelFull = 1.0f` rad/s
- `kMBMaxBlurPx = 32.0f` (pixel cap, `c3.w`)

### 2.2 Shader gates (`MotionBlur_Burnout.hlsl`)

| Gate | Location | Condition |
|---|---|---|
| Zero amount | :174-175 | `!(blurAmountPx > 0.0)` (NaN/negative-safe) |
| Sub-pixel | :190-191 | `blurAmountPx < 0.5` |
| Zero direction | :204-205 | `!(dirPxLen > 1e-7)` |

### 2.3 Effective thresholds in speed terms

For ULTRA defaults (`cfgStrength=0.4`, `nativeScale<=1`):
- `speed_ramp_low` fires below `speedRamp < 0.002` → `speedNorm ≈ 0.026` → `smoothLinVel ≈ 2.26 u/s` (just above walking deadzone). So creep-level camera motion still clears this gate.
- `strength_deadzone` fires below `speedRamp < 1e-4/(0.4*nativeScale) ≈ 2.5e-4` (nativeScale=1). This is **lower** than the speed gate, so for strength 0.4 the speed gate dominates.
- For a weak knob (e.g. `strength=0.007` as seen in whiteout logs), the deadzone fires below `speedRamp < 0.0143`, i.e. it becomes the binding gate instead of `speed_ramp_low`.

## 3. `[MBOut]` receipt scale

### 3.1 Early-out lines (`drew=0`)

```
[MBOut] drew=0 reason=speed_ramp_low velValid=0 w=%d h=%d ramp=%.4f norm=%.2f
[MBOut] drew=0 reason=strength_deadzone velValid=0 w=%d h=%d strength=%.4f ramp=%.2f
[MBOut] drew=0 reason=no_depth_tex velValid=0 w=%d h=%d strength=%.4f
```

### 3.2 Draw line (`drew=1`)

```
[MBOut] drew=1 ok=%d velValid=%d velFrame=%d velTex=%p prevDepth=%d depth=%s s0=%p(%dx%d) w=%d h=%d strength=%.4f camTerm=%.4f fullF=%.2f radial=%.2f speedF=%.2f fb=%.3fx%.3f maxBlurPx=%.0f rawPx=%.2f camPx=%.2f
```

### 3.3 Field scale table

| Field | Source var | Units / scale | Range (ULTRA defaults) |
|---|---|---|---|
| `strength` | `effectiveStrength` | dimensionless (strength knob × speed × native) | 0 .. 0.4 |
| `camTerm` | `mbCamTerm` | dimensionless camera weight | 0 .. ~1.0 |
| `fullF` | `fullFrameW` | 0=edge-only lens .. 1=full frame | 0 .. 1 |
| `radial` | `cfgRadial` | INI knob | 0 .. 1 (default 0.2) |
| `speedF` | `cfgSpeedFactor` | multiplier | 0 .. 2 (default 0.3) |
| `maxBlurPx` | `kMBMaxBlurPx` | pixels | 32 |
| `rawPx` | `mbCamRawPx` | pixels (before cap) | 0 .. ~3.84 (strength 0.4, speedFactor 0.3) |
| `camPx` | `mbCamPx` | pixels (capped) | `min(rawPx, 32)` |
| `fb` | `mbFbU x mbFbV` | screen/front-buffer UV scale | 0.9375 x 0.5273 (1920x1080 vs 2048x2048) |
| `w`,`h` | camera raster | pixels | e.g. 1920 x 1080 |
| `s0` | front buffer ptr + dims | pointer + pixels | — |

### 3.4 How the camera term becomes pixels

```
camBlurPx = 32 * effectiveStrength * speedRamp * cameraAwareScale   // :1220
camTermUV = camBlurPx / screenW                                    // :1221 (uploaded c2.x)
rawPx     = camBlurPx * cfgSpeedFactor                              // :1226 (receipt)
camPx     = min(rawPx, 32)                                         // :1227 (receipt)
```

Shader (`:132-133`, `:173`, `:176`):
```
blurAmount  = motionMagnitude * blurParams.x   // velocity-buffer term
blurAmount += cameraParams.x * blurParams.w    // camera term (c2.x * speedFactor)
blurAmountPx = blurAmount * screenW
blurAmountPx = min(blurAmountPx, maxBlurPx)    // 32 px cap
```

So `strength` (effectiveStrength) drives the **velocity-buffer** term directly, while the camera term is driven by `camTermUV * speedFactor` and then converted to pixels by `screenW`.

## 4. Reading heavy-blur log lines

A line like:

```
[MBOut] drew=1 ... strength=0.0070 camTerm=... fullF=1.00 ... rawPx=... camPx=... maxBlurPx=32
```

- `fullF=1.00` means the lens weight is uniform (high speed, `speedNorm >= ~0.5`), so blur is **not** edge-only.
- Low `strength` (0.007) with heavy visible blur implies the **velocity-buffer term** (`motionMagnitude * strength`) is contributing, or `motionMagnitude` is large from a moving scene/camera, since the camera term would be small at that strength.
- `camPx` shows the actual camera-blur pixel length after the cap; compare against `maxBlurPx=32`.
- `rawPx > maxBlurPx` means the camera term hit the 32-px cap (saturation).

## 5. Anisotropy status

- **Final step (shader :193-206)** now normalizes the blur direction in **pixel space** (`dirPx = blurDir * screenDim`, clamp length to `blurAmountPx`, convert back via `pixel`), so the rendered blur is isotropic in pixels. This addresses the v1 anisotropy finding for the *output*.
- **Velocity-buffer input clamp (shader :105-109)** still uses `maxBlurUV = depthFov.w * pixel.x` (width-only) for `Temporal_ClampVelocity`. As documented in the shader comment, this is conservative on the vertical axis; the final pixel-space cap prevents anisotropic *output* but a very tall screen could still over-clamp vertical velocity input. No change recommended beyond noting it.

## 6. Docs-only recommendations (not implemented)

1. **Raise the speed gate** from `0.002` to `~0.05` to suppress creep/walk blur passes that produce sub-pixel output (`:1021`).
2. **Add a total-blur-length early-out** before `UpdateFrontBuffer()` (`:1095`): compute `min(rawPx, 32)` and skip if `< 0.5 px`, matching the shader's own floor.
3. **Tighten the strength deadzone** to `effectiveStrength < 0.01f` for weak knobs, so low-strength presets do not fire invisible passes.
4. **Keep `kMBMaxBlurPx=32`**; raising it increases worst-case blur and front-buffer bandwidth.
5. **Do not** change the velocity-buffer input clamp without also updating `Temporal_ClampVelocity`; keep the conservative width-based clamp.

## 7. Evidence index

| File | Lines | Evidence |
|---|---|---|
| `src/render/postfx_temporal.cpp` | 881-1350 | `DrawMotionBlur` body, gates, speed tracking, receipts |
| `src/render/postfx_temporal.cpp` | 935-939 | `kLinVelDead/Full`, `kAngVelDead/Full`, `kMBMaxBlurPx` |
| `src/render/postfx_temporal.cpp` | 1021-1025, 1070-1074, 1081-1086 | C++ early-outs |
| `src/render/postfx_temporal.cpp` | 1059, 1220-1228, 1239-1241 | `effectiveStrength`, pixel camera term, cap |
| `src/render/postfx_temporal.cpp` | 1340-1349 | `[MBOut] drew=1` receipt |
| `shaders/ps/MotionBlur_Burnout.hlsl` | 95, 105-109, 158, 173-176, 190-191, 202-206 | `maxBlurUV`, velocity clamp, early-outs, pixel-space normalization |
| `src/core/main_config.cpp` | 1171-1172, 1207-1211 | HIGH/ULTRA motion-blur defaults |
| `docs/reports/free-motion-blur-threshold-analysis.md` | 4-39 | v1 findings carried forward |
| `docs/reports/free-motion-blur-remaining-analysis.md` | 25-45 | Prior `[MBOut]` receipt documentation |

## 8. Status

Docs complete. No code edits, no builds, no paid model calls. Thresholds and receipt scale documented for log triage.

FREE_TIER_OK