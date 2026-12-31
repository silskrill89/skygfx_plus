# PostFX per-pass perf audit — temporal + FX-pass lane

Date: 2026-12-26. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Write scope honored: `src/render/postfx_temporal.cpp`, `src/render/postfx_fx_passes.cpp`, this file only.
Build: **not run** (orchestrator builds; `fast_build.py` forbidden while `gta_sa` may run) — changes are
compile-reviewed only, MSVC C++ / C2712-safe (no new `__try`, no C++ objects added to SEH functions).

## Evidence (fresh run)

- Log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, session **02:14:04–02:15:39**, 6,457 lines /
  94.8 s (**quiet-window check: 68 lines/s, `seqLines=0`, no flood tag, zero `[ERROR]`/`[WARN]`**).
  `PERF [` lines: **0** (profiler off, ring not persisted in this build) → no CPU ms available;
  `[PostFX-REPORT]` frame deltas are the only fps source.
- **FPS timeline (from `[PostFX-REPORT]`)**: 156–212 fps 02:14:23–02:14:35 → dip 50–63
  02:14:37–39 → **collapse at 02:14:43.869–936 (25 fps) → 5–9 fps 02:14:50–02:15:33 → 10–14 fps
  at exit**. The collapse timestamp is exactly the frame where the depth prepass published
  `g_ssaoDepthTex`: `[PostFX] DrawVelocityBuffer: texture created 1920x1080` (log :2754),
  `DrawSSAO_Overhaul ENTER` (:2755), first `DrawHeightFog n=1/64` (:2788), first `DrawGodRays`
  (:2824), first `DrawIVGrade` (:2785), first `DrawMotionBlur` (:2853) — i.e. the whole
  depth-dependent postfx chain switched on in one frame. My lane owns velocity/prev-depth/motion-blur
  of that set; SSAO-overhaul / heightfog / godrays / IVGrade / radiosity are other lanes.
- `[BloomInfo] cutscene=1 … preP99=0.992 preClip=12.5% passRuns=0` (:1206) and
  `[Tonemap] cutscene exposure clamp: sceneExp 1.500 -> 1.000` (:1241) — cutscene whiteout,
  upstream of bloom (relayed under "Cutscene findings" below).

## Change 1 — `postfx_temporal.cpp`: DrawMotionBlur sub-pixel bound skip (the measurable win)

**Before (fresh log receipts):** every moving frame drew the full pass:

```
:3746 [MBOut] drew=1 ok=1 velValid=1 … strength=0.0015 camTerm=0.0013 … rawPx=0.03 camPx=0.03
```

(also :4322, :4892, :5507, :6193 — identical). That draw cost, per frame: a leading
`UpdateFrontBuffer()` (2048² copy / coalesce), ImmediateMode + raw-geom save/set/restore
(~50 D3D state calls), 9 `GetSamplerState` + `GetPixelShaderConstantF`, depth-hook suspend/restore,
a fullscreen 1920x1080 9-tap PS, and a trailing `UpdateFrontBuffer()` — for a camera term of
**0.03 px** plus a velocity term of 0.048 px.

**Why skipping is pixel-identical (proof):** `shaders/ps/MotionBlur_Burnout.hlsl:190` early-outs
every pixel when `blurAmountPx < 0.5` and returns the untouched s0 sample — the pass then writes
the frame back over itself. All shader weights (`lensW`, `focalW`, `depthW`, `:156/:167`) are ≤ 1
and the maxSamples UV cap (`:158`) only reduces the amount, so the CPU-side bound

```
boundPx = kMBMaxBlurPx * effectiveStrength            (velocity half; shader clamps |v| to
                                                       maxBlurPx/screenW at :107-108, or the
                                                       1x1 neutral dummy has B=0)
        + camBlurPx * cfgSpeedFactor                  (camera half; c2.x*c0.w*screenW at :133)
```

is a strict upper bound. Live INI: `32*0.0015 + 0.03 = 0.078 px < 0.5` → every drawn frame of this
run was a provable no-op. Failure mode is fail-open: if the neutral velocity dummy cannot be
created (s1 unbound, undefined 8-bit read) the bound falls back to the 8-bit maximum
(`strength*w` ≥ 0.5 px) and the pass conservatively draws.

