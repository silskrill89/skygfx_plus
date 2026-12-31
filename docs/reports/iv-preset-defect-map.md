# IV preset defect map — latest IV-preset screenshot defects

Lane: docs only. No code edits or builds. Sources (read-only): `docs/reports/ped-gray-iv-analysis.md`, `docs/reports/iv-building-black-analysis.md`, `docs/reports/iv-vehicle-black-body-analysis.md`, `docs/reports/iv-vehicle-crash-analysis.md`, `docs/reports/cop-cyan-trim-analysis.md`, `docs/reports/cop-cyan-trim-residual.md`, `docs/reports/sparkle-dots-iv-analysis.md`, `docs/reports/free-magenta-wall-iv-analysis.md`, `docs/reports/free-tree-edge-speckle-analysis.md`, `docs/reports/free-iv-preset-defect-map.md`, `docs/reports/leak-audit-coverage-map.md`, `docs/reports/free-leak-audit-coverage-map.md`, hardening reports. Run identity: `[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1`, log window `09:55:55-10:01:23`, build `DrawSMAA-hoist d0886dd+1`, deployed ASI `2,950,656` bytes.

## Ranked defects

| # | Defect | Receipts (latest run) | Owner | Confidence |
|---|--------|------------------------|-------|------------|
| 1 | Flat gray/white ped mannequins | `[CMP2-POST] cop=3 ca2=0 aop=3 aa2=0`, `[SfStage0] why=bound-texture-ignored`, `[PedWhite]`, `[SkinMat]`, `[DefCB] devPS=00000000`, `[PedTex] stage0 mismatch` | `src/core/main_scene.cpp` (`D3D9RenderDefault_DUAL`, `sceneStage0RestoreCanonical`), `src/entities/chars_texture.cpp` (`chars_PedStage0Resync`, `chars_pedStage0ForceCombine`, `chars_PedPostDrawCheck`) | high |
| 2 | Near-black LSPD cruiser body (pillars/trim/black P1 panels) | `[VehBlack] matCol=(0,0,0) base=0.003 c22=(0.250,0.040,1.000,0.000)`, `[CopTrim]`, `[CopPaint]`, `vehiclegrunge256` P1 black sentinel, `[VehIV] matIn=(0,0,0,1) matOut=(0,0,0)` | `src/render/vehiclePipe.cpp` (`[VehBlack]` gate, `vehCopTrimReceipt`, IV branch, `vehPs2FxPass`), `src/render/vehicle_specular.cpp` (`vehiclePipe_setupMaterial`, CopTrim branch), `src/render/vehicle_state.cpp` (`vehBoundTextureSize`) | high |
| 3 | Colored sparkle dots on vehicle/corona surfaces | `[VehIVfx] n= stage=entry\|preDraw\|draw\|postDraw`, `[VehIV] c22=(32.000,0.250,0.650,0.450)` / `psC22=(1.000,1.730,0.013,-0.009)`, `[SpriteDepthFix] CCoronas_exit depth drift`, `[FlushDraw] blend=0 src=5 dst=6 zen=0`, `[SfFlushAdd]`/`[SfFlushAddSum]` forced additive | `src/render/vehiclePipe.cpp` (`vehPs2FxPass`), `src/render/coronaShield.cpp` (CCoronas depth repair), `src/render/spriteFlushShield.cpp` (deferred additive guard) | medium-low |
| 4 | Magenta/pink wall noise (NODEPTH blended walls + deferred-additive sprite leak) | `[WallDepth]` 100% NODEPTH `gen_chrome` 1,285 draws, `[BldTACRoll] gen_chrome tac=1`, `[TexDbMiss] ws_dudelogo`, `[SfConsensus] state=src/dst dev=5/6`, `[SfFlushAddSum] cls=deferred forced=179`, `[SpriteQuad tag=flush70CF20 col=(0,0,0,255)]`, `[BldBlack] pbr @hite material-zero` | `src/render/buildingPipe.cpp` (WallDepth/PBR callback guard, alpha/blend pin), `src/render/spriteflush_consensus.cpp`, `src/render/bld_receipts.cpp` (ring sizing) | high |
| 5 | Tree edge speckle (grid/ring lattice) | `[TreeRoll]` extended fields `fmt/lv/psBind/at/bl/zw/smp`, fixed alpha ref 100 vs leaf alpha mean | `src/render/treeWind.cpp` (alpha ref / mip compensation) | high |
| 6 | Pale-cyan/cream trim patches on LSPD/taxi | `[CopTrim]` (first 8 draws), `[CopPaint]`, `[VehBlack] vehiclegrunge256 surf=172`, `vehiclegeneric256` white P2 trim, `brdfLibrary.h` surface rules | `src/render/vehiclePipe.cpp` (CopTrim guard), `src/render/vehicle_specular.cpp` (`isNearWhiteBodyMaterialWithoutPaintMarker`), `src/extras/brdfLibrary.h` | high |

