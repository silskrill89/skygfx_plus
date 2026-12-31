# Leak / backend hardening audit — pipeline_shaders / pipeline_lights / pipeline_transform / pipeline_ambient

Date: 2026-12-24 (07:37–07:39 UTC)
Scope: `src/render/pipeline_shaders.cpp`, `src/render/pipeline_lights.cpp`,
`src/render/pipeline_transform.cpp`, `src/render/pipeline_ambient.cpp` only
(+ this report). Quiet-window rule respected: no other files touched.
Result: **hardening guards added in all four files; default/legacyFaithful paths bit-identical; build green.**

## 1. Audit matrix

| Area | Verification | Verdict |
|------|--------------|---------|
| **Shader handle lifecycle / reset release** | `ReleaseOwnedShaders()` Releases (COM) then NULLs every slot recorded by `ownPS`/`ownVS`; `EnsureShaderDeviceCurrent()` compares live `d3d9device` to `s_shaderDevice`, releases + clears `shadersCreated` + reloads on change; `s_inCreateShaders` re-entrancy latch; `s_shaderDevice` set before reload so recursion is impossible. `CreateShaders` re-records slots on every run (`s_ownedShaderCount = 0` first). | Clean except **S1 (fixed)**, **S2 (fixed)**, **S3 (fixed)** |
| **Device identity** | Pointer compare only: a re-created `IDirect3DDevice9` can land at the same heap address, so `dev == s_shaderDevice` would keep stale shader COM handles. | **S1 (fixed)** |
| **NULL / failed CreateShaders** | `FindResource`/`LoadResource`/`RwD3D9Create*Shader` results all checked, handle left NULL, `[PipeShaders] null` + `[ShaderTime]` receipts preserved. However `RwD3D9Create*Shader` derefs `d3d9device` (0x7FAC60 / 0x7FACC0) — a NULL device at create time faults inside RW; and a no-device run latched `shadersCreated=true` forever. | **S2 (fixed)** |
| **Owned-slot table** | `kMaxOwnedShaders = 128` vs ~78 `ownPS`/`ownVS` calls today; overflow was a silent drop (a dropped slot's handle is never Released on reload = COM leak). | **S3 (fixed)** |
| **Reload receipt / cache invalidation** | `g_shaderTime` totals were session-cumulative across a reload; `s_shaderDevice`/`shadersCreated` reset on device change. `LogShaderVariantBind` row table statically capped at 128 with bounds check. | **S4 (fixed)** |
| **External shader owners (residual)** | `main_grass.cpp:296` (`grassPixelShader`) and `neoCarpipe.cpp:67,84` (`vertexShaderPass1/2`) create shader handles outside this TU's owned table; they are not released/reloaded on device re-create. Out of write scope — flagged below. | Residual note |
| **Light block upload — null** | `pipeUploadLightCore` guards NULL light, NULL frame; `pipeUploadMatCol` did **not** guard a NULL material (deref `m->color`). | **L1 (fixed)** |
| **Light block upload — LTM/bounds** | `RwFrameGetLTM(lf)` was dereferenced through `RwMatrixGetAt` with no NULL check. Register location `loc` was unvalidated (out-of-range writes are silent RW/D3D errors). | **L2, L4 (fixed)** |
| **Light block upload — finite/NaN** | Colour: NaN→0, clamp [0,16]; direction: NaN→0, clamp [-16,16]; `anyNaN/anyZero` receipt computed on raw values; `[PipeLightsFix]` one-shot. Local matrix (`pipeUploadLightDirectionLocal`) was not checked: a NaN transform poisoned the direction before sanitize turned it to 0 (zero specular). | **L3 (fixed)** |
| **Light block upload — constant cache** | All uploads go through `pipeUploadConst` → `RwD3D9Set*ShaderConstant` (RW cache) with a 4-float local buffer; zero core is a static zero vector; no stored pointers, no heap. | Clean |
| **Transforms — null** | `RwToD3DMatrix`/`MakeProjectionMatrix`/`pipeGetComposedTransformMatrix` (atomic/frame/world) guarded; `pipeGetLeedsEnvMapMatrix` guarded atomic but not `out`; `pipeGetCameraTransformMatrix`, `pipeGetWorldMatrix`, `_rwD3D9VSGetComposedTransformMatrix` had no `out`/`dst` guard. | **T1 (fixed)** |
| **Transforms — normalization / bad matrix** | `MakeProjectionMatrix` range-guarded (`near/far` NaN and near==far) but `recipViewWindow` could be NaN/0. Leeds pitch-kill `RwV3dNormalize` zero fallback exists; `RwMatrixInvert` failure falls back to identity. `pipeGetComposedTransformMatrix` only *logged* a bad WVP — it still uploaded NaN view/proj/world/LTM and the NaN product; Leeds cached view had the same log-only gap. | **T2, T3, T4 (fixed)** |
| **Transforms — transpose cache** | `sameMatrixBits` memcmp (conservative), bit-keyed, output bit-identical on hit; no device-owned state; cache keyed on repaired `projSrc` copy (RW global never mutated). | Sound |
| **Ambient — frozen latch / frame key** | Freeze per game frame keyed on `CTimer::m_snTimeInMilliseconds` (0xB7CB84, fixed exe address — no SEH fence needed, verified inside image); roll folds previous tick max, `accum` is sanitized (`SanitizeGameAmbChannel`, NaN/neg→0, cap 1.5), own ped-override writes excluded via `chars_PedAmbientOverrideWritten()`, dip-hold `lowStreak` survives. Only gap: a game clock regression (CTimer reset at load/new game) carried `lowStreak` into the new timeline. | **A3 (fixed)** |
| **Ambient — finite/NaN** | `LiftAmbientToFloor` gate `floorLum <= 0` is false for NaN → NaN floor propagated through `[Ambient]` (stage 4 used `config->ambientFloor` directly). `CCoronas__LightsMult` gate `> 0` lets `+Inf` through (`0*Inf = NaN`); timecycle ambient was never finite-checked, and the night-ceiling `k = skyL/ambL` turns NaN ambient into NaN k (NaN ambient reaches c4/c24). | **A1, A2, A4 (fixed)** |
| **Ambient — receipts / default path** | `[AmbChain]`, `[AmbFrozen]` (32 cap), `[PBR-Ambient]` (1 s/changed), `[PBR-Ambient] src` (2 s) all preserved byte-for-byte; new guards fire only on non-finite/degenerate input (one-shot bounded tags `[AmbFix]`, `[PipeXf]`, `[PipeLightsFix]`, `[PipeShaders]`). legacyFaithful overrides in `main_config.cpp` untouched; no config default changed. | Preserved |
| **SEH / leaks / unrestored state** | No `new`/`malloc`/D3D textures/RTs in these four TUs; all state is file-static POD. No D3D render state modified. SEH fences not required: the only raw address reads are fixed exe globals inside the image (`0xB7CB84`, matrix globals), all pointer derefs are now NULL-guarded; no C++ unwinding across any fault point. | No leaks |

## 2. Findings and fixes

### pipeline_shaders.cpp

**S1 — device re-created at the same address kept stale shader handles (provable, fixed)**
`EnsureShaderDeviceCurrent` treated `dev == s_shaderDevice` as proof of same device. A lost device window (`d3d9device == NULL`) followed by a re-creation at the same heap address kept dead COM shader pointers bound (black buildings / shadow blobs / white frames).
Fix: `s_deviceLost` is set whenever a device was seen and `d3d9device` is then observed NULL; the next non-NULL observation takes the release+reload path even if the pointer equals `s_shaderDevice` (`:240-273`). First adoption and steady-state path unchanged (one flag test).

**S2 — CreateShaders with no D3D9 device faulted inside RW and latched forever (fixed)**
`RwD3D9CreatePixelShader/VertexShader` (0x7FACC0 / 0x7FAC60) read `d3d9device` and call its vtable; a NULL device at create time faulted. `makePS`/`makeVS` now leave the handle NULL and log once (`makePS_nodev` / `makeVS_nodev`) without calling RW; `CreateShaders` no longer sets `shadersCreated` when `d3d9device == NULL` (`s_retryPending`), and the next non-NULL device observation retries once. Normal init path (device present) is identical.

**S3 — owned-slot overflow was a silent untracked handle (fixed)**
`OwnShaderSlot` returned silently at 128 slots, leaving that handle never Released on reload (COM leak). Now emits a one-shot `WARNING: OwnShaderSlot full ...` receipt (128 > ~78 loads today; no behavior change).

**S4 — `[ShaderTime]` receipt was cumulative across reloads (fixed)**
`CreateShaders` now zeroes `g_shaderTime` at start so a device-reload receipt reports that run's created/failed/total/max (first run unchanged, stats start at zero).

### pipeline_lights.cpp

**L1 — `pipeUploadMatCol` dereferenced a NULL material (fixed)**
`m->color` was read whenever `rpGEOMETRYMODULATEMATERIALCOLOR` was set, with no `m` check. Now uploads white when `m == NULL` (`:227-241`).

**L2 — `pipeUploadLightCore` dereferenced a NULL LTM (fixed)**
`RpLightGetFrame` was guarded, `RwFrameGetLTM(lf)` was not; `RwMatrixGetAt(NULL)` faulted. Now zero-uploads like a NULL frame (`:186-190`).

**L3 — non-finite local light matrix poisoned the direction (fixed)**
`pipeUploadLightDirectionLocal` transformed `at` by an unchecked `local` matrix; NaN was then zeroed by the direction sanitize, i.e. silent zero specular. `pipeLightMatrixFinite()` now rejects a non-finite local matrix and falls back to the raw `at` vector (one-shot `[PipeLightsFix] local matrix non-finite` receipt, counted in `s_plFixedTotal`). Sane matrices pass bit-identically.

**L4 — unvalidated register location (fixed)**
`pipeUploadConst`/`pipeUploadMatCol` now bound `loc` to `[0,255]` with a one-shot `[PipeLightsFix] out-of-range ...` receipt; all shipped call sites use fixed valid registers.

### pipeline_transform.cpp

**T1 — missing NULL output guards (fixed)**
Added `if(!transformMatrix) return;` in `_rwD3D9VSGetComposedTransformMatrix`, `if(!out) return;` in `pipeGetComposedTransformMatrix`, `pipeGetCameraTransformMatrix`, `pipeGetWorldMatrix`, `pipeGetLeedsEnvMapMatrix` (atomic/frame/LTM checks kept).

**T2 — `MakeProjectionMatrix` non-finite/zero view-window reciprocal (fixed)**
`recipViewWindow.x/y` are now finite-tested (and non-zero) with per-axis 1.0 fallback; valid path bit-identical (`:97-104`).

**T3 — bad driver/world/leeds matrices were logged but still uploaded (fixed)**
- world LTM: non-finite `pipeWorldMat` → identity (one-shot `[PipeXf] world LTM non-finite`, also protects `pipeGetWorldMatrix`).
- driver view / driver projection: non-finite source → identity in the transpose cache (cached on raw bits, so bad frames do not re-transpose per atomic) (`pipexf_view_bad` / `pipexf_proj_bad`).
- composed WVP: non-finite product (overflow) → repeat the last finite WVP, or identity before the first good one (`pipexf_wvp_fallback`). The existing `[PipeXf] WVP bad` and `[WVP]`/`[WVPCache]`/`[CamSwap]`/`[CamInfo]` receipts are unchanged and still log the raw values.
- leeds cached view: non-finite invert result → identity + `invFailed=1`, feeding the existing `[PipeXf] leeds env bad` receipt.

Default path: all gates are ordered finite compares over 16 floats; finite matrices take the exact original arithmetic.

### pipeline_ambient.cpp

**A1 — NaN `ambientFloor` turned the floor lift into NaN (fixed)**
`if(floorLum <= 0.0f) return;` is false for NaN, so `config->ambientFloor = NaN` produced NaN ambient. Gate is now `!(floorLum > 0.0f) || !(floorLum <= 1e6f)` (NaN-safe + bounded).

**A2 — stage-1 multiplier/timecycle NaN (fixed)**
`CCoronas__LightsMult` gate is now finite-bounded (`> 0 && <= 1e6`, so `+Inf` and NaN fall back to 1.0). Non-finite timecycle channels become 0 at stage 1, which stage 2 ZeroGuard then raises to the game ambient; one-shot `[AmbFix] non-finite timecycle ambient ...` receipt.

**A3 — game clock regression carried the dip-hold streak (fixed)**
`GameAmbientRollFrame` resets `lowStreak` when the CTimer tick goes backwards (load/new game). Frame key and roll logic otherwise unchanged.

**A4 — final non-finite gate on both chains (fixed)**
`AmbientSanitizeFinal` replaces a non-finite result after stage 4b (`GetTimecycleAmbient`) and after stage 5 (`GetTimecycleAmbientPBR`) with the frame-frozen, already-sanitized game ambient, with a one-shot `[AmbFix] non-finite ambient after ...` receipt. `[AmbChain]` final slot records the sanitized value.

### Residual note (out of write scope)
`src/core/main_grass.cpp` (`grassPixelShader`) and `src/render/neoCarpipe.cpp`
(`vertexShaderPass1/2`) create shader handles on the current device outside
`pipeline_shaders.cpp`'s owned table, so a device re-create (S1 path) leaves
those handles stale while the owned set reloads. They also don't check
`d3d9device` before `RwD3D9Create*Shader`. File owner lane should route them
through `makePS`/`makeVS` (or add them to the owned table). No action taken here.

## 3. Validation

Command (run after edits):

```
python tools/fast_build.py --fastest
```

- Attempt 1: exit 0 — Shaders `0 compiled, 96 up-to-date, 0 failed`; MSBuild
  `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,899,456 bytes)`; Deploy
  `ASI already deployed (2,899,456 bytes - post-build)`.
- Final attempt (exit code captured explicitly): **`EXIT=0`**
  - Shaders: `0 compiled, 96 up-to-date, 0 failed`
  - MSBuild `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,904,576 bytes)`
  - Deployed `E:\games\gtasa_skygfx_plus\skygfx.asi`: **2,904,576 bytes**
  - Errors/warnings mentioning these four TUs: none (grep over full build log empty).
  - (Size differs slightly between the two runs because other lanes are editing
    other TUs in the same tree concurrently; none of the four audited files had
    errors or warnings.)

Files changed: `src/render/pipeline_shaders.cpp`, `src/render/pipeline_lights.cpp`,
`src/render/pipeline_transform.cpp`, `src/render/pipeline_ambient.cpp`,
`docs/reports/leak-audit-pipeline-shaders-lights.md`.

Fix type: hardening | Duration: 2026-12-24T07:37:14Z-2026-12-24T07:39:16Z | Files: src/render/pipeline_shaders.cpp, src/render/pipeline_lights.cpp, src/render/pipeline_transform.cpp, src/render/pipeline_ambient.cpp, docs/reports/leak-audit-pipeline-shaders-lights.md