**Change:** new throttled early-out `reason=subpixel_bound` after the existing deadzone gate and
**before** `UpdateFrontBuffer()` / any state work; `RefreshSSAODepthAlias()` moved from the
function head (it ran on disabled/paused/deadzone frames too) down to the first
`g_ssaoDepthTex` consumer — safe because `DrawVelocityBuffer()` refreshes the alias
unconditionally at the top of `ColourFilter_switch` (`postfx_colourfilter_switch.cpp:119` →
`postfx_temporal.cpp` head of `DrawVelocityBuffer`), before this call site. `velocityValid` is now
computed once (`mbVelValid`) and reused at the s1 bind (nothing between the two sites mutates the
globals).

**Expected post-fix receipts** (verify after orchestrator rebuild):
`[MBOut] drew=0 reason=subpixel_bound velValid=1 w=1920 h=1080 strength=0.0015 boundPx=0.078 camPx=0.030 velPx=0.048`
while moving; `reason=strength_deadzone` / `reason=speed_ramp_low` unchanged when idle.
`[PostFX] DrawMotionBlur:` mb_draw receipt still fires (throttled) above the new gate.

**Visual-evidence cross-check:** `[WfStage]` set 1 (:2798-2799) — `stage=ivgrade p99=0.477
mean=0.294` → `stage=motionblur p99=0.477 mean=0.294`: the motionblur stage produced **zero
measurable delta** on the sampled frame. No `drew=1` frame in this run exceeds 0.078 px of blur,
so no receipt or stage sample contradicts the skip.

## Change 2 — `postfx_fx_passes.cpp`: audited, **no code change**

- **SunShafts/DOF off → skip cleanly, verified in log:** `[PF] FX pre-tonemap group:
  SunShafts->DOF->Bloom (gates: 0/0/1)` (:1209, :1775, :2766, :3710, :4299, :4875, :5483, :6174).
  Both functions return on the config key (`postfx_fx_passes.cpp:500`, `:586`) before any RT,
  front-buffer sync, sampler capture or state write; `FxLoadShaders()` (`postfx_newfx.cpp:95`) is a
  one-shot latch (`s_fxLoadTried`) so the pre-gate call costs one branch per frame — not worth
  reordering (reordering would risk the `s_fx.*` handle checks that depend on it).
- **No per-frame allocation/locking in this file:** `FxPassToRT`/`FxFramePass` are stack-only;
  `FxEnsureDofRTs`/`FxCreateRT` are lazy one-shots; the only `LockRect` in the temporal lane is the
  one-shot 1x1 neutral velocity texel (`postfx_temporal.cpp` `GetNeutralVelocityTex`).
- **`__try`/restore audit — balanced, no leaks:**
  - `FxPassToRT`: pass-body `__try/__except` + SEH-fenced restore block; `oldRT`/`oldDS` released
    on every path including fault (`:277-278`); `FxSaveDepthState` pre-seeded before the first
    `__try`, `FxRestoreDepthState` runs last on the fault path too; sampler/blend/scissor/viewport
    replays are capture-flagged. ✔
  - `FxFramePass`: same shape, RT probe `AddRef` released immediately (`:333`); restore block
    SEH-fenced; depth restore last. ✔
  - `DrawDOF`: `DepthHook_Suspend/Restore` pair brackets only the self-fencing `FxPassToRT` call
    (`:678-681`) — balanced on both normal and fault return. No `__try` added here (the focal-plane
    lambda would trip MSVC C2712). ✔
  - `DrawSunShafts`: exposure/density/decay already finite-clamped (`:529-554`); no depth hook. ✔
- **Bounds:** bloom/godrays/radiosity live outside this lane's files — receipts show bloom = 4-pass
  chain `extract 960x540 → downsample → upsample → composite` (:2774-2777) with
  `threshold=1.25 intensity=0.50 quality=2`, radiosity `mode=1 int=35 limit=120 passes=2`
  (:2805) — flagged for the bloom/radiosity lanes, not touched here.

## Change 3 — temporal lane: passes left alone (consumer-gated, genuinely consumed)

- `DrawVelocityBuffer` (fullscreen 1080p + INTZ/prev-depth sample + full state churn/frame) and
  `CopyDepthToPrev` (fullscreen 1080p R32F copy/frame) **cannot be skipped in this config**:
  `[SMAAHist] pass3 vel=250C83A8 prevDepth=1FE8DA58` (:3617+) and `[SMAA] velocity: vel=…`
  (:3754, :4330, :4900, :5515, :6204) prove SMAA-temporal reads both; SSAO-temporal too
  (`ssao=1`, `DrawSSAO_Overhaul composite`). Skipping would change reprojection behaviour (visual
  change) → out of "preserve visual output" budget. Their CPU cost is already measured by the
  existing `PERF [Velocity]`/`PERF [CopyDepth]` scopes (CPU-only, profiler off in this run).