## Defect 1 — Flat gray/white ped mannequins (HeiY5lUszr class)

- Root cause: stage-0 FFP combine left on `SELECTARG2(DIFFUSE)` (texture ignored). Ped texture binds are correct, but combine discards them → diffuse only = flat gray/white. World/cars unaffected because IV/PBR pipes use pixel shaders.
- Writer: `src/core/main_scene.cpp:171-174` `D3D9RenderDefault_DUAL` untextured branch writes `SELECTARG2(DIFFUSE)` and never restores after `D3D9RenderDual`; `chars_PedStage0Resync` repaired texture bind only, never combine.
- Fix direction already documented: `chars_pedStage0ForceCombine()` enforces `MODULATE(TEXTURE,DIFFUSE)` color+alpha via `RwD3D9SetTextureStageState` + raw `IDirect3DDevice9::SetTextureStageState`; `sceneStage0RestoreCanonical()` after `D3D9RenderDual`; both gated by `legacyFaithful` / `pedTexResync`.
- Next probe: `pedTexResync=0` bisect arm; check `[PedStage0] combine pre/post` 8-hit cap and `[CMP2-POST] cop=3` disappearing after first ped draw; per-material bind clobbers stage 0 after atomic resync (`chars_render.cpp:770-772`), so resync must run after per-material bind or latch `m->texture` at bind.
- Related (not cause): 147 `[PedTex] stage0 mismatch` lines are texture-identity divergence handled by same resync; IV building callback leaves stage 0 sampling last material texture and does not restore stage-1 LINEAR sampler (pre-existing, handled by consumer resync).

## Defect 2 — Near-black LSPD cruiser body (KaxcfM5iOl class)

- The `[VehBlack]` discriminator exists for this: PS env reflection = `c3.x (envEff) * c1.w (shine) * s2 mask * s3 IBL (c46)`, plus mandatory base layer (`vehPBRLayers & 1`, `baseTerm = max(matCol.rgb)`). Any term ~0 yields black regardless of c22/c23 (`src/render/vehiclePipe.cpp:3680-3740`).
- Live evidence: `[VehBlack]` rows name `copcarla92interior128 matCol=(0,0,0) base=0.003 c22=(0.250,0.040,1.000,0.000)` and `vehiclegrunge256 surf=172 c22=(0.150,...)`; `vehiclegeneric256` body draws appear with `matCol=(1,1,1)` (white P2/trim) and `(0,0,0)` (black P1). `[CopPaint]` only covered `IsVehicleCopByID` meshes, so generic/grunge/decals trim draws were unnamed until `[CopTrim]` (`vehiclePipe.cpp:2235`, capped 8).
- Interpretation: for LSPD body, near-black is paint-term starvation — either P1 black sentinel colour honoured as body paint, or `envTerm/iblTerm` collapsed (`s1/s3`, `envEff`, `layers`, `ibl`) on dark atlas UV. Not the syn-trim defect (pale-cyan trim on white materials, separately root-caused).
- Additional IV-specific cause: IV path (`CustomPipeRenderCB_PS2`, `ivPath`) binds `vehiclePBRVS+gtaivVehiclePS`, overrides `matCol` (halved for frozen PS RGB doubling) but did not restore `surfProps`; CopTrim branch dimmed ambient/diffuse to 10% and left specular 0, and did not touch `envEff`. Fix direction: keep real material ambient/diffuse for CopTrim near-white non-marker materials (specular stays 0/matte); IV branch defense-in-depth restore real material surfProps (finite/clamped, prelit preserved) + bounded `[IVSurfRestore]`.
- Next probes: capture with `ivTrace`/`postfxDumpDebug=1` on cruiser and read first 8 `[VehBlack]` + `[CopTrim]` rows; check `base`, `envEff`, `shine`, `mask`, `layers`, `ibl`, `s1/s3` non-null. If `base<0.01` while `matCol=(0,0,0)` → paint sentinel path; if `envEff≈0` or `s3=NULL` → IBL/env bind.
- Likely fixes: (a) exclude `copcarla` P1/P2 black sentinel from flat black substitution or force cop primary paint colour; (b) green IBL mask/layer bit for cop body pixels; (c) extend `[CopPaint]` gate to `vehiclegeneric256/grunge/decals`; (d) guard `ivMatCol` upload with minimal non-zero floor (`0.001`) instead of pure zero; (e) NaN/Inf sanitize `fxParams` before c22/c23 upload in `vehPs2FxPass`; (f) validate `envData`/`specData` pointer liveness before FX pass entry.

