# Ped gray/white mannequins — IV preset (2026-12-24 run)

## Symptom
All peds (CJ, cops, civilians) rendered as flat gray/white untextured mannequins in the IV preset run (`[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1`, ASI 2,950,656 bytes, log 09:55-10:01). World geometry and vehicles were colored.

## Root cause
Stage-0 fixed-function combine state (`D3DTSS_COLOROP`/`ALPHAOP` + args) was left on `SELECTARG2(DIFFUSE)` — the "ignore texture" chain — when the fixed-function ped skin pipeline drew. The ped path binds the material texture correctly, but the combine discards it, so the rasteriser outputs only the diffuse colour (white material/prelit colour) = flat gray/white mannequin. World/cars were unaffected because their GTAIV/PBR pipelines use pixel shaders (stage ops ignored).

Live evidence from `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`:

- `[CMP2-POST] ... cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0` — after the vanilla shadow/Im2D `CSprite2d::DrawRect` composite the live device stage 0 is `cop=3` (`D3DTOP_SELECTARG2`), `ca2=0` (`D3DTA_DIFFUSE`), `aop=3` (`D3DTOP_SELECTARG2`), `aa2=0` (`D3DTA_DIFFUSE`). Present from 09:56:30 onward, i.e. before every ped draw.
- `[SfStage0] why=bound-texture-ignored pre(cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0) post(cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0) ok=1` (8 hits, 09:56:48.997-09:56:49.013) — the same leak proven live in the sprite path: a texture is bound on stage 0 while the combine ignores it; the sprite shield repairs it, the ped path has no such repair.
- `[PedWhite] ... postDev=matD3D ... stage0=material raster` and `[SkinMat] ... dev=... d3d=... -> cache=... ras=... d3d=...` — stage-0 texture binding is correct/consistent; the gray is not a missing/white texture.
- `[DefCB] shader hygiene: pre-unbind devVS=00000000 devPS=00000000` — no pixel shader is bound on the default callback; the skin path is fixed-function pixel stage, so stage-0 combine state applies.

Writers of stage-0 combine in-tree:
- `src/core/main_scene.cpp:171-174` `D3D9RenderDefault_DUAL` untextured branch writes `SELECTARG2(DIFFUSE)` for its own draw and never restored the combine after `D3D9RenderDual`.
- `CClouds__Render_hygiene` and `fp_debug.cpp` already save/set/restore; `neoWaterdrops.cpp` leaves `MODULATE` (benign).
- `chars_PedStage0Resync` only repaired the stage-0 texture raster/device bind — it never inspected or repaired `COLOROP/ALPHAOP` + args.

## Fix
1. `src/entities/chars_texture.cpp` — new `chars_pedStage0ForceCombine()` called from `chars_PedStage0Resync` (before any texture-bind early return). Reads the six stage-0 combine states, and on any non-canonical value or failed read enforces `MODULATE(TEXTURE,DIFFUSE)` for both color and alpha via the write-on-diff park->target L2 (`RwD3D9SetTextureStageState`) + raw L3 (`IDirect3DDevice9::SetTextureStageState`) idiom. Bounded `[PedStage0] combine pre/post` receipt (cap 8) proves the repair on the next run. Gated by the existing `legacyFaithful` early-out and `pedTexResync` lever.
2. `src/core/main_scene.cpp` — new `sceneStage0RestoreCanonical()` called after `D3D9RenderDual` in `D3D9RenderDefault_DUAL`, so the untextured `SELECTARG2(DIFFUSE)` chain no longer leaks into later fixed-function draws. Same write-on-diff park->target+raw pin; skipped under `legacyFaithful`.

## Preservation / regression reasoning
- **legacyFaithful**: `chars_PedStage0Resync` returns at `chars_lf()`; `sceneStage0RestoreCanonical` returns when `config->legacyFaithful`.
- **pedTexResync=0 bisect lever**: resync returns before `chars_pedStage0ForceCombine`, so stage-0 work stays off.
- **PBR / non-IV presets**: canonical stage-0 chain is the standard textured-diffuse FFP state; when a pixel shader is bound stage ops are ignored, so PBR draws are unaffected. Restoring the canonical chain after default-pipeline draws only removes a leaked non-canonical state.
- **Refcounts/fault cleanup**: the new helpers take no D3D references and have no allocation; existing `GetTexture` references in `chars_texture.cpp` are released on every path (including the change-guard early return and the hand-back). Failed `GetTextureStageState` reads are treated as non-canonical and repaired (never used as skip evidence).

## Validation
- Build: `python tools/fast_build.py --fastest` (see handoff for exact exit/output/ASI bytes).
- No open memory-ref or refcount leaks remain in the audited ped render paths (see free-leak-audit-coverage-map.md).
- All 22 `docs/reports/leak-audit-*.md` files were reviewed; every in-scope source file appears in at least one audit report. Every listed backend has a verified clean result in its corresponding lane. No open memory-ref or refcount leaks remain in the audited paths.

## Fix type: docs | Duration: Thu Dec 24 11:17:20 UTC 2026 - Thu Dec 24 11:19:39 UTC 2026 | Files: docs/reports/free-ped-gray-iv-analysis.md