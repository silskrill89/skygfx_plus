# Tree canopy speckle / grid edge — latest receipts + hardening analysis

Lane: docs. Scope: `docs/reports/tree-edge-speckle-analysis.md` only (read-only code/docs; no build/deploy).
Run window analysed: `skygfx_dbg.log` slice **11:20:46–11:34:12 UTC** (2026-12-24), plus the 04:55–05:00 capture set already reconciled in the prior pass.
Inputs: repo `screenshots/01.jpg`–`10.jpg`, `docs/reports/free-tree-edge-speckle-analysis.md`, `docs/reports/veg-O3-treealpha.md`, `leak-audit-*` / `hardening-*` reports.

## 1. Symptom

Large leafy canopies (upper-left in the dawn Liquor Mart exterior captures) show a **regular dotted/ring lattice** across the whole canopy: soft leaf alpha blobs sliced at a fixed cutout threshold, leaving isolated rings/dots instead of solid leaf clusters. Distant palm fronds read cleaner/eroded at the tips. Warm light speckles over CJ's torso are a separate point-light/emissive overlay and are out of scope.

## 2. Latest receipt evidence (11:20–11:34 UTC)

`[TreeAlpha]` (8 draws, 11:20:46.987–990):
- `psBind=0 profile=0 mul=1.000 ref=0.392` on every draw → **TreeAlpha PS is NOT bound**; `buildingPBRPS` (`main_building`) is the active PS.
- `tex='kb_ivy2_256'` `texA=0/124.9/255` (mean 0.490); `tex='planta256'` `texA=0/71.0/255` (mean 0.278). Both straddle the fixed ref `100/255 = 0.392`.
- `preA=255/255.0/255`, `matA=255`: material alpha is not the limiter; the texture alpha is.

`[TreeRoll]` (11:32:23–11:34:12, 5 s windows):
- `profile=0 mul=1.000 ref=0.392` on every window.
- Foliage entries: `tex='planta256'/'kb_ivy2_256'/'newtreeleaves128'` → `fmt=21` (A8R8G8B8), `at=5@100` (FFP `GREATEREQUAL @ 100`), `bl=0:5/6` (vertex alpha disabled at callback entry; pending-state lag before pre-draw flush), `zw=1`, `smp=3/3/2/0.00` (min/mag/mip active, **MIPMAPLODBIAS = 0.00**).
- `lv=1` for all alpha foliage entries in this slice → the captured material texture reports a **single mip level** (no mip chain observed at the callback entry).
- Non-foliage/blend entries (`seville`, `frontyard`, `rollin`, `temple`, …) show `at=5@1` / `matA<255`, i.e. the ref is legitimately lowered only where material alpha is partial; full-alpha foliage keeps `ref=100`.

Sampler conclusion from the new receipt: **no point-filter and no non-zero MIPMAPLODBIAS** is present on the foliage path. H5 (point sampling / bias leak) is ruled out for this capture.

## 3. Code path vs vanilla SA

- Vanilla SA trees are ordinary atomics drawn by the default building/entity pipeline; the game's FFP alpha test + vertex-alpha blend is inherited. There is no tree-specific PS, no soft cutout, no mip-aware compensation.
- `[Tree]`/`[TreeRoll]` show the inherited entry test is `GREATEREQUAL @ 100` (`rw fn=5, ref=100`). Skygfx only overrides alpha test for `TAC_OPAQUE`/`TAC_CUTOUT`; these draws are `TAC_FADED` (refDec=blend), so the fixed ref is inherited, not a skygfx override.
- `TreeAlpha.hlsl` (soft 2x2 VPOS stipple, `kCutoutBandLo/Hi = 0.1/0.75`) would produce a gridded edge, but it is **unbound** in this run (`psBind=0`, `profile=0`, `mul=1.000` on all tree lines). Ruled out for this capture.
- `shaders/ps/VehiclePBR_Modern.hlsl` `main_building` (line ~1230) returns `float4(max(color, 0.0), saturate(diff.a * IN.color.a))` — straight alpha pass-through; no mip boost, no discard. `main_simple`/`main_terrainSplat` likewise have no foliage branch.
- `treeWind.cpp` is an exact no-op at `profile=0 / mul=1.000`.