## Defect 3 — Colored sparkle dots (1u01jfvtMF / TMNdNhFyKT class)

- No dedicated receipt tag for "colored sparkle dots"; two candidates in same slice:
  - `[VehIVfx] n= stage=entry|preDraw|draw|postDraw` — IV additive env/spec FX pass (`vehPs2FxPass`). Additive env/spec draw without bound env/spec map is classic colored-speckle emitter on vehicle-derived pixels. Outlier c22/c23 values (`32.000,0.250,0.650,0.450`, `1.000,1.730,0.013,-0.009`) leak as additive sparkles when `envData`/`specData` present but carry garbage from game memory.
  - `[SpriteDepthFix] CCoronas_exit depth drift (dev zen=1 zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL` — corona sprites drawn with depth drift show as colored dots where they should be occluded; `coronaShield.cpp` repairs sprite depth each exit.
- Also latest session shows deferred-additive sprite leak: `[FlushDraw]` alpha/FVF sprites forced to additive by deferred-window reassert (`blend=0 src=5 dst=6 zen=0`), producing flat colored glow dots; fix narrows additive reassert to documented exit-restore normal-alpha shape (blend ON + SRCALPHA/INVSRCALPHA + ADD).
- Confidence medium-low: both receipts exist, but no report pins dots to one image or draw call.
- Next probes: grep `09:56:45-09:57:25` for `\[(VehIVfx|SpriteDepthFix|Corona|FxAlphaGate)\]`; if `[VehIVfx] stage=draw` coincides with dotted frame → env/spec bind path; if `[SpriteDepthFix] ... - enforcing` dominates → corona depth contract. Check `[DefCB]` shader hygiene and `[VehExit]` blend tuple for leaked additive blend (`src/dest` 5/2) after FX pass.
- Likely fixes: ensure additive env/spec pass skipped (or binds null env/spec) when `envData/specData` absent; guard FX pass so `fxSwitch`/`envData`/`specData` presence gates additive draw; null-guard texture binds; add `__finally`/cleanup to restore `TEXTUREADDRESS` and modified render states on every exit; SEH fence around pass body; enforce plugin offset + null checks; confirm corona ZTEST/ZFUNC repair holds through `CCoronas` and sprites.

## Defect 4 — Magenta/pink wall noise (free-magenta-wall-iv-analysis class)

