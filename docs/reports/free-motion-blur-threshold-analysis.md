# Free Motion Blur Threshold Analysis

## Summary
Heavy motion blur observed in screenshots from 04:58:05-25 and in [MBOut]/DrawMotionBlur logs indicates that the current early-out thresholds and maxBlurUV anisotropy allow significant blur even at low effective strength, and the velocity vector clamping is anisotropic (width-based only).

## Key Findings

### 1. DrawMotionBlur Early-Out Thresholds (postfx_temporal.cpp:1021-1025, 1070-1074)
- **speed_ramp_low**: `speedRamp < 0.002f` → skip blur pass
- **strength_deadzone**: `effectiveStrength < 1e-4f` → skip blur pass
- With default settings:
  - `motionBlurStrength = 0.4f` (config.cpp line 1632)
  - `speedRamp` saturates at 1.0 (1018)
  - `effectiveStrength = 0.4 × 1.0 × nativeScale`
  - At high camera speed, `nativeScale` can reach 1.0, making effectiveStrength = 0.4
  - Even at low speeds (walking ~1.5 u/s), speedRamp ≈ 0.5, so effectiveStrength ≈ 0.2 → **well above** 1e-4f threshold
- **Issue**: The thresholds are too permissive, allowing blur for trivial motion that produces no visible effect

### 2. maxBlurUV Anisotropy (MotionBlur_Burnout.hlsl:95, 107-109)
- **maxBlurUV** = `depthFov.w * pixel.x` = `maxBlurPx / screenW` (width-based only)
- Velocity vector clamp (line 107) and magnitude clamp (line 108) use this width-based value
- **Issue**: Vertical motion is clamped at width-based scale, creating anisotropic blur:
  - Horizontal: `maxBlurUV = maxBlurPx / screenW`
  - Vertical: `maxBlurUV = maxBlurPx / screenW` (same value as horizontal)
  - But vertical pixel length = screenH, so vertical motion gets clamped at the wrong scale
  - This causes the velocity buffer sampling to be biased when screen aspect ≠ 1.0

### 3. Heavy Motion Blur at 04:58:05-25
- Log evidence from whiteout-timeline.md shows sequences with:
  - `lin=259.23/s` (high linear velocity)
  - `fullF=1.00` (full-frame uniform blur)
  - `strength=0.007` (low but visible due to high speed)
- At 1080p:
  - 32px maxBlurPx = 32 pixels
  - At full speed (speedRamp=1.0), effectiveStrength = 0.4, nativeScale = 1.0
  - camBlurPx = 32 × 0.4 × 1.0 × 1.0 = 12.8px
  - mbCamRawPx = 12.8 × 2.0 = 25.6px (with speedFactor=2.0)
  - mbCamPx = min(25.6, 32) = 25.6px
  - **25.6px blur at full strength** — visually heavy

## Proposed Fixes

### 1. Raise Early-Out Thresholds
- **Option A**: Increase `speedRamp < 0.002f` to `0.05f` or higher
  - Prevents low-speed blur (walking/creep) from triggering full pass
  - Saves UpdateFrontBuffer copy and full-screen pass when blur would be sub-pixel
- **Option B**: Add total-blur-length early-out:
  - Compute estimated `blurAmountPx` before drawing
  - Skip if `blurAmountPx < 0.5` (matches shader's own early-out at line 190)
  - Prevents sub-pixel blur passes that contribute nothing visually

### 2. Fix maxBlurUV Anisotropy
- **Option A**: Compute per-axis maxBlurUV:
  ```glsl
  // In shader (line 95):
  float maxBlurUVX = depthFov.w * pixel.x;  // width-based
  float maxBlurUVY = depthFov.w * pixel.y;  // height-based
  ```
  - Clamp velocity vector components separately or normalize in pixel space
- **Option B**: Clamp in pixel space (preferred):
  - Line 107-109: Instead of clamping the UV vector, compute `dirPx = motionVector * screenDim`
  - Clamp `length(dirPx)` to `maxBlurPx` in pixel space
  - Convert back to UV via `blurStep = (dirPx / length(dirPx)) * blurAmountPx * pixel`
  - This makes the clamp truly isotropic in pixel space

### 3. Strength Management
- Add a mid-strength deadzone: `effectiveStrength < 0.01f` → skip
  - 0.01f is ~3 pixels at 1080p with 0.4 strength, 2.0 speedFactor
  - Prevents "invisible" blur from appearing when strength is very low

## Conclusion
The primary issue is that the early-out thresholds are too permissive, allowing blur for motion that produces no visible effect. The maxBlurUV anisotropy also contributes to inconsistent blur behavior. The proposed fixes address both the visibility of blur and the anisotropic clamping issue.