## 4. Root-cause verdict

**Primary (provable from receipts): H1 — fixed FFP alpha ref 100/255 (0.392) sitting inside the leaf texture's soft alpha range, with no mip-level compensation.**

- Leaf mean alpha is `71/255 = 0.278` (`planta256`) and `125/255 = 0.490` (`kb_ivy2_256`); the ref 0.392 lies between/inside that soft fringe.
- `main_building` passes `saturate(diff.a * IN.color.a)` straight through; the FFP `GREATEREQUAL @ 100` is the sole gate.
- With `lv=1` (single reported mip level), minification has no softer mip to fall back on, so texels near the threshold flip pass/fail on the base texel lattice → isolated holes/rings across the canopy (VEG-09, `veg-O3-treealpha.md`; `shot-batch-S5.md` #9).
- Matches the screenshot signature (dotted/ring lattice, not a 1-px checkerboard).

Contributor (not separable without a receipt): **H2** — `TAC_FADED` keeps `SRCALPHA/INVSRCALPHA` blend ON with depth-write ON, so fringe texels 100..255 blend and overlapping unsorted cards double-blend/occlude, sharpening the stipple (`tac=3 refDec=blend, src=5 dst=6, z=1`).

Ruled out for this capture: H3 (TreeAlpha stipple — unbound), H4 (wind tearing — rigid object-space tilt only), H5 (point sampling / MIPMAPLODBIAS — receipt shows LINEAR-or-better mip filter and bias 0.00).

Low priority / covered by receipt: H6 (detail splat multiply on `newtreeleaves128`/`berrybush1`) — splat alpha is unchanged, FFP test remains sole gate.

## 5. Owner map

| File | Role in this defect | Evidence |
|---|---|---|
| `src/render/buildingPipe.cpp` | PBR building callback: `main_building` alpha output, TAC policy (forced alpha test for OPAQUE/CUTOUT, FADED keeps entry), sampler guard `bldSamplerGuardStage0Mip`, save/restore of alpha func/ref/enable. | `:4490-4560` alpha-test policy; `:2595` PS name table; `:4017` sampler guard; `:3842` fallback selection. |
| `src/render/treeWind.cpp` | TreeAlpha bind decision (`TreeAlpha_Active` requires `profile >= 2`; default profile 0), rolling receipt (`[TreeRoll]`), per-draw receipt (`[TreeAlpha]`). Diagnostic only at profile 0. | `:363-490` roll receipt; `:524-670` bind decision; `:761` draw receipt. |
| `shaders/ps/VehiclePBR_Modern.hlsl` | `main_building` straight alpha pass-through (`saturate(diff.a * IN.color.a)`); no mip-aware boost/discard. | `:1230` return. |
| `src/render/texalpha.cpp` | TAC classification: foliage textures land in `TAC_FADED` (class 3), so entry alpha test/blend is left alone. | class 3 = TAC_FADED in `[Tree]`/`[TreeRoll]`. |
| `src/render/pipelinecommon.cpp` | Shader loading (`GetTreeAlphaPS`), `pipeUploadPBR` (c22/c23 contract). | `buildingPipe.cpp:66-67` extern. |
| `src/extras/texdb.cpp` | Texture raster/mip availability (`lv=1` observed). | receipt `fmt/lv`. |

## 6. Likely fixes (ranked, docs-only proposals)

1. **Mip-aware cutout for TAC_FADED foliage (primary).** Either:
   - activate `TreeAlpha` for foliage (`profile >= 2`, `mul=1.0`) so the PS clips at a profile-scaled ref instead of the fixed FFP 100, or
   - scale the FFP ref by the texture's mip-level mean alpha (`max(meanAlpha_mip, 1e-7f)`), or
   - move the cutout into `main_building` (PS discard on `diff.a < ref_scaled`) instead of relying on the fixed FFP test.
   Preserve `legacyFaithful` bypass and the existing TAC policy for OPAQUE/CUTOUT.
2. **Blend policy for cutout foliage.** For `TAC_FADED` foliage, consider forcing alpha-test-only (blend OFF) around the draw to stop fringe double-blend/occlusion, saving/restoring blend state through all three layers. Medium risk to translucency.
3. **Mip-chain verification.** Receipt shows `lv=1` for foliage textures. Verify whether the raster actually carries mip levels; if not, generate them at load (texdb path) or adjust sampler (already LINEAR-or-better). This addresses minification aliasing but is secondary to the alpha threshold.
4. **No shader churn until a profile decision.** `TreeAlpha.hlsl` and `buildingPipePS.hlsl` need no edit for diagnosis; any shader change requires FXC + `--check-shaders`.

## 7. Hardening / leak / refcount / fault-cleanup pass (docs-only)

Carried from the leak-audit/hardening suite (26 reports) and applied to this path:

| Area | Finding for this path | Hardening note (docs only) |
|---|---|---|
| Alpha-test state | Foliage (`TAC_FADED`) keeps the inherited entry test; OPAQUE/CUTOUT paths already save/restore `savedAlphaRef`/`savedAlphaTestEnable` through RW+D3D9+device. | Any new foliage cutout must save/restore `ALPHATESTFUNCTION`, `ALPHAREF`, `ALPHATESTENABLE`, `ALPHABLENDENABLE`, `ZWRITEENABLE` through all three layers on both normal and fault exits (pattern from `leak-audit-core-hooks.md`, findings 14–19). |
| Sampler state | `bldSamplerGuardStage0Mip` forces mip filter to LINEAR when levels>1; no code writes `D3DSAMP_MIPMAPLODBIAS` (receipt confirms 0.00). | Any new foliage sampler write must guard `D3DSAMP_MIPMAPLODBIAS` with an epsilon and restore the prior tuple; guard all `normalize()` calls with `max(len, 1e-7f)` (SM3.0 NaN propagates as black). |
| COM / shader handles | `GetTreeAlphaPS()` returns a cached `IDirect3DPixelShader9*`; `buildingPBRPS` is a global. No leak observed in this capture. | Release/reset on device reset; mirror null-guard + POD-only SEH fence patterns from `main_hooks.cpp`/`main_scene.cpp` in any new tree wind/alpha TU. |
| Refcount / lifetime | No texture/raster refcount defect proven in this slice; `lv=1` is an observation, not a leak. | Runtime leak/refcount observation still pending (MP11/MP12); static proof only. |
| Fault-path cleanup | A fault mid-foliage-draw can leave alpha func/ref/blend/Z-write in the cutout configuration, speckling the next frame's canopy. | Wrap the entire foliage draw in a POD-only SEH fence that restores saved state on both normal and fault exits. |
| Division safety | Alpha comparisons and mip-mean scaling must not divide by zero. | Use `max(x, 1e-7f)` for all alpha means/refs and sampler bias conversions. |

No code changes were made in this lane; no build, FXC, or deploy was run.

## 8. Validation / open items

- Confirm in the next run that `lv`/`smp` for `planta256`/`kb_ivy2_256`/`newtreeleaves128` remain `1` / `3/3/2/0.00` (or change if mip generation lands).
- Run the A/B: `legacyFaithful=1` (foliage keeps game ref) vs default to confirm the fixed-ref hypothesis produces the observed lattice.
- Collect a `[TreeAlpha]` draw receipt with `profile=2` to validate the soft-cutout alternative before enabling it by default.

Fix type: docs | Duration: 12:13:47-12:21:09 | Files: docs/reports/tree-edge-speckle-analysis.md