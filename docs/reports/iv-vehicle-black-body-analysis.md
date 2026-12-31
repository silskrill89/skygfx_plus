# IV vehicle near-black body (LSPD cruiser) analysis

Lane: docs only. Scope: `docs/reports/iv-vehicle-black-body-analysis.md` only. No code edits, no builds.

## Symptom (latest screenshots 09:56-09:57, build 2,950,656 bytes)
- IV preset (`vehiclePipe=CAR_GTAIV`, `buildingPipe=BUILDING_GTAIV`, `colorFilter=MODERN`): LSPD cruiser body/roof/doors/pillars render near-black.
- Taxi on the same frame renders correctly (white texture + 0.5 halving survives).
- Defect is paint-term starvation on copcarla P1 black-sentinel panels, not a missing texture.

## Owner map
| Area | File | Site | Role |
|---|---|---|---|
| IV draw callback + matCol halving + surfProps restore | `src/render/vehiclePipe.cpp` | `CCustomCarEnvMapPipeline__CustomPipeRenderCB_PS2` `:627-810`, IV branch `:732-810` | owns c19 upload, c20 restore, VehBlack gate `:3727` |
| Env/spec FX pass (sparkle source) | `src/render/vehiclePipe.cpp` | `vehPs2FxPass` `:373-528` | c22/c23 upload from specData/envData |
| CopTrim classification + setupMaterial | `src/render/vehicle_specular.cpp` | `isNearWhiteBodyMaterialWithoutPaintMarker` `:158-175`, `vehiclePipe_setupMaterial` `:476-555` | CopTrim branch (now keeps real ambient/diffuse) |
| Surface rules / paint marker | `brdfLibrary.h` (referenced) | surface classification | BODY vs trim routing |
| Bound-texture size probe (hardening) | `src/render/vehicle_state.cpp` | `vehBoundTextureSize` `:835-862` | SEH-guarded GetTexture/GetType/GetLevelDesc + Release |
| Receipts / dedup tables | `src/render/bld_receipts.cpp`, `vehiclePipe.cpp` | `bldOneShot`, `bldStage0SkipFirst`, `s_vehIvSpanNo` | bounded one-shot/throttle tables |

## Evidence (receipts)
- `[VehBlack] n=... tex='vehiclegrunge256' ... matCol=(0.00,0.00,0.00) base=0.003 c22=(0.250,0.040,1.000,0.000)` (gate `vehiclePipe.cpp:3727`): P1 black sentinel honoured as body paint → out = tex * lit * 0.
- `[VehIV] matIn=(0.000,0.000,0.000,1.000) matOut=(0.000,0.000,0.000)` for `vehiclegrunge256` draws (black P1); taxi `vehiclegeneric256 matIn=(1,1,1,1) matOut=(0.5,0.5,0.5)` healthy.
- `[CopTrim]` (cap 8, `vehiclePipe.cpp:2235` / `vehicle_specular.cpp:125-151`): names near-white non-paint-marker trim draws; current code keeps real surfProps (ambient/diffuse) and specular 0.
- `[VehIVfx]` outlier `c22=(32.000,0.250,0.650,0.450)`, `psC22=(1.000,1.730,0.013,-0.009)` (NaN/Inf near-miss) → sparkle dots.
- `[IVSurfRestore] frame=... amb=... diff=...` (throttled/frame-gated) confirms defense-in-depth surfProps restore in IV branch (`vehiclePipe.cpp:669-689`).

## Root cause (ranked)
1. **Black P1 sentinel as body paint (high)**: `vehEffectiveMatColor`/`vehUploadMatCol` substitute carcols only for BODY paint markers (`VehShaders_ClassifyPaintMarker idx>=0`). Copcarla panels with literal black `(0,0,0)` and no marker keep matCol=0; IV halving `*0.5` leaves 0; frozen IV PS RGB doubling then yields 0. Base term `max(matCol.rgb)=0.003` (<0.01) confirms starvation (`iv-preset-defect-map.md` §2).
2. **env/IBL/base term starvation (medium-high)**: PS env reflection = `c3.x(envEff)*c1.w(shine)*s2*s3`; any term ~0 blacks the panel. Cop body may have envEff≈0 or s3 unbound on dark atlas UV.
3. **Sparkle dots (medium)**: `vehPs2FxPass` uploads c22/c23 directly from `specData`/`envData` (game heap) without finite guard before upload; NaN/Inf leaks as additive sparkles.

