# IV preset defect map v2 — latest screenshot defects

Lane: docs only (no code edits, no builds). Run identity: `[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1`, log 09:55:55-10:01:23, build `DrawSMAA-hoist d0886dd+1`, ASI `skygfx.asi` 2,950,656 bytes. Motion-blur evidence also references the 04:58:05-25 capture window.

## Defect summary (ranked)

| # | Defect | Confidence | Primary owner |
|---|--------|------------|---------------|
| 1 | Ped gray/white mannequins | high | `src/core/main_scene.cpp`, `src/entities/chars_texture.cpp` |
| 2 | LSPD near-black cruiser body | medium-high | `src/render/vehiclePipe.cpp` |
| 3 | Magenta wall | high | `src/render/buildingPipe.cpp`, `src/render/spriteflush_consensus.cpp` |
| 4 | Tree edge speckle | high | `src/render/treeWind.cpp`, `shaders/ps/buildingPipePS.hlsl` (main_building) |
| 5 | Colored sparkle dots | medium-low | `src/render/vehiclePipe.cpp`, `src/render/coronaShield.cpp` |
| 6 | Motion blur (heavy) | medium | `src/render/postfx_temporal.cpp`, `shaders/ps/MotionBlur_Burnout.hlsl` |
| 7 | LSPD cyan trim | high (fix present) | `src/render/vehiclePipe.cpp` |

## Defect 1 — Ped gray/white mannequins

- Defect: all peds render flat gray/white; stage-0 combine left on `SELECTARG2(DIFFUSE)`, so the bound skin texture is ignored.
- Receipts: `[CMP2-POST] cop=3 ca2=0 aop=3 aa2=0`; `[SfStage0] why=bound-texture-ignored ok=1`; `[PedWhite]`; `[SkinMat]`; `[DefCB] devPS=00000000`; `[PedStage0] combine pre/post`.
- Owners: `src/core/main_scene.cpp` (`D3D9RenderDefault_DUAL`, stage-0 leak); `src/entities/chars_texture.cpp` (`chars_PedStage0Resync`, `chars_pedStage0ForceCombine`).
- Likely fix: enforce `MODULATE(TEXTURE,DIFFUSE)` color+alpha via write-on-diff park->target L2 + raw L3 pin; add `sceneStage0RestoreCanonical()` after `D3D9RenderDual`; gate by `legacyFaithful` / `pedTexResync`.
- Next probe: run `pedTexResync=0` bisect arm (expect leak returns); verify `[PedStage0] combine pre/post` 8-hit cap and `[CMP2-POST] cop=3` disappearing after the first ped draw.

## Defect 2 — LSPD near-black cruiser body

- Defect: cruiser body/roof/doors/pillars read near-black; P1 black sentinel material (`matCol=(0,0,0)`) survives the 0.5 IV halving and `baseTerm` collapses.
- Receipts: `[VehBlack]` gate at `src/render/vehiclePipe.cpp:3727` (fields `matCol`, `c22`, `c23`, `envEff`, `shine`, `layers`, `ibl`, `base`); `[CopTrim]` at `src/render/vehiclePipe.cpp:2235`; `[CopPaint]`; `[VehPaint]`; `cop-vs-taxi.md` P1/P2 semantics.
- Owners: `src/render/vehiclePipe.cpp` (IV callback `:660-947`, `vehPs2FxPass` `:410-528`, matCol halving `:768-779`, prelight floor `:632-640`); `brdfLibrary.h` surface rules.
- Likely fix: guard `ivMatCol` upload with a minimal non-zero floor when all components are 0; sanitize NaN/Inf in `vehPs2FxPass` before c22/c23 upload; validate `envData`/`specData` pointer liveness; optionally exclude copcarla P1/P2 black sentinel from flat black substitution or force cop primary paint colour.
- Next probe: capture cruiser with `ivTrace`/`postfxDumpDebug=1`; read first 8 `[VehBlack]` + `[CopTrim]` rows; check `base`, `envEff`, `shine`, `mask`, `layers`, `ibl`, `s1`, `s3`. If `base<0.01` with `matCol=(0,0,0)` → paint sentinel path; if `envEff≈0` or `s3=NULL` → IBL/env bind.

