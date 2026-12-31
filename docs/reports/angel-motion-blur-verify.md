# Motion Blur Fix — Verification of Latest Run

- Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (16.7 MB, mtime Dec 25 13:16, session 13:10:34 → 13:16:08)
- Receipts found: `[MBOut]` ×128, `[SMAAHist]` ×166
- Scope: read-only verification. No source edits.

## Verdict

**Heavy motion-blur streaks are resolved — but the camera-only blur in this run is now
sub-pixel (0.15–0.43 px) and therefore *below the shader's 0.5 px early-out*, so the
effect is effectively OFF rather than "subtle but present".** That is consistent with
the fix being correct in units and the INI strength being set to `0.0070`.

## 1. `[MBOut]` receipts — rawPx / camPx

Observed range over all 128 receipts:

| metric | min | max | old buggy value |
|---|---|---|---|
| `rawPx` | 0.15 | 0.43 | pinned at cap (64 px) |
| `camPx` | 0.15 | 0.43 | pinned at cap |
| `camTerm` | 0.0061 | 0.0123 | dimensionless 0.0333 UV |
| `strength` | 0.0070 | 0.0070 | (INI `motionBlurStrength=0.0070`) |
| `maxBlurPx` | 32 | 32 | 64 (cap halved, `postfx_temporal.cpp:939`) |
| `fullF` | 0.00 | 1.00 | — |
| `radial` | 0.96 | 0.96 | — |
| `speedF` | 1.90 | 1.90 | — |

Representative line (13:15:52.449):
`[MBOut] drew=1 ok=1 velValid=0 ... strength=0.0070 camTerm=0.0123 fullF=1.00 radial=0.96 speedF=1.90 maxBlurPx=32 rawPx=0.30 camPx=0.30`

- `camPx == rawPx` in every receipt → the 32 px cap is never approached, so the
  blur is in the unsaturated, linear regime.
- Peak 0.43 px is well under the old 64 px smear; streaks cannot be produced.

## 2. Linearity check

`rawPx / camTerm` is constant across the run:

| camTerm | rawPx | ratio |
|---|---|---|
| 0.0061 | 0.15 | 24.6 |
| 0.0076 | 0.19 | 25.0 |
| 0.0083 | 0.20 | 24.1 |
| 0.0123 | 0.30 | 24.4 |

Matches the intended formula `rawPx = maxBlurPx(32) * strength(0.0070) * cameraMovement *
cameraAwareScale(0.96) * speedFactor(1.90) = 0.4086 * cameraMovement`, with
`camTerm = cameraMovement * camTermScale(0.0175) * 0.96`. **Blur length is linear in
camTerm/strength** (no squared/overshoot term), as designed.

## 3. Is it visible? (shader floor)

`shaders/ps/MotionBlur_Burnout.hlsl:190` → `if(blurAmountPx < 0.5) return float4(color,1.0);`

Peak `camPx` = 0.43 px is **before** the `lensW * focalW * depthW` weights
(`MotionBlur_Burnout.hlsl:156,167`), which only shrink it further. So every frame in
this run takes the sub-pixel early-out: the pass runs, but the blur is visually
lossless/absent. This is the expected behaviour of the new floor — it is a config
ceiling, not a code defect (`motionBlurStrength=0.007` is ~57× below the 0.4 default).

## 4. Gating receipts (drew=0 distribution)

| reason | count |
|---|---|
| `exterior` / `sun` / `interior` / `sheltered` / `reset` | 332 / 13 / 23 / 1 / 2 (from other PostFX gates sharing `reason=`) |
| `speed_ramp_low` | 10 |
| `strength_deadzone` | 2 |

First receipts (13:10:34, 13:11:56) are `speed_ramp_low ramp=0.0000` (stationary), the
run then ramps up — correct behaviour for the walking deadzone.

## 5. `[SMAAHist]` receipts — history path is NOT producing

All 166 receipts, including the tail (13:16:08.288), read:

`[SMAAHist] pass3 vel=00000000 prevDepth=00000000 copyFrame=0`

- `vel=0` — `g_velocityTex` null at the SMAA Pass-3 receipt point; consistent with
  `[MBOut] ... velValid=0 velFrame=0` on **128/128** receipts.
- `prevDepth=0` — `g_prevDepthValid == false`, `s_prevDepthCopyFrame == 0`: the
  previous-frame depth history (`CopyDepthToPrev`) never published this session.

**Consequence:** the motion-blur velocity-buffer term and the SMAA temporal pass are both
inert in this run. Only the camera-only fallback path (`depth=fallback`, `velTex=24412C88`
neutral 1×1 texture) is exercised. Per-object velocity blur cannot be verified from this
log — needs a run where `velValid=1` and `prevDepth` is non-null.

## 6. Owner map

| concern | file:line |
|---|---|
| rawPx/camPx receipt line | `src/render/postfx_temporal.cpp:1341` |
| camBlurPx (pixel-unit fix) | `src/render/postfx_temporal.cpp:1220` |
| camTerm (legacy, receipt only) | `src/render/postfx_temporal.cpp:1219,1225` |
| rawPx / cap clamp | `src/render/postfx_temporal.cpp:1226-1227` |
| 32 px cap constant | `src/render/postfx_temporal.cpp:939` |
| c3.w cap upload | `src/render/postfx_temporal.cpp:1240` |
| velocityValid gate | `src/render/postfx_temporal.cpp:1141-1145` |
| speed_ramp_low gate | `src/render/postfx_temporal.cpp:1023` |
| strength_deadzone gate | `src/render/postfx_temporal.cpp:1072` |
| [SMAAHist] receipt | `src/render/postfx_temporal.cpp:297` |
| 0.5 px early-out | `shaders/ps/MotionBlur_Burnout.hlsl:190` |
| lens/depth weights | `shaders/ps/MotionBlur_Burnout.hlsl:156,167` |

## 7. Status / next step

- Streak fix: **resolved** (no cap-saturation, linear in strength, ≤0.43 px).
- Camera-only blur: **believed-off at 0.007 strength** (below shader floor). Raise
  `motionBlurStrength` to ~0.2–0.4 to see a linear 2–4 px range.
- Open: `velValid=0` + `prevDepth=0` → velocity/SMAA-history path untested; file a
  follow-up probe to get `g_velocityFrameValid` and `CopyDepthToPrev` publishing.
