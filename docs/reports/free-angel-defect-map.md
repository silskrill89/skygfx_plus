# Free-angel defect map — 3 remaining visual defects (IV preset)

Lane: docs only. Scope: this file only. No source edits.
Inputs: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (latest session 12:24:47-12:44:54, `[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1`), `iv-vehicle-black-body-analysis.md`, `sparkle-dots-iv-analysis.md`, `ped-gray-iv-analysis.md`.

## Status snapshot from the latest log (12:24+ session)
| Tag | Latest-session reading | Meaning |
|---|---|---|
| `[VehBlack]` | 0 lines | gate `src/render/vehiclePipe.cpp:3714-3763` did not fire → black-paint discrimination branch not exercised this session |
| `[VehIV]` | 172 lines, `matIn=(0.000,...` count = 0 | taxi/bike `matOut=(0.500,0.500,0.500)`, c19=(0.500,...) healthy; no pure-black matIn receipt |
| `[CopTrim]` | 4 lines `site=near-white body no-paint-marker` | cop near-white trim still routed to CopTrim (12:27:24, 12:32:18) |
| `[VehIVfx]` | 24 lines, `n=7 stage=draw/postDraw`, no outlier c22 | FX pass live, no NaN c22 this session |
| `[SfFlushAdd]` | `pre(b=0` count = 0 | narrowed reassert no longer promotes blend-OFF sprites (fix holds) |
| `[SfFlushAddSum]` | `cls=deferred forced=693 already=396 fail=0` | still forcing, but only blend-ON normal-alpha shape (legit) |
| `[PedStage0]` | 8 lines `pre(cop=3 ca1=2 ca2=0) post(cop=4 ca1=2 ca2=0) ok=1` | combine repair proven live |
| `VEH[n] AV READ eip=5E84D41D fault=00000023` | 300 lines, first at `SEQ 184163 FRAME 43472`, last 12:44:54.966 | **NEW blocker**: vehicle-path access violation inside the same IV run |

## Defect 1 — IV vehicle near-black body (LSPD cruiser)
1. **Screenshot class**: IV preset, cop/marked cars: body, roof, doors, pillars near-black; same-frame taxi correct; no missing-texture signature.
2. **Receipt evidence**: prior run `[VehBlack] n=... tex='vehiclegrunge256' matCol=(0.00,0.00,0.00) base=0.003 c22=(0.250,0.040,1.000,0.000)`; `[VehIV] matIn=(0.000,0.000,0.000,1.000) matOut=(0.000,0.000,0.000)` vs taxi `matOut=(0.5,0.5,0.5)`. Latest session: 0 `[VehBlack]`, 0 black `matIn` → defect not reproduced in 12:24 run (cop trim lines present, `[CopTrim]` 4).
3. **Owner file:line**: `src/render/vehiclePipe.cpp:805-818` (IV matCol path: `vehEffectiveMatColor` then `*0.5`, **no zero floor**) ; gate `src/render/vehiclePipe.cpp:3714-3763`; `src/render/vehicle_specular.cpp:158-175,476-555` (CopTrim / setupMaterial).
4. **Proposed fix**: add `max(rgb, 0.001f)` floor on the IV matCol upload after the `*0.5` halving (`vehiclePipe.cpp:814-818`) — never pure zero; keep zero-init fallback; extend `[CopPaint]` gate to `vehiclegeneric256`/`vehiclegrunge256`/`vehiclepoldecals128`.
5. **Proof needed**: a cop frame in the next log with `[VehIV] matIn`/`matOut` non-zero, `base>=0.01` in `[VehBlack]` or gate silent, plus a matched before/after screenshot of the same cruiser; no `[VehIVfault]`.

## Defect 2 — Sparkle dots (additive promotion of quiet alpha sprites)
1. **Screenshot class**: scattered small colored additive quads on ground/car/ped surfaces in quiet windows (no corona/cloud/point-light); size <=4 px, later batches up to 1666 px.
2. **Receipt evidence**: prior run `[FlushDraw] ... blend=0 src=5 dst=6 ... caller=00000000 win(corona=0 pl=0 clouds=0 body=0 flush=0)`, `[SpriteQuad] tag=flush70CF20 count=14 maxSize=4px`, `[SfFlushAdd] pre(b=0 ...)`; `[SfFlushAddSum] cls=deferred forced=1033/720/...`. Latest session: `pre(b=0` count = 0, forced=693 already=396 fail=0 → blend-OFF promotion is gone; residual is blend-ON `pre(b=1 src=2 dst=2)` (normal alpha, not sparkle evidence).
3. **Owner file:line**: `src/render/spriteFlushShield.cpp:986` `spriteFlushAdditiveReassert()` (guard narrowed, call site `:1313`); receipts `:663` `[SpriteQuad]`, `:711` `[SfFlushAdd]`; secondary additive emitter `src/render/vehiclePipe.cpp:373-528` `vehPs2FxPass()`.
4. **Proposed fix**: none required for the primary owner (already narrowed — keep it). Secondary: gate FX additive draw behind `envData && envData->texture` / `specData && specData->texture`, and add `__try/__except` around `vehPs2FxPass` body so a fault cannot leak additive blend/depth state.
5. **Proof needed**: next run `[SfFlushAdd]` `pre(b=0` still 0 and `[SfFlushAddSum] fail=0`; a screenshot with no pin-point dots; `[VehIVfx]` lines with finite c22 only; no `any forced` lines for `cls=deferred` with `blend=0`.

## Defect 3 — Ped gray/white mannequins
1. **Screenshot class**: all peds (CJ, cops, civilians) flat gray/white untextured; world and vehicles colored.
2. **Receipt evidence**: prior run `[CMP2-POST] ... cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0` before every ped draw, `[SfStage0] why=bound-texture-ignored pre(cop=3... ) post(cop=4...) ok=1`, `[PedWhite] ... postDev=matD3D ... stage0=material raster`. Latest session: `[PedStage0] combine pre(cop=3 ca1=2 ca2=0 aop=3 aa1=2 aa2=0) post(cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0) ok=1` (8 hits) → repair ran; `[CMP2-POST]` still shows `cop=3` live AFTER default-path draws (216 lines) → leak source still present between repairs.
3. **Owner file:line**: `src/entities/chars_texture.cpp:121` `chars_pedStage0ForceCombine()`, called `:201` from `chars_PedStage0Resync`; leak writer `src/core/main_scene.cpp:171-174` `D3D9RenderDefault_DUAL` untextured branch (`SELECTARG2(DIFFUSE)`), restore `sceneStage0RestoreCanonical()` `:162`, called `:232`.
4. **Proposed fix**: land both hooks — combine force in `chars_PedStage0Resync` and `sceneStage0RestoreCanonical` after `D3D9RenderDual`; skip under `legacyFaithful`; keep `pedTexResync` bisect lever; treat failed `GetTextureStageState` reads as non-canonical.
5. **Proof needed**: next run `[PedStage0] post(cop=4 ...)` `ok=1` for every hit AND `[CMP2-POST]` no longer `cop=3` on ped frames; a ped screenshot with skin textures visible; no new `[PedWhite]` mannequin frame.

## Cross-cutting note
- New crash blocker in the same IV run: `VEH[n] AV READ eip=5E84D41D fault=00000023`, 300 receipts, first `SEQ 184163 FRAME 43472` (12:44:54.966 last). Not one of the 3 visual defects, but it ends the run before the three fixes can be re-validated — take it before any screenshot proof.
- No `[VehIVfault]` lines in the latest session (fence clean).

Fix type: docs | Duration: 12:37:00-12:48:00 UTC | Files: docs/reports/free-angel-defect-map.md
