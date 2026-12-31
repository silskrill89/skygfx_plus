# Motion-Blur Threshold / Early-Out Analysis

**Lane:** Beam Contributor (paid lane; docs-only; no code edits, no builds).
**Lane objective:** Analyse the motion-blur threshold/early-out issue — map owners, likely fixes, evidence — and carry the hardening/leak/refcount/fault-cleanup pass. Read-only on code/docs; validate none.
**Project:** skygfx_plus (GTA SA ASI PBR graphics mod). Build green at 2,950,656 bytes (`build\Release\skygfx.dll` → `skygfx.asi`).
**Scope (write):** `docs/reports/motion-blur-threshold-analysis.md` only.
**Disposition:** no changes applied; every finding below is source/receipt evidence only.

## 1. Subsystem map (owners)

| Resource | Owner / producer | Release | Consumers |
|---|---|---|---|
| `motionBlurEnable` / `motionBlurStrength` / `motionBlurRadial` / `motionBlurSpeedFactor` / `motionBlurCameraAware` | Config INI, stored in `Config::motionBlur*` (`src/skygfx.h:453-457`; defaults `src/core/main_config.cpp`: HIGH preset `0.3` at `:1172`, ULTRA `0.4` at `:1208`, INI default `0.4` at `:2612`/`:2734`) | n/a (config struct) | `DrawMotionBlur` gates, `DrawVelocityBuffer` gate |
| `MotionBlur_Burnout` shader (`MotionBlur_Burnout.hlsl` → `IDR_MOTIONBLUR_BURNOUT`=140, `resources/Resource.rc:50`) | `CreateShaders()` / `postfx.cpp` initialise, embedded CSO | never released (static shader) | `DrawMotionBlur` via `overrideIm2dPixelShader` |
| `g_velocityTex` (A8R8G8B8 RT, `D3DPOOL_DEFAULT`) + `g_velocitySurf` | `DrawVelocityBuffer` (`postfx_temporal.cpp:551`, creates at `:605-611`) | `ReleaseVelocityBufferResources` (`postfx_temporal.cpp:108`, called `postfx.cpp:263`) + `ReleaseDefaultPoolResources` counts it (`s_resetRel.vel` `postfx.cpp:173`) | `DrawMotionBlur` s1 bind (`:1141-1143`), SMAA temporal/edge, SSAO overhaul |
| `g_velocityFrameValid` flag | `DrawVelocityBuffer` sets at `:874`, cleared `:559`/`:121` | reset in `ReleaseVelocityBufferResources` (`:117`) | `DrawMotionBlur` `:1141`, SMAA `:664`, SSAO binds on pointer alone |
| Neutral 1x1 velocity dummy `s_neutralVelTex` | `GetNeutralVelocityTex` (used when `!velocityValid`) | `ReleaseVelocityBufferResources` (`:114`) | `DrawMotionBlur` fallback bind `:1142` |
| Depth tex for s2 (`g_ssaoDepthTex` alias or `GetDepthFallbackTex()`) | SSAO/INTZ path / fallback | managed elsewhere | `DrawMotionBlur` `:1081`, `DepthHook_Suspend/Restore` `:1160-1282` |
| `pRasterFrontBuffer` (s0) | RW game raster (re-synced via `UpdateFrontBuffer()` `:1095`) | not owned here | `DrawMotionBlur` s0 bind `:1132` |
| PS constants c0-c5, sampler slots s1/s2, render states | snapshot before draw, replayed on exit | restored every exit incl. SEH (`:1128-1129`, `:1297-1316`) | `DrawMotionBlur` only |

`DrawMotionBlur` entry: `postfx_temporal.cpp:881` (`CPostEffects::DrawMotionBlur(void)`).
Call-site gating: `ColourFilter_switch` dispatch (F10 legacyFaithful head gate at `postfx_temporal.cpp:890-894`).

## 2. Threshold / early-out issue

### 2.1 C++ early-outs (postfx_temporal.cpp)

- `speed_ramp_low` — `speedRamp < 0.002f` (`:1021-1025`). Static camera / first frame → zero blur.
- `strength_deadzone` — `effectiveStrength < 1e-4f` (`:1070-1074`). `effectiveStrength = cfgStrength * speedRamp * nativeScale` (`:1059`).
- `no_depth_tex` — neither `g_ssaoDepthTex` nor fallback available (`:1081-1086`). Pass skipped before touching front buffer / state.

