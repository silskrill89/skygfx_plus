# CJ per-frame brightness flicker — draw path (lane 1/10)

Scope: `src/core/main_ped.cpp`, `src/entities/chars_render.cpp`, `src/entities/chars_render.h` (h unchanged, see §5). Focus: CJ/ped whole-body brightness flip only. Quiet-window confirmed before edit (mtimes of all three scope files identical over >20 s; `main_ped.cpp` 23:59:30 Dec 25, `chars_render.cpp` Dec 24 06:59:54, `chars_render.h` Dec 22 09:53:08 UTC).

## 1. Pixel forensics (11 shots 01:20:34–44, run pid 9572)

| check | result |
|---|---|
| states | exactly TWO, no motion noise: L1(bright,bright)=1.87 vs L1(bright,dark)=18.82 |
| dark samples (`52vNAEfZle` 39.7, `zSoUVoxMtM` 41.5, `R8XPkh1dFq` 42.0) | identical (tank median 131,135,141) — ONE dark state |
| bright samples (8) | identical (tank median 171,173,179) |
| room | unchanged (wall ×1.01, floor ×1.03 = JPEG noise; diff map ×3 gain shows room pitch black) |
| shading pattern | preserved (tank bright-vs-dark corr 0.94) → same textures, not a texture swap |
| ratio by region | hair ×2.17–2.60, jeans ×1.51–1.62, tank ×1.27–1.31, shoes ×1.07 |