- `CopyNormalToPrev`: half-res `StretchRect`, gated on SSAO history — kept.
- Fault/leak audit of `CopyDepthToPrev`/`DrawVelocityBuffer`: RT/DS saves released on all paths
  (incl. fault), `DepthHook_Suspend/Restore` paired in both `__try` and `__except`,
  `g_inGuardedIm2DPass` saved/restored outside the fence, PS-constant + sampler snapshots
  replayed with capture flags — **balanced, no change needed**.

## Cutscene findings relay (read-only — lane 9 `docs/reports/visual-issues-02h14.md`)

None of the whiteout/veil causes are inside my two files; recording exact sites + proposed
minimal fixes for orchestrator dispatch:

- **F1 Critical — cutscene whiteout.** `src/render/postfx_colourfilter_modern.cpp:311-313`
  (`if(isCutscene && sceneExposure > 1.0f) sceneExposure = 1.0f;`, flag `CCutsceneMgr__ms_running`
  at `:235`) already fires — log `:1241 [Tonemap] cutscene exposure clamp: sceneExp 1.500 ->
  1.000` — yet `:1206 [BloomInfo] preP99=0.992 preClip=12.5% passRuns=0` proves the frame is still
  clipped **after** the clamp, i.e. exposure=1.0 is not the fix point. **Proposed minimal fix
  (other lane):** make the clamp clip-driven using the already-sampled `BloomInfo` stats
  (`postfx_wfreceipt.cpp`): while `isCutscene && preClip > 2%` scale `sceneExposure` down
  (e.g. `sceneExposure *= 0.5f` per frame, floor ~0.4) instead of the flat 1.0 cap; secondarily
  gate IVGrade `exposure=1.04 gamma=0.78` (`postfx_ivgrade_draw.cpp`, DrawIVGrade receipt
  `:2785`) when `isCutscene`. Reconcile with `docs/reports/cutscene-whiteout-lightfix.md`.
- **F2 High — gray veil frame (`tRZ3k0Nwpk` 02:14:38).** `DrawHeightFog enter` logged
  `:1252 @02:14:23.307` **during the cutscene** (`cutscene=1` on the adjacent `:1195-1206`
  receipts). Definition: `src/render/postfx_atmos.cpp:115 DrawHeightFog(void)`. **Proposed
  minimal fix (other lane):** head gate `if(CCutsceneMgr__ms_running) return;` — the same flag
  `postfx_colourfilter_modern.cpp:235` already uses — with a one-shot receipt; capture a 2-frame
  pair around 02:14:38 first to rule out a benign letterbox crossfade (lane 9 recommendation 4).
- **F4/F5** (cutscene `cube=0 sky=(1,1,1)`, glass opacity) — vehiclePipe/envmap lane, unchanged.
- **My files × cutscene:** `DrawMotionBlur`/`DrawVelocityBuffer` have no cutscene gate but
  contribute nothing to F1/F2 (blur only removes detail; velocity early-outs during the cutscene —
  `g_ssaoDepthTex` was NULL until 02:14:43.869, log `:1269`); sunshafts/DOF are off. No cutscene
  edit made here.

## Validation

| Check | Result |
|---|---|
| `fast_build.py` | **skipped** (orchestrator builds; gta_sa may run) |
| Sub-pixel bound vs shader early-out math | verified against `MotionBlur_Burnout.hlsl:95-191` (bound is strict; fail-open on unbound s1) |
| `__try`/restore/refcount balance, both files | audited — balanced (details above) |
| Per-frame alloc/lock scan, both files | none (one-shot neutral tex only) |
| Receipts used | `[MBOut]` ×6, `[PostFX] DrawMotionBlur/DrawVelocityBuffer`, `[PF]` gates ×8, `[WfStage]` ×2 sets, `[PostFX-REPORT]` ×72 (fps), `[BloomInfo]`, `[SMAAHist]`, `[SMAA] velocity`, `[LogVol]` quiet-window |
| Post-fix verification | after rebuild expect `[MBOut] drew=0 reason=subpixel_bound boundPx≈0.078` while moving |

Fix type: perf | Duration: 2026-12-26 02:14–02:38 UTC | Files: src/render/postfx_temporal.cpp, src/render/postfx_fx_passes.cpp (audit only), docs/reports/perf-postfx-passes.md