## Defect 3 — Magenta wall

- Defect: magenta/pink wall noise on opaque NODEPTH building surfaces; deferred-additive sprite leak accumulates on wall pixels.
- Receipts: `[WallDepth]` NODEPTH blended walls; `[BldPbrTexRoll]`/`[BldSplatRoll]`/`[TreeRoll]` with `[BldTexKey]=0`; `[SfConsensus] state=src/dst dev=5/6`; `[SfFlushAddSum] cls=deferred forced=179`; `[SpriteQuad tag=flush70CF20 col=(0,0,0,255)]`; `[TexDbMiss] ws_dudelogo`; `[BldBlack] pbr @hite material-zero`; `buildingPipe_setVertexAlpha` at `src/render/buildingPipe.cpp:991-1012`.
- Owners: `src/render/buildingPipe.cpp` (`buildingPipe_setVertexAlpha`, WallDepth/PBR callback); `src/render/spriteflush_consensus.cpp`; `src/render/bld_receipts.cpp`.
- Likely fix: (1) force `rwALPHATESTFUNCTIONALWAYS` + `D3DCMP_ALWAYS` and blend `dev=2 src=2 dst=2` for `TAC_OPAQUE && hasAlpha=0`; (2) fix deferred-additive sprite hold (draw with correct additive state + Z-test, or cancel batch); (3) raise `[BldPbrTexRoll]` ring from 8 to >=32 and add one-shot receipts for `gen_chrome`, `block2_high`, `ws_dudelogo`, `sjmlaeloda999`.
- Next probe: capture gen_chrome wall frame; verify `[BldPbrTexRoll]` names texture/PS at shot; check `[SfConsensus]` hold timestamps; confirm NODEPTH wall blend state remains opaque.

## Defect 4 — Tree edge speckle

- Defect: canopy edge speckle/grid lattice from fixed alpha ref 100 vs leaf alpha mean (0.278/0.490) with no mip-level compensation.
- Receipts: `[Tree] rw ALPHATESTFUNCTION GREATEREQUAL @ ref 100`; `[TreeAlpha] planta256 texA=0/71.0/255`, `kb_ivy2_256 texA=0/124.9/255`; `[TreeRoll]` extended fields `fmt/lv/psBind/at/bl/zw/smp` at `src/render/treeWind.cpp:142-153`; `main_building` returns raw `saturate(diff.a * IN.color.a)`.
- Owners: `src/render/treeWind.cpp` (alpha ref push/restore); `shaders/ps/buildingPipePS.hlsl` (`main_building`); `shaders/ps/TreeAlpha.hlsl` (not bound in this capture).
- Likely fix: mip-aware alpha cutoff compensation (scale ref by `max(alphaMean_mip, 1e-7f)`); restore blend state after foliage draws; guard sampler `MIPMAPLODBIAS`; keep soft-cutout stipple disabled unless explicitly bound.
- Next probe: capture mip-level alpha distributions for `planta256`/`kb_ivy2_256`; test alternate fixed refs (e.g. 64/80) in a controlled capture; confirm H3/H5 remain ruled out.

## Defect 5 — Colored sparkle dots

- Defect: colored glow dots on vehicle-derived pixels; additive env/spec pass or corona depth drift.
- Receipts: `[VehIVfx] n= stage=entry|preDraw|draw|postDraw` (`vehPs2FxPass`); `[SpriteDepthFix] CCoronas_exit depth drift (dev zen=1 zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL`; `[DefCB] shader hygiene`; `[VehExit]` blend tuple.
- Owners: `src/render/vehiclePipe.cpp` (`vehPs2FxPass`, `:373-528`); `src/render/coronaShield.cpp` (depth capture `:77-183`, `haloRepairDepthContract` `:605-629`, CCoronas entry/exit `:1048-1219`).
- Likely fix: skip or bind null env/spec when `envData`/`specData` is absent; null-guard FX texture binds; sanitize floats before c22/c23 upload; verify corona ZTEST/ZFUNC repair holds through CCoronas and flush; wrap FX pass body in SEH containment.
- Next probe: grep 09:56:45-09:57:25 for `[VehIVfx|SpriteDepthFix|Corona|FxAlphaGate]`; if `[VehIVfx] stage=draw` coincides with dotted frames → env/spec bind path; if `[SpriteDepthFix]` dominates → corona depth contract; check `[DefCB]`/`[VehExit]` for leaked additive blend (`src/dest` 5/2).