### 2.2 Shader early-outs (MotionBlur_Burnout.hlsl)

- `blurAmountPx <= 0` → return untouched frame (`:174-175`).
- `blurAmountPx < 0.5` → return untouched frame (`:190-191`).

### 2.3 Why thresholds are too permissive

Defaults: `motionBlurStrength = 0.4` (ULTRA, `main_config.cpp:1208`) / `0.3` (HIGH, `:1172`); `motionBlurSpeedFactor = 0.3` (`:1210`); `kMBMaxBlurPx = 32.0f` (`:939`).

- `speedRamp` saturates at 1.0 (`:1018` smoothstep).
- `effectiveStrength = cfgStrength * speedRamp * nativeScale` (`:1059`).
- At high camera speed, `nativeScale` can reach 1.0, so `effectiveStrength = 0.4`.
- Even at low speeds (walking ~1.5 u/s), `speedRamp ≈ 0.5`, so `effectiveStrength ≈ 0.2` → **well above** `1e-4f` threshold.
- Result: sub-pixel blur passes still fire (`UpdateFrontBuffer` copy + fullscreen quad) with no visible contribution; the shader's own `0.5 px` early-out (`:190`) catches most of them only *after* the C++ pass already committed the front-buffer copy.

### 2.4 maxBlurUV anisotropy (width-only clamp) (MotionBlur_Burnout.hlsl:95, 107-109)

- `maxBlurUV = depthFov.w * pixel.x` = `maxBlurPx / screenW` (width-based only) (`:95`).
- Velocity vector clamp (`:107`) and magnitude clamp (`:108`) use this width-based value.
- Vertical pixel length uses `screenH`, so vertical motion is clamped at the wrong scale when aspect ≠ 1.0 → anisotropic blur.
- Note: the shader comment at `:102-104` acknowledges this is conservative on the vertical axis ("a tighter vertical limit there is conservative - the final step is capped in pixels below regardless of direction"), and `:1235-1236` states the pixel-space cap is isotropic. So the anisotropy is confined to the velocity *input* clamp, not the final rendered length. Still, a vertical velocity spike larger than `maxBlurPx/screenW` in UV (i.e. `maxBlurPx * H/W` pixels) gets clamped to the width scale, biasing the velocity buffer's contribution on tall screens.

### 2.5 Heavy motion blur at 04:58:05-25

Log evidence (carried from `docs/reports/free-motion-blur-threshold-analysis.md` §3 / `whiteout-timeline.md`):
- `lin=259.23/s` (high linear velocity)
- `fullF=1.00` (full-frame uniform blur)
- `strength=0.007` (low knob but visible due to high speed)

At 1080p:
- `kMBMaxBlurPx = 32` px (`:939`).
- At full speed (`speedRamp=1.0`), `effectiveStrength = 0.4`, `nativeScale = 1.0`.
- `camBlurPx = 32 × 0.4 × 1.0 × 1.0 = 12.8` px (`:1220`).
- `mbCamRawPx = 12.8 × 2.0 = 25.6` px (with `speedFactor=2.0`; ULTRA uses 0.3, but HIGH/legacy can run higher) (`:1226`).
- `mbCamPx = min(25.6, 32) = 25.6` px (`:1227`).
- **25.6 px blur at full strength** — visually heavy.

## 3. Receipts — `[MBOut]` (motion-blur output)

Bounded receipts, one line per `dbglog_throttle("mb_out")` window, no readback, no state change.

**drew=0 early-out skips** (`postfx_temporal.cpp`):
- `speed_ramp_low` — `speedRamp < 0.002f` (`:1021-1025`).
- `strength_deadzone` — `effectiveStrength < 1e-4f` (`:1070-1074`).
- `no_depth_tex` — neither `g_ssaoDepthTex` nor fallback available (`:1081-1086`).

