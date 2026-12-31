# Tree edge speckle — IV preset v2 (receipt-driven)

Lane: free-tier magical fairy. Scope: docs only. No code edits, no builds.

Run: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` slice `skygfx_dbg_2026-12-24_095554.log` 09:55-10:01, build 2,950,656 bytes, `[Preset] applied=IV PC(12) bp=2 vp=9 cf=7 grade=1`. Resolved config in that run: `pipeline=0 buildingPipe=3 vehiclePipe=10 colorFilter=8` (PBR base pipes; IV preset selected in INI).

## 1. Receipts

### [TreeRoll] (5 s windows)
- Constant header: `profile=0 mul=1.000 ref=0.392` (`ref=100/255`).
- Alpha foliage entries bind the TreeAlpha PS: `planta256`, `kb_ivy2_256`, `newtreeleaves128`, `newtreeleavesb128`, `kb_ivy2_256` all `psBind=1`.
- Draw-state snapshot for those entries: `at=5@100` (rw `GREATEREQUAL@100`), `bl=0:5/6` (vertex alpha off, SRCALPHA/INVSRCALPHA), `zw=1` (depth write on), `smp` mostly `3/3/2/0.00` (LINEAR min/mag/mip, bias 0) but intermittent `2/2/0/0.00` (POINT mip, bias 0) for `planta256`/`kb_ivy2_256`.
- Opaque/non-foliage entries (`veg_bevtreebase`, `kbtree3_test`, `trunk5`, `vegaspalm01_128`, `alleydoor9b`) remain `psBind=0`.

### [TreeAlpha] (first 8 draws)
- `planta256`: `texA=0/71.0/255` (mean alpha 0.278), `ref=0.392`, `psBind=1`.
- `kb_ivy2_256`: `texA=0/124.9/255` (mean alpha 0.490), `ref=0.392`, `psBind=1`.
- Ambient upload stable at `c24=(0.202..0.426)` per draw; `c1=(1.000,0.392)`; `treeAlphaMipBoost` not enabled (`c1.w` remains 0 in the auto path).

### [BldPbrTexRoll] / [BldPbrTex]
- TAC_FADED foliage (`tac=3`, `ha=1`) appears under both PSes depending on bind path:
  - `planta256`, `kb_ivy2_256`, `newtreeleaves128`, `newtreeleavesb128`, `Newtreed256`: `ps=treeAlphaPS` when `TreeAlpha_Active` is true.
  - Same names sometimes `ps=buildingPBRPS` / `terrainSplatPS` when the auto soft-cutout gate is not open (TAC_OPAQUE/CUTOUT, detail-splat path, or a non-PBR building pipe).
- Detail splat remains attached to `newtreeleaves128`/`newtreeleavesb128` (`detail='Detail_Grass'`, `ps=terrainSplatPS` in some windows).

## 2. What the receipts prove

1. The defect is not caused by TreeAlpha being unbound: in this run `psBind=1` for the soft-alpha foliage, so `TreeAlpha.hlsl` is the active PS for those draws.
2. The fixed FFP alpha test remains `GREATEREQUAL@100` for those draws (`at=5@100`, `[TreeAlpha] ref=0.392`), while leaf mean alpha is below/near that threshold (`planta256` 0.278, `kb_ivy2_256` 0.490). Mip-averaged alpha therefore crosses the threshold and produces per-texel pass/fail erosion.
3. Mip-level compensation is inactive: `treeAlphaMipBoost` default 0, so `c1.w=0`; the auto soft-cutout branch's mip boost cannot lift the cutout ref for minified leaves.
4. Sampler state is inconsistent: `planta256`/`kb_ivy2_256` alternate between `smp=.../2` (mip LINEAR) and `smp=.../0` (mip POINT) across 5 s windows. A POINT mip filter on alpha foliage sharpens texel-grid aliasing.
5. Blend state keeps `SRCALPHA/INVSRCALPHA` with depth write on for TAC_FADED foliage (`bl=0:5/6`, `zw=1`), so fringe texels and overlapping cards double-blend instead of hard-cutting.

## 3. Root-cause verdict

Primary (provable from receipts): fixed alpha threshold `100/255` against leaf mean alpha (`0.278`/`0.490`) with no mip-level compensation, even though the TreeAlpha PS is bound for TAC_FADED foliage. The soft-cutout band in `TreeAlpha.hlsl` is ref-relative, but with `c1.w=0` it cannot compensate for mip erosion, so minified leaf clusters still erode into holes/rings.

Contributors:
- Intermittent `MIPFILTER=POINT` for `planta256`/`kb_ivy2_256` (sampler mip=0) sharpens the lattice.
- TAC_FADED keeps alpha blend on with depth write on, so fringes double-blend and overlapping cards occlude unevenly.
- Detail-splat multiply on `newtreeleaves128`/`newtreeleavesb128` (`Detail_Grass`) can modulate alpha/coverage on those draws, though the FFP test remains the sole gate.

Ruled out for this run:
- TreeAlpha unbound: `psBind=1` for alpha foliage.
- Wind vertex tearing: PBR building path uses rigid transform tilt, no per-vertex wind.
- A 2x2 VPOS stipple from an unbound TreeAlpha PS: the PS is bound here, but its soft-cutout band is ref-relative and inactive for mip compensation.

## 4. Hypotheses (ranked)

| # | Hypothesis | Evidence | Status |
|---|---|---|---|
| H1 | Fixed alpha ref 100 vs leaf mean alpha (0.278/0.490), no mip compensation (`treeAlphaMipBoost=0`) | `[TreeAlpha] texA`, `[TreeRoll] at=5@100`, `c1.w=0` | Primary / provable |
| H2 | Intermittent POINT mip filter on alpha foliage | `[TreeRoll] smp=.../0` for `planta256`/`kb_ivy2_256` | Plausible contributor |
| H3 | TAC_FADED blend-on + depth-write-on fringes | `[TreeRoll] bl=0:5/6 zw=1` | Plausible contributor |
| H4 | Detail-splat multiply on `newtreeleaves128` | `[BldPbrTexRoll] detail='Detail_Grass'` | Low |
| H5 | TreeAlpha soft-cutout 2x2 VPOS stipple | `psBind=1`, but band is ref-relative and mip boost off | Not primary for this capture |

## 5. Validation / next probe

- Re-run with `treeAlphaMipBoost=1` and compare `[TreeRoll]`/canopy speckle A/B (MP4).
- Capture `[TreeRoll]` `smp` for `planta256`/`kb_ivy2_256` before/after forcing stage-0 mip filter to LINEAR.
- Keep `legacyFaithful` untouched; no shader or code changes in this lane.

FREE_TIER_OK