## Defect 6 — Motion blur (heavy)

- Defect: heavy blur at low effective strength; early-out thresholds too permissive and maxBlurUV anisotropic (width-only clamp).
- Receipts: `[MBOut] drew=0` skips (`speed_ramp_low` `:1021-1025`, `strength_deadzone` `:1070-1074`, `no_depth_tex` `:1081-1086`); `[MBOut] drew=1` (`postfx_temporal.cpp:1340-1349`); `effectiveStrength = cfgStrength * speedRamp * nativeScale` (`:1059`); `kMBMaxBlurPx=32` (`:1220-1241`); `MotionBlur_Burnout.hlsl` maxBlurUV width-based (`:95,107-109`); default `motionBlurStrength=0.4` (`config.cpp:1632`).
- Owners: `src/render/postfx_temporal.cpp` (`DrawMotionBlur` `:881-1350`); `shaders/ps/MotionBlur_Burnout.hlsl`; `src/render/postfx.cpp` (`ReleaseDefaultPoolResources` `:137-294`).
- Likely fix: raise `speed_ramp_low` deadzone to ~0.05; add total-blur-length early-out (<0.5 px) before `UpdateFrontBuffer()`; add mid-strength deadzone (`effectiveStrength < 0.01`); isotropic pixel-space clamp in shader; tighten `nativeSpeedFx` floor.
- Next probe: capture `[MBOut]` rows during 04:58:05-25; compute `camBlurPx`/`mbCamPx`; correlate heavy frames with `speedRamp`/`effectiveStrength`; validate whether raised deadzones would skip the observed passes.

## Defect 7 — LSPD cyan trim

- Defect: pale-cyan/cream trim patches on LSPD cruiser and taxi; unpainted trim material treated as body paint and modulated by cyan sky IBL.
- Receipts: `[CopTrim]` at `src/render/vehiclePipe.cpp:2235`; `[CopPaint]`; `[VehBlack]`; `[VehPaint]`; `free-lspd-cyan-trim-analysis.md`; `cop-vs-taxi.md` (P1/P2 paint markers only).
- Owners: `src/render/vehiclePipe.cpp` (classification `:3490-3508`, envEff zeroing `:3630-3634`); `brdfLibrary.h` surface rules.
- Likely fix (present in code): classify raw colour with `VehShaders_ClassifyPaintMarker`; only BODY paint markers are paint; route `SURFACE_CAR_BODY` + no BODY marker + near-white (`min(r,g,b) >= 224`) to `SURFACE_CAR_MATTE` and force `envEff=0`.
- Next probe: confirm `[CopTrim]` stays <=8 lines/process with `surf=160->...matte` and `envEff=0`; verify P1/P2 paint panels and chrome/poldecals remain unchanged; check no cyan patches remain on trim.

## Recommended next probe order

1. Ped gray — `pedTexResync=0` bisect (high confidence, single lever).
2. LSPD near-black body — read first 8 `[VehBlack]` + `[CopTrim]` rows and test `base`/`envEff`/`s3`.
3. Magenta wall — capture gen_chrome frame and `[BldPbrTexRoll]`/`[SfConsensus]` evidence.
4. Tree edge speckle — capture per-mip alpha means and test alternate refs.
5. LSPD cyan trim — verify existing `[CopTrim]` receipt and visual absence of cyan.
6. Colored sparkle dots — correlate `[VehIVfx]`/`[SpriteDepthFix]` with dotted frames.
7. Motion blur — measure `[MBOut]` rows and validate deadzone changes.

## Build state

- Build state: 2,950,656 bytes (ASI `skygfx.asi` after fast build).
- No code edits or builds performed by this lane.

## Report metadata

- File path: `docs/reports/free-iv-preset-defect-map-v2.md`
- Fix type: docs
- Duration: 2026-12-24 (UTC)
- Files: `docs/reports/free-iv-preset-defect-map-v2.md`

FREE_TIER_OK