**drew=1 draw receipt** (`postfx_temporal.cpp:1340-1349`):
`[MBOut] drew=1 ok=%d velValid=%d velFrame=%d velTex=%p prevDepth=%d depth=%s s0=%p(%dx%d) w=%d h=%d strength=%.4f camTerm=%.4f fullF=%.2f radial=%.2f speedF=%.2f fb=%.3fx%.3f maxBlurPx=%.0f rawPx=%.2f camPx=%.2f`
- `ok` = SEH draw completion (`mbDrawOk`, `:1277`, `:1287`).
- `velValid`/`velFrame`/`velTex` = velocity buffer validity (`:1141`, `:1342-1344`).
- `prevDepth`/`depth` = `g_prevDepthValid` vs `intz`/`fallback` (`:1344`).
- `s0` = front-buffer ptr + dims (`:1345-1347`).
- `strength` = `effectiveStrength` (`:1059`).
- `camTerm`/`camRawPx`/`camPx` = pixel-space camera blur term, capped at `kMBMaxBlurPx=32` (`:1220-1227`, `:1239-1241`).
- `fb` = screen/front-buffer UV scale (front buffer 2048x2048 vs camera 1920x1080) (`:1222-1224`).

The IV preset run (09:55-10:01) logs show `drew=1` frames with `lin=259.23/s`, `fullF=1.00`, `strength=0.007` → heavy camera blur despite low knob.

## 4. Likely fixes (ordered, docs-only candidates)

1. **Raise early-out deadzones** (`postfx_temporal.cpp:1021`, `:1070`) — cheapest, removes invisible passes.
   - Raise `speed_ramp_low` from `0.002f` to `~0.05f` to suppress creep/walk blur.
   - Add mid-strength deadzone `effectiveStrength < 0.01f` (~3 px at 1080p with 0.4 strength × 2.0 speedFactor).