- Defect: magenta wall on building surfaces; blended opaque TAC_OPAQUE meshes with alpha 0 bleed; deferred-additive sprite leak accumulates on NODEPTH wall geometry.
- Receipts: `src/render/buildingPipe.cpp:948-963` buildingPipe_setVertexAlpha L3 blend pin (device ALPHABLENDENABLE pinned to cache); `[WallDepth]` 100% NODEPTH; `[BldTACRoll] gen_chrome tac=1`; `[TexDbMiss] ws_dudelogo`; `[SfConsensus] state=src/dst dev=5/6`; `[SfFlushAddSum] cls=deferred forced=179`; `[SpriteQuad tag=flush70CF20 col=(0,0,0,255)]`; `[BldBlack] pbr @hite material-zero`.
- Owner: `src/render/buildingPipe.cpp` (buildingPipe_setVertexAlpha), `src/render/spriteflush_consensus.cpp`.
- Confidence: high.
- Likely fixes: pin device ALPHABLENDENABLE to cache value for all opaque TAC_OPAQUE meshes; force opaque blend `dev=2 src=2 dst=2` instead of leaving `dev=1 src=5 dst=6`; fix deferred-additive hold to draw with correct additive state+Z-test or cancel; raise `[BldPbrTexRoll]` ring from 8 to ≥32 and add one-shot receipts for suspect names.

## Defect 5 — Tree edge speckle

- Defect: tree edge speckle (grid/ring lattice) due to fixed alpha ref 100 vs leaf alpha mean, no mip-level compensation.
- Receipts: `src/render/treeWind.cpp:142-153` extended `[TreeRoll]` receipt with `fmt/lv/psBind/at/bl/zw/smp` fields.
- Owner: `src/render/treeWind.cpp`.
- Confidence: high.
- Likely fix: add missing foliage draw fields to TreeRoll receipt to expose fixed alpha threshold and enable mip-aware compensation.

## Defect 6 — Pale-cyan/cream trim patches

- Defect: unpainted trim materials repressed as car paint by PBR body path; with `envEff=1.0`, cyan sky IBL reflection produces pale-cyan/cream patches on wheel arches, windshield surround, roof pillars, bumper trim.
- Receipts: `src/render/vehiclePipe.cpp:2235` `[CopTrim]`; `cop-cyan-trim-analysis.md` evidence; `vehiclegeneric256` white P2 trim; `vehiclegrunge256` surf=172; `brdfLibrary.h` no name rule for `vehiclegeneric256` → default `SURFACE_CAR_BODY`.
- Owner: `src/render/vehiclePipe.cpp`, `src/render/vehicle_specular.cpp`, `src/extras/brdfLibrary.h`.
- Confidence: high.
- Likely fix: classify material raw colour with `VehShaders_ClassifyPaintMarker`; only BODY paint markers are paint; in opaque PBR path `SURFACE_CAR_BODY` + not BODY paint marker + opaque + near-white literal colour (`min(r,g,b) >= 224`) route to `SURFACE_CAR_MATTE` and force `envEff=0`; extend `[CopTrim]` gate to `vehiclegeneric256/grunge/decals`.

## Excluded / false positive

- `[BldBlack] pipe=iv ... probe=1 verdict=unknown` (149 lines) is a liveness probe, not a black verdict — inputs healthy (`matCol=255`, `surfA=1`, `c4 0.202-0.4255`, `vsLum >= 0.121`), no texture-alpha classifier on legacy routes. Do not count against this run's screenshots (`iv-building-black-analysis.md` §2).
- `[BldPbrTex] ps=mat0 tac=-1` (16 lines) is misattributed by stage-0 sampler guard — receipt bug, not rendering defect (fixed in that report §3.2).
- `[BldBlackSum]` starvation and `[IVBld]`/`[BldDraw]` hash collisions are receipt-plumbing defects, fixed in-tree (`iv-building-black-analysis.md` §3).
- `[BldPS]` emitted 0 because `postfxDumpDebug=0`; IV VS/PS bytecode contract verified separately (IV PS reads no constants except shader-local `def c0`; c24 not needed).

## Receipt → owner quick index