Photometry: `ratio = (0.150 + L)/L` (ambient present vs absent, direct term constant) fits every
region with plausible per-surface direct terms (L≈0.54 tank, 0.30 jeans, 0.11 hair — matches
orientation). "Ambient 0.125 vs 0.150" is numerically impossible for hair (needs negative L).
**DARK = the draw lighting with ambient ≈ 0 (the game's per-entity value); BRIGHT = our 0.150.**

## 2. Log forensics (skygfx_dbg.log 01:20:06–01:21:53)

- `[PedAmb] out=(0.150) match=1 raise=0`, `[PedAmbientSum] uniqOut=1 flips=0` — the ambient
  **value** is stable; the flip is the **delivery** of that value into the lighting state the
  draw actually consumes. `in=[0.000..0.125] uniqIn=2` — the game's per-entity `pAmbient`
  alternates 0.000 ↔ 0.125 constantly.
- **Receipt misattribution corrected:** `[PED] dual pass skipped: zwrite=1 hasAlpha=0
  pipe=075A6020` is **NOT CJ**. `skinPipe=075A6088` (`[CutsceneHook]` 01:20:21.203); the logged
  pipe 075A6020 is a NULL/default-pipe **prop** (dualPassDefault gate). CJ is the skinPipe
  atomic `1F9E1928` (mats=6) and draws via `chars_pedHookCb → chars_renderPedAtomic`.
- Hook chain healthy: `[PedContract] 0x7491C0 chained (prev=5EF55830)` once at 01:20:06.740,
  **zero** `re-chained` lines in the whole run → no per-frame owner flip between
  `myDefaultCallback` and the chars span. `RpClumpRender` span wrapper 8/9 sites.
- `[PedShader]` desync count 0. `[PedTex]`/`[PedWhite]`/`[SkinMat]` stage-0 mismatches repaired
  pre-draw on every sample window, texture identity correct (`postDev==matD3D`, names
  'torso'/'head'/…), and §1 shows the fold pattern preserved → texture path is not the flip.
- `[PedOwnerOrder]` receipt latched at 16 transitions (01:20:21 cutscene only): open/close
  balanced per atomic (per-atomic span mode, cdepth 1→0), restores visible (`pAmb=0.103/0.000`).
  Not a span leak.

## 3. Root cause (this lane)

**FFP ambient delivery race at the ped draw boundary.** RW's D3D9 renderer re-uploads a light's
colour to fixed-function state **only when `RpLightSetColor` (0x751A90) sees the colour CHANGE**
and sets the light's dirty flag (`[light+3]=1`) — the documented mechanism of the airport
cutscene flicker (`chars_ambient.cpp:11-15`). The ped span's owner writes the stable value to
`pAmbient` between Enter/Leave, but the **upload point is not guaranteed to fall inside the
span**: when the upload lands before our Enter (or after our Leave), the draw lights with the
stale per-entity value the game uploaded (0.000/0.125 alternation) → DARK frame; when it lands
inside the window → BRIGHT frame. Irregular duty (~8:3) matches a timing race, not a counter.
Same flicker class as `docs/reports/airport-cutscene-flicker.md`, one delivery step further out.

Secondary candidate (not excluded, discriminated by the new receipt): the skin node's lighting
callback (`SkinNode_PdLightingAddr=0x757400`) latching VS constants at a point outside the span.

Ruled out in this lane: 0x7491C0 re-ownership flips; shader-cache desync; stage-0 texture
identity; dual-pass flip (uniform whole-body lighting scale is not a two-leg signature, and CJ
draws single-leg); clump-span/Enter-Leave imbalance.

## 4. Fix — draw-boundary FFP ambient pin (both ped draw owners)

Per-TU twins `chars_pedDrawAmbPin/Unpin` (`chars_render.cpp`) and `pedDrawAmbPin/Unpin`
(`main_ped.cpp`, project's duplicate-helper convention), applied around **each**
`RxPipelineExecute` in `chars_renderPedAtomic` (span, the CJ path: dual1/dual2/single) and in
`myDefaultCallback`'s ped branch (skinPipe atomics + cutscene default-pipe actors only —
props/pickups keep exact pre-pin behaviour):

- **(a) dirty-flag re-arm**: `RpLightSetColor` perturb (+0.002 on red, clamped) then the target
  written back — guarantees `[light+3]=1`, so any flush between the pin and the execute
  re-uploads the target. The perturbed value is never drawn; the span's Leave still restores the
  game value at span close.
- **(b) `D3DRS_AMBIENT` force** through L2 (`RwD3D9SetRenderState`) + L3 (raw device) to the
  pinned value (packed from `pAmbient->color`, NaN-safe clamp), re-asserted before every leg.
- Pre-pin value saved once per atomic, restored in `__finally` (both TUs) — balanced on normal
  return AND fault unwind; `ambPinned` debt flag mirrors the existing `ambOverridden` pattern.
- **legacyFaithful: full no-op** (P1 — `chars_lf()` early-out, vanilla path untouched).
- No allocations, null guards (`pAmbient`, `d3d9device`, `atomic`), SEH-safe (POD locals only in
  the pinned block; no `__try` added — the pin runs inside the existing fences).
- Receipts preserved; one bounded receipt added: **`[PedAmbPin]`** (cap 32 per TU,
  change-only): `path=span|defcb atomic why want devPre rwPre`. `devPre` flipping between draws
  is the flicker channel measured directly; constant `devPre` with a still-flickering image
  redirects to the VS-constant latch (candidate 2).

`chars_render.h` unchanged: both helpers are TU-static, no new cross-TU symbols.

## 5. Validation

- Quiet-window: confirmed (above). No out-of-scope file touched (`chars_ambient`,
  `chars_contract`, `chars_texture`, `main_scene`, `interior_shadows`, INI untouched).
- Build: game had exited by 01:46 UTC → `python tools/fast_build.py --fastest` run once,
  **exit 0**, 14.77 s (shaders 96 up-to-date, MSBuild 14.12 s). No retry needed (no
  C1083/LNK1104/tlog locks). Deployed `E:\games\gtasa_skygfx_plus\skygfx.asi`
  **2,721,280 bytes @ 2026-12-26 01:47:16 UTC** (evidence build was 2,716,160 B @ 01:18:32 UTC).
  ASI/INI not deleted.
- Next run (orchestrator): stand in the same interior ~10 s, screenshot burst. PASS = one single
  CJ brightness state (torso mean constant). Then `grep [PedAmbPin] skygfx_dbg.log`:
  `devPre` values quantify whether the pre-pin delivery race was present (expected: the pin
  keeps the drawn value at `want=` regardless; residual `devPre` flips with a stable image
  confirm the pin is doing the delivery).

Fix type: flicker | Duration: 2026-12-26 01:26-01:50 UTC | Files: src/entities/chars_render.cpp, src/core/main_ped.cpp, docs/reports/cj-flicker-draw-path.md
