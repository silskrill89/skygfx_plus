# Free Motion Blur — Remaining Subsystem Analysis

**Lane:** free model (docs-only; no code edits, no builds, no paid model).
**Lane objective:** Analyse the motion-blur remaining subsystem — receipts, owners, likely fixes — plus a docs-only leak/refcount/fault-cleanup hardening pass. Validate none.
**Project:** skygfx_plus (GTA SA ASI PBR graphics mod), build green at 2,950,656 bytes (`build\Release\skygfx.dll` → `skygfx.asi`).
**Context:** Latest IV preset run (09:55-10:01) has `[MBOut]` lines; screenshots 04:58:10-25 heavy motion blur.
**Disposition:** no changes applied; every finding below is source/receipt evidence only.

## 1. Subsystem map (owners)

| Resource | Owner / producer | Release | Consumers |
|---|---|---|---|
| `motionBlurEnable` / `motionBlurStrength` / `motionBlurRadial` / `motionBlurSpeedFactor` / `motionBlurCameraAware` | Config INI, stored in `Config::motionBlur*` (`src/skygfx.h:453-457`, defaults `config.cpp` e.g. `motionBlurStrength=0.4` at `config.cpp:1632`) | n/a (config struct) | `DrawMotionBlur` gates, `DrawVelocityBuffer` gate |
| `MotionBlur_Burnout` shader (`MotionBlur_Burnout.hlsl` → `IDR_MOTIONBLUR_BURNOUT`=140, `resources/Resource.rc:50`) | `CreateShaders()` / `postfx.cpp` initialise, embedded CSO | never released (static shader) | `DrawMotionBlur` via `overrideIm2dPixelShader` |
| `g_velocityTex` (A8R8G8B8 RT, `D3DPOOL_DEFAULT`) + `g_velocitySurf` | `DrawVelocityBuffer` (`postfx_temporal.cpp:551`, creates at `:605-611`) | `ReleaseVelocityBufferResources` (`postfx_temporal.cpp:108`, called `postfx.cpp:263`) + `ReleaseDefaultPoolResources` counts it (`s_resetRel.vel` `postfx.cpp:173`) | SMAA temporal/edge, SSAO overhaul, `DrawMotionBlur` s1 bind (`:1141-1142`) |
| `g_velocityFrameValid` flag | `DrawVelocityBuffer` sets at `:874`, cleared `:559`/`:121` | reset in `ReleaseVelocityBufferResources` (`:117`) | `DrawMotionBlur` `:1141`, SMAA `:664`, SSAO binds on pointer alone |
| Neutral 1x1 velocity dummy `s_neutralVelTex` | `GetNeutralVelocityTex` (used when `!velocityValid`) | `ReleaseVelocityBufferResources` (`:114`) | `DrawMotionBlur` fallback bind `:1142` |
| Depth tex for s2 (`g_ssaoDepthTex` alias or `GetDepthFallbackTex()`) | SSAO/INTZ path / fallback | managed elsewhere | `DrawMotionBlur` `:1081`, `DepthHook_Suspend/Restore` `:1160-1282` |
| `pRasterFrontBuffer` (s0) | RW game raster (re-synced via `UpdateFrontBuffer()` `:1095`) | not owned here | `DrawMotionBlur` s0 bind `:1132` |
| PS constants c0-c5, sampler slots s1/s2, render states | snapshot before draw, replayed on exit | restored every exit incl. SEH (`:1128-1129`, `:1297-1316`) | `DrawMotionBlur` only |

`DrawMotionBlur` entry: `postfx_temporal.cpp:881` (`CPostEffects::DrawMotionBlur(void)`).
Call site gating: `ColourFilter_switch` dispatch (F10 legacyFaithful head gate at `postfx_temporal.cpp:890-894`).

## 2. Receipts — `[MBOut]` (motion-blur output)

Bounded receipts, one line per `dbglog_throttle("mb_out")` window, no readback, no state change.

**drew=0 early-out skips** (`postfx_temporal.cpp`):
- `speed_ramp_low` — `speedRamp < 0.002f` (`:1021-1025`). Static camera / first frame → zero blur.
- `strength_deadzone` — `effectiveStrength < 1e-4f` (`:1070-1074`). `effectiveStrength = cfgStrength * speedRamp * nativeScale` (`:1059`).
- `no_depth_tex` — neither `g_ssaoDepthTex` nor fallback available (`:1081-1086`). Pass skipped before touching front buffer / state.