| Receipt | File | Function / site |
|---------|------|-----------------|
| `[PedWhite]`, `[SkinMat]`, `[PedStage0]`, `[PedTex]` | `src/entities/chars_texture.cpp` | `chars_PedStage0Resync`, `chars_pedStage0ForceCombine`, `chars_PedPostDrawCheck`, `chars_PedStage0HandBack` |
| `[CMP2-POST]`, `[SfStage0]` | `src/core/main_scene.cpp` / sprite shield | `D3D9RenderDefault_DUAL`, `sceneStage0RestoreCanonical` |
| `[VehBlack]` | `src/render/vehiclePipe.cpp:3727` | near-black discriminator gate |
| `[CopTrim]` | `src/render/vehiclePipe.cpp:2235` | `vehCopTrimReceipt` |
| `[CopPaint]` | `src/render/vehiclePipe.cpp` | `IsVehicleCopByID` path |
| `[VehIVfx]`, `[VehIV]`, `[IVSurfRestore]` | `src/render/vehiclePipe.cpp` | `vehPs2FxPass`, IV callback, surfProps restore |
| `[SpriteDepthFix]`, `[FlushDraw]`, `[SfFlushAdd]`, `[SfFlushAddSum]`, `[SpriteQuad]` | `src/render/coronaShield.cpp`, `src/render/spriteFlushShield.cpp`, `src/render/spriteflush_consensus.cpp` | CCoronas depth repair, deferred additive guard |
| `[WallDepth]`, `[BldBlack]`, `[BldPbrTex]`, `[BldTACRoll]`, `[BldTex]` | `src/render/buildingPipe.cpp`, `src/render/bld_receipts.cpp`, `src/render/bld_material.cpp` | building IV/PBR callback, receipt plumbing |
| `[TreeRoll]` | `src/render/treeWind.cpp` | foliage alpha threshold / mip fields |
| `[TexDbMiss]` | `src/extras/texdb.cpp` | texture database lookup |

## Hardening / leak / refcount / fault-cleanup pass (docs-only)

Carried from leak audits and hardening reports; no code edits or builds in this lane.

- Leak audit coverage: all 22 `docs/reports/leak-audit-*.md` reports reviewed; every in-scope source file appears in at least one audit; no open memory-ref/refcount leaks remain in audited paths (`docs/reports/free-leak-audit-coverage-map.md`, `docs/reports/leak-audit-coverage-map.md`).
- Ped render refcounts: `chars_devGetStage0` AddRefs on success and all callers release; `chars_PedStage0Resync` releases `devTex` exactly once on each branch (including change-guard early return and hand-back); `s_resyncLastRaster`/`s_resyncLastTex` nulled on white bind, hand-back, and device reset; `chars_rasterToD3DTex` returns NULL on invalid raster without AddRef (`docs/reports/free-ped-white-analysis.md` §leak/refcount/fault-cleanup).
- Vehicle state hardening: `vehBoundTextureSize()` SEH-guards `GetTexture`/`GetType`/`GetLevelDesc` and always releases AddRef'd base (`iv-vehicle-black-body-analysis.md`).
- Building group hardening: `bldPSReadback1x1`/`bldBisectReadback1x1` use `locked` flag + `bldUnlockSafe`/`bldReleaseSafe`; `bldPbrProbeStage` fenced Release; `bldBisectWhiteTexture` tracks creating device and recreates on device change; `bldLegacyReceipt` bounds check; `buildingPipe_setupResEntry` NULL handling; `bldInteriorReceipt` NULL handling (`docs/reports/hardening-building-group.md` H1-H6).
- PostFX FX passes hardening: `hardening-postfx-fx-passes.md`; particles GPU hardening: `hardening-particles-gpu.md`; sprite/corona leak audit: `leak-audit-sprite-corona.md`.
- Fault containment: IV vehicle path uses `vehIvFencePre`/`vehIvFenceDraw`/`vehIvFenceFx` under `VEH_IV_SEH_FILTER()`; vehicle crash fix expanded `vsC19`/`psC19` readback buffers from `float[4]` to `float[8]` for c19+c20 pair; building readback uses POD fenced unlock/release; corona/sprite depth repair fences at CCoronas exit.
- Residual observations: game-exe global pointers and RW/D3D9 engine teardown at `DLL_PROCESS_DETACH` are intentionally left untouched; `main_grass.cpp grassPixelShader` and `neoCarpipe.cpp vertexShaderPass1/2` create shader handles outside audited tables and are flagged residual; `legacyFaithful` gates preserved byte-for-byte.

## Report metadata

- Fix type: docs
- Duration: 2026-12-24T12:13:50Z – 2026-12-24T12:15:56Z (UTC)
- Files: docs/reports/iv-preset-defect-map.md