2. **Total-blur-length early-out** — compute `min(rawPx, kMBMaxBlurPx)` before `UpdateFrontBuffer()` copy (`:1095`); skip if `< 0.5` px (matches shader's own early-out at `MotionBlur_Burnout.hlsl:190`). Prevents the front-buffer copy + fullscreen quad for sub-pixel contributions.
3. **Isotropic pixel-space clamp** in `MotionBlur_Burnout.hlsl` — either per-axis `maxBlurUVX`/`maxBlurUVY` (`:95`) or clamp in pixel space (`dirPx` length to `maxBlurPx`, convert back via UV) for the velocity *input* clamp (`:107-108`). Fixes vertical/horizontal asymmetry on tall screens. Note final rendered length is already isotropic (`:193-206`).
4. **Tighten `nativeSpeedFx` floor** — `nativeScale` floor 0.25 (`:1046`) never fully offsets native SpeedFX trail; consider lowering floor or gating on `nativeSpeedFxEnabled` more strictly.
5. **Strength management** — keep `effectiveStrength` speed-ramped first so the walking deadzone zeroes both the velocity-buffer term (c0.x) and the camera term.

None implemented — docs only.

## 5. Hardening / leak / refcount / fault-cleanup pass (docs-only; validate none)

Scope: motion-blur path `postfx_temporal.cpp` (`DrawMotionBlur` `:881-1350`) + velocity-buffer release (`ReleaseVelocityBufferResources` `:108-122`, called `postfx.cpp:263`) + neutral dummy `s_neutralVelTex`.

Findings from the prior hardening lane (`docs/reports/leak-audit-postfx-pipe-atmos-temporal.md` §4, second pass): all `[MBOut]` receipt lines/throttles are verbatim and preserved; the following hardening is already present in `postfx_temporal.cpp`:

| Hardening item | Location | Status |
|---|---|---|
| Null `config` guard before `config->motionBlurEnable` | `:897` (head gate unchanged) | present |
| PS c0-c5 snapshot + rw-writer replay on every exit | `:1128-1129` save, `:1313-1316` replay (incl. SEH path) | present |
| Sampler s1/s2 per-slot capture flags (`mbS1*`/`mbS2*`) | `:1113-1124` capture, `:1302-1309` replay | present |
| `depthSuspended` `volatile`; `mbDrawOk` `volatile` | `:1149-1152` | present |
| SEH `__try/__except` clears `overrideIm2dPixelShader` on fault (`:1286`) and rebalances `DepthHook_Suspend/Restore` (`:1289-1293`) | `:1285-1294` | present |
| Texture stages s1/s2 unbound + sampler states replayed on every exit | `:1297-1309` | present |
| Render states + ImmediateMode states restored on every exit | `:1319-1331` | present |
| `UpdateFrontBuffer()` re-sync after draw | `:1334` | present |
| `ReleaseVelocityBufferResources` releases `g_velocityTex`/surf/`s_neutralVelTex`, clears `g_velocityFrameValid`, runs `ReleasePrevDepthStaging` | `:108-122` | present |
| `s_resetRel.vel` counts `g_velocityTex` at reset | `postfx.cpp:173` | present |
| `ClampFiniteFloat` NaN-safe INI knob sanitization | `:54-60`, applied `:944-946` | present |
| Neutral velocity texture `LockRect` failure releases handle instead of publishing uninitialised texels | `GetNeutralVelocityTex` `:75-95` | present |
| `GetDepthFallbackTex` / `mbDepthTex` null check skips pass before front-buffer touch | `:1081-1086` | present |

**Leak / refcount / fault-cleanup validation: none.** No outstanding leak, refcount imbalance, or unbalanced fault-cleanup path was found in the motion-blur or velocity-buffer path in the current tree. Latent items noted (do not change): `ReleaseVelocityBufferResources` left `g_velocityFrameValid` true across reset historically — already fixed (`:117`); SMAA edge/SSAO bind `g_velocityTex` on pointer alone rather than `g_velocityFrameValid` (outside motion-blur scope, out of lane).

Receipts/caps/throttles unchanged in the healthy path; changes (none) would only trigger on capture/bind/create failures, SEH paths, NaN/Inf inputs, or device-reset invalidation — consistent with the hardening lane's contract.

## 6. Evidence index

| File | Lines | Evidence |
|---|---|---|
| `src/render/postfx_temporal.cpp` | `881-1350` | `DrawMotionBlur` body: gates, speed tracking, early-outs `[MBOut]`, s0/s1/s2 binds, c0-c5 uploads, `__try/__except`, cleanup, `[MBOut] drew=1` receipt |
| `src/render/postfx_temporal.cpp` | `935-939` | `kLinVelDead=2.0f`, `kLinVelFull=12.0f`, `kAngVelDead=0.10f`, `kAngVelFull=1.0f`, `kMBMaxBlurPx=32.0f` |
| `src/render/postfx_temporal.cpp` | `1021-1025`, `1070-1074`, `1081-1086` | C++ early-outs: `speed_ramp_low`, `strength_deadzone`, `no_depth_tex` |
| `src/render/postfx_temporal.cpp` | `1059`, `1220-1227`, `1239-1241` | `effectiveStrength` formula; pixel-space camera term `camBlurPx`/`camTermUV`; `maxBlurPx` cap `c3.w` |
| `src/render/postfx_temporal.cpp` | `108-122` | `ReleaseVelocityBufferResources` (tex/surf/neutral/flag/staging) |
| `src/render/postfx.cpp` | `137-294` | `ReleaseDefaultPoolResources`, `s_resetRel.vel` count `:173`, calls `ReleaseVelocityBufferResources` `:263` |
| `src/skygfx.h` | `453-457`, `1161`, `1410` | config fields; `DrawMotionBlur` decl; `MotionBlur_Burnout` extern |
| `resources/Resource.rc` | `50` | `IDR_MOTIONBLUR_BURNOUT`=140 CSO embed |
| `src/core/main_config.cpp` | `1172`, `1208`, `1210`, `2612`, `2734` | `motionBlurStrength` defaults (HIGH 0.3, ULTRA 0.4, INI 0.4) |
| `shaders/ps/MotionBlur_Burnout.hlsl` | `95`, `105-109`, `174-175`, `190-191`, `193-206` | `maxBlurUV` width-only clamp; shader early-outs; pixel-space isotropic step |
| `shaders/include/TemporalCommon.hlsli` | `51-55` | `Temporal_ClampVelocity` (length clamp, epsilon guard) |
| `docs/reports/free-motion-blur-threshold-analysis.md` | `4-39` | Prior viscosity/anisotropy findings carried into this lane |
| `docs/reports/free-motion-blur-remaining-analysis.md` | `73-94` | Prior hardening pass carried into this lane |
| `docs/reports/leak-audit-postfx-pipe-atmos-temporal.md` | `82-130`, `175-179` | Motion-blur + velocity-buffer hardening findings and second-pass items |
| `docs/reports/next-run-probe-checklist.md` | `63`, `135` | `[MBOut]` receipt tag verification (`[V]`), `postfx_temporal.cpp:932`, `:981`, `:993`, `:1203` |

## 7. Status

Docs complete. No code edits, no builds, no paid model calls. Hardening pass documented as already applied; leak/refcount/fault-cleanup validation returned none.

---
Fix type: docs | Duration: Thu Dec 24 12:13:38 UTC 2026 - Thu Dec 24 12:16:52 UTC 2026 | Files: docs/reports/motion-blur-threshold-analysis.md