**drew=1 draw receipt** (`postfx_temporal.cpp:1340-1349`):
`[MBOut] drew=1 ok=%d velValid=%d velFrame=%d velTex=%p prevDepth=%d depth=%s s0=%p(%dx%d) w=%d h=%d strength=%.4f camTerm=%.4f fullF=%.2f radial=%.2f speedF=%.2f fb=%.3fx%.3f maxBlurPx=%.0f rawPx=%.2f camPx=%.2f`
- `ok` = SEH draw completion (`mbDrawOk`, `:1277`, `:1287`)
- `velValid`/`velFrame`/`velTex` = velocity buffer validity (`:1141`, `:1342-1344`)
- `prevDepth`/`depth` = `g_prevDepthValid` vs `intz`/`fallback` (`:1344`)
- `s0` = front-buffer ptr + dims (`:1345-1347`)
- `strength` = `effectiveStrength` (`:1059`)
- `camTerm`/`camRawPx`/`camPx` = pixel-space camera blur term, capped at `kMBMaxBlurPx=32` (`:1220-1227`, `:1239-1241`)
- `fb` = screen/front-buffer UV scale (front buffer 2048x2048 vs camera 1920x1080) (`:1222-1224`)

The IV preset run (09:55-10:01) logs show `drew=1` frames with `lin=259.23/s`, `fullF=1.00`, `strength=0.007` → heavy camera blur despite low knob (carried from `whiteout-timeline.md` / `free-motion-blur-threshold-analysis.md`).

## 3. Remaining-analysis findings (viscosity / thresholds)

Carried into this lane as subsystem findings (docs-only, no code edits):

### F1 — Early-out thresholds too permissive
`postfx_temporal.cpp:1021` (`speedRamp < 0.002f`) and `:1070` (`effectiveStrength < 1e-4f`) are very low. Default `motionBlurStrength=0.4`, speedRamp saturates at 1.0, so even walking-speed camera (`speedRamp≈0.5`) gives `effectiveStrength≈0.2`, far above `1e-4f`. Result: sub-pixel blur passes still fire (UpdateFrontBuffer copy + fullscreen quad) with no visible contribution.

Likely fixes (docs-only candidates):
- Raise `speed_ramp_low` deadzone (e.g. `0.05f`) to suppress creep/walk blur.
- Add a total-blur-length early-out: compute `blurAmountPx` before drawing, skip if `< 0.5` px (matches shader own early-out).
- Add mid-strength deadzone `effectiveStrength < 0.01f` (~3 px at 1080p with 0.4 strength × 2.0 speedFactor).

### F2 — maxBlurUV anisotropy (width-only clamp)
`MotionBlur_Burnout.hlsl` samples/clamp use `maxBlurUV = maxBlurPx / screenW` (width-based only). Vertical pixel length uses `screenH`, so vertical motion is clamped at the wrong scale when aspect ≠ 1.0 → anisotropic blur. Candidates: per-axis `maxBlurUVX`/`maxBlurUVY`, or clamp in pixel space (`dirPx` length to `maxBlurPx`, convert back via UV).

### F3 — Strength-to-pixel scaling already landed
`c2` camera term now uploads `camBlurPx / screenW` (`:1220-1222`) and `c3.w` keeps the pixel cap `kMBMaxBlurPx=32` (`:1239-1241`), so blur scales linearly with strength knob from 0.5 px up to cap. This addresses the saturation issue noted earlier (0.4 default was already saturated).

## 4. Likely fixes (ordered, docs-only)

1. **Raise early-out deadzones** (`postfx_temporal.cpp:1021`, `:1070`) — cheapest, removes invisible passes.
2. **Total-blur-length early-out** — compute `min(rawPx, kMBMaxBlurPx)` before `UpdateFrontBuffer()` copy; skip if `< 0.5 px`.
3. **Isotropic pixel-space clamp** in `MotionBlur_Burnout.hlsl` (per-axis UV or pixel-space clamp) — fixes vertical/horizontal asymmetry.
4. **Tighten `nativeSpeedFx` floor** — `nativeScale` floor 0.25 (`:1046`) never fully offsets native SpeedFX trail; consider lowering floor or gating.

None implemented — docs only.

## 5. Leak / refcount / fault-cleanup hardening pass (docs-only; validate none)

Scope: motion-blur path `postfx_temporal.cpp` (`DrawMotionBlur` `:881-1350`) + velocity-buffer release (`ReleaseVelocityBufferResources` `:108-122`, called `postfx.cpp:263`) + neutral dummy `s_neutralVelTex`.

Findings from the prior hardening lane (`docs/reports/leak-audit-postfx-pipe-atmos-temporal.md` §4, second pass): all `[MBOut]` receipt lines/throttles are verbatim and preserved; the following hardening is already present in `postfx_temporal.cpp`:

| Hardening item | Location | Status |
|---|---|---|
| Null `config` guard before `config->motionBlurEnable` | `:897` (head gate unchanged) | present |
| PS c0-c5 snapshot + rw-writer replay on every exit | `:1128-1129` save, `:1313-1316` replay (incl. SEH path) | present |
| Sampler s1/s2 per-slot capture flags (`mbS1*/mbS2*`) | `:1113-1124` capture, `:1302-1309` replay | present |
| `depthSuspended` `volatile`; `mbDrawOk` `volatile` | `:1149-1152` | present |
| SEH `__try/__except` clears `overrideIm2dPixelShader` on fault (`:1286`) and rebalances `DepthHook_Suspend/Restore` (`:1289-1293`) | `:1285-1294` | present |
| Texture stages s1/s2 unbound + sampler states replayed on every exit | `:1297-1309` | present |
| Render states + ImmediateMode states restored on every exit | `:1319-1331` | present |
| `UpdateFrontBuffer()` re-sync after draw | `:1334` | present |
| `ReleaseVelocityBufferResources` releases `g_velocityTex`/surf/`s_neutralVelTex`, clears `g_velocityFrameValid`, runs `ReleasePrevDepthStaging` | `:108-122` | present |
| `s_resetRel.vel` counts `g_velocityTex` at reset | `postfx.cpp:173` | present |

**Leak / refcount / fault-cleanup validation: none.** No outstanding leak, refcount imbalance, or unbalanced fault-cleanup path was found in the motion-blur or velocity-buffer path in the current tree. Latent items noted (do not change): `ReleaseVelocityBufferResources` left `g_velocityFrameValid` true across reset historically — already fixed (`:117`); SMAA edge/SSAO bind `g_velocityTex` on pointer alone rather than `g_velocityFrameValid` (outside motion-blur scope, out of lane).

Receipts/caps/throttles unchanged in the healthy path; changes (none) would only trigger on capture/bind/create failures, SEH paths, NaN/Inf inputs, or device-reset invalidation — consistent with the hardening lane's contract.

## 6. Evidence index

| File | Lines | Evidence |
|---|---|---|
| `src/render/postfx_temporal.cpp` | `881-1350` | `DrawMotionBlur` body: gates, speed tracking, early-outs `[MBOut]`, s0/s1/s2 binds, c0-c5 uploads, `__try/__except`, cleanup, `[MBOut] drew=1` receipt |
| `src/render/postfx_temporal.cpp` | `935-939` | `kLinVelDead=2.0f`, `kLinVelFull=12.0f`, `kAngVelDead=0.10f`, `kAngVelFull=1.0f`, `kMBMaxBlurPx=32.0f` |
| `src/render/postfx_temporal.cpp` | `1059`, `1220-1227`, `1239-1241` | `effectiveStrength` formula; pixel-space camera term `camBlurPx`/`camTermUV`; `maxBlurPx` cap `c3.w` |
| `src/render/postfx_temporal.cpp` | `108-122` | `ReleaseVelocityBufferResources` (tex/surf/neutral/flag/staging) |
| `src/render/postfx.cpp` | `137-294` | `ReleaseDefaultPoolResources`, `s_resetRel.vel` count `:173`, calls `ReleaseVelocityBufferResources` `:263` |
| `src/skygfx.h` | `453-457`, `1161`, `1410` | config fields; `DrawMotionBlur` decl; `MotionBlur_Burnout` extern |
| `resources/Resource.rc` | `50` | `IDR_MOTIONBLUR_BURNOUT`=140 CSO embed |
| `config.cpp` | `1632` (per threshold analysis doc) | `motionBlurStrength=0.4` default |
| `docs/reports/free-motion-blur-threshold-analysis.md` | `4-39` | Prior viscosity/anisotropy findings carried into this lane |
| `docs/reports/leak-audit-postfx-pipe-atmos-temporal.md` | `82-130`, `175-179` | Motion-blur + velocity-buffer hardening findings and second-pass items |
| `docs/reports/next-run-probe-checklist.md` | `63`, `135` | `[MBOut]` receipt tag verification (`[V]`), `postfx_temporal.cpp:932`, `:981`, `:993`, `:1203` |

## 7. Status

Docs complete. No code edits, no builds, no paid model calls. Hardening pass documented as already applied; leak/refcount/fault-cleanup validation returned none.

---

Fix type: docs | Duration: Thu Dec 24 11:18:55 UTC 2026 - Thu Dec 24 11:21:25 UTC 2026 | Files: docs/reports/free-motion-blur-remaining-analysis.md