## Likely fixes (docs-only, no code edits)
- Guard `ivMatCol` upload: if all RGB components are 0, substitute a minimal floor (e.g. `0.001`) instead of pure zero, preventing black-for-black while staying invisible under white textures.
- Add NaN/Inf sanitization in `vehPs2FxPass` before c22/c23 upload (`fxParams->specularity = vehFiniteOr0(...)` already for shininess/specularity; extend to envXform and specData-derived floats).
- Validate `envData`/`specData` pointer liveness before FX pass (already gated by plugin offset + null check `:414-426`; keep as contract).
- Exclude copcarla P1/P2 black sentinel from flat-black substitution or force cop primary paint colour; extend `[CopPaint]` gate to `vehiclegeneric256`/`vehiclegrunge256`/`vehiclepoldecals128`.
- Green IBL mask/layer bit for cop body pixels if envEff≈0 or s3 NULL.

## Hardening / leak / refcount / fault-cleanup pass
- **Readback buffer overflow**: `vsC19`/`psC19` are `float[8]` (c19+c20 pair) with `GetVertexShaderConstantF(19, vsC19, 2)` (2 registers = 8 floats). Zero-init guarantees safe fallback when calls fail. Preserve zero-init guarantee.
- **SEH fence coverage**: `vehIvFencePre/Draw/Fx` wrapped in `VEH_IV_SEH_FILTER()`; fault logs `[VehIVfault]` and returns. Gap: add a 4th fence for post-draw cleanup (`vehIvFrameTail`/`vehiclePipe_cleanup`) to ensure shaders/textures release even if draw never returns.
- **Refcount safety**: `[VehIVstate]` block (`vehiclePipe.cpp:862-902`) uses `__try`/`__finally` to Release all `IDirect3D*9` acquired via GetVertexShader/GetPixelShader/GetTexture. Verify every exit path (normal, SEH fault, early return from fences) passes through the same release block.
- **vehBoundTextureSize** (`vehicle_state.cpp:835-862`): SEH-guards GetTexture/GetType/GetLevelDesc and always releases AddRef'd base; fault-safe cleanup.
- **Dedup/one-shot tables**: `bldOneShot` (24 slots), `bldStage0SkipFirst` (8 slots), `s_vehIvSpanNo` span index; bounded, zero-init, drop-without-overflow. Add init-time visibility `dbglog` for budgets.
- **Render-state restoration**: `vehiclePipe_cleanup()` unbinds VS/PS, textures s1-s5, disables stage 1, resets sampler 3-5; FX pass restores blend/z/alpha/fog/texture address. All D3D9 state writes go through three layers (rw cache L1, RwD3D9 L2, device L3).
- **c22/c23 (PBR)**: always use `pipeUploadPBR()`; manual upload produces flat/dark output (rubber fix `fcca238`).

## Validation
- Re-run with `postfxDumpDebug=1` and grep `[VehIV]`/`[VehIVpost]`/`[VehIVstate]`/`[IVSurfRestore]`/`[VehIVfx]`/`[VehBlack]`/`[CopTrim]` on cruiser frames.
- Confirm no `[VehIVfault]` lines; confirm base/envEff/shine/mask/layers/ibl/s1/s3 non-null for black panels.
- If `base<0.01` with `matCol=(0,0,0)` → paint sentinel path; if `envEff≈0` or `s3=NULL` → IBL/env bind.

## Files referenced (read-only, no edits)
- `src/render/vehiclePipe.cpp` (IV callback, FX pass, VehBlack gate, surfProps restore)
- `src/render/vehicle_specular.cpp` (CopTrim, setupMaterial, paint substitution)
- `src/render/vehicle_state.cpp` (vehBoundTextureSize, cleanup, dedupe, FX blend)
- `docs/reports/iv-preset-defect-map.md`, `free-iv-vehicle-black-body-analysis.md`, `iv-building-black-analysis.md`, `iv-vehicle-crash-analysis.md`, `cop-cyan-trim-analysis.md`

Fix type: docs  
Duration: 2026-12-24 12:13-12:16 (UTC)  
Files: docs/reports/iv-vehicle-black-body-analysis.md