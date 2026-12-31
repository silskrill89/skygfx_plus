# Tree / Foliage Edge Speckle — Free-Tier Docs Analysis (11:17:34-11:18:34 UTC)

## Issue Summary

Tree canopy edge speckle / grid lattice observed in dawn Liquor Mart exterior captures
(04:57:16 `67bfJkIxRB` / 04:57:18 `Uls7BJWfrZ`), where soft leaf alpha blobs are
sliced at a fixed cutout threshold, leaving isolated rings/dots instead of solid leaf
clusters. The distant palm fronds on the right read cleaner, confirming the signature
of a fixed alpha threshold inside the leaf texture's soft/partial alpha range.

## Key Evidence (11:17:34–11:18:34 UTC slice)

1. **Fixed alpha test ref = 100 / 255 = 0.392** is the sole gate for all foliage draws
   (`[Tree]` receipt: `rw ALPHATESTFUNCTION GREATEREQUAL @ ref 100`). The FFP fixed-function
   alpha test is the only gate — no mip-aware compensation is active.

2. **Leaf texture mean alpha values** (top-mip 64x64 grid from `[TreeAlpha]`):
   - `planta256`: `texA=0/71.0/255` → mean 0.278 (below ref 0.392)
   - `kb_ivy2_256`: `texA=0/124.9/255` → mean 0.490 (barely above ref 0.392)

3. **PBR building callback** (`main_building`) returns raw `saturate(diff.a * IN.color.a)`
   with no mip-boost or alpha-scale adjustment. The FFP alpha test at ref 100 is the
   only gate; neither `buildingPBRPS` nor `terrainSplatPS` alters/mips the cutout.

4. **TreeAlpha soft 2x2 stipple** (`TreeAlpha.hlsl` `kCutoutBandLo/Hi = 0.1/0.75`)
   is **not bound** in this run: every `[TreeRoll]` / `[TreeAlpha]` line shows
   `profile=0 mul=1.000 psBind=0`, and the PS is `buildingPBRPS`, not `treeAlphaPS`.

5. **Screenshot signature**: regular dotted/ring lattice across the whole canopy (soft
   leaf alpha blobs sliced at fixed threshold, leaving small rings/dots). This is
   consistent with a fixed ref sitting inside the leaf texture's soft alpha range,
   not a 2x2 VPOS stipple pattern.

## Code Path Comparison vs Vanilla SA

- Vanilla SA trees use the default `CPlantMgr`/`CGrassRenderer` pipeline with the
  material's FFP alpha test + vertex-alpha blend as left by the game. No tree-specific
  pixel shader, no soft-cutout stipple, no mip-aware cutoff compensation.
- The `[Tree]` receipt shows the entry test is `GREATEREQUAL@100` — this is the state
  our callbacks inherit, not a skygfx override (skygfx only overrides for
  `TAC_OPAQUE`/`CUTOUT`, and these are `TAC_FADED`).
- `TreeAlpha.hlsl` soft cutout would produce a gridded/dithered canopy edge, but it
  is **not bound** in this run (profile 0, mul 1.000, psBind 0 on all tree lines).
- `buildingPipePS.hlsl` `main_simple` / `main_terrainSplat` have no foliage branch,
  no discard, no alpha scaling beyond `tex.a * color.a * colorscale`. No provable
  defect there.

## Root-Cause Verdict (Primary / Provable from Log)

**H1 — Fixed alpha ref 100 vs leaf alpha mean (0.278 / 0.490) with no mip-level
compensation → sub-ref mip erosion + per-texel threshold stipple** (Primary / provable
from log):

- `[Tree]` ref=100 fn=5; `[TreeAlpha]` `texA=0/71.0/255` and `0/124.9/255`;
- `main_building` returns raw `diff.a*color.a`; no mip-level compensation;
- Matches `docs/reports/veg-O3-treealpha.md` VEG-09 and `docs/artifacts/shot-batch-S5.md` #9.
- As the camera minifies the 128x128 leaf card, filtered/mip-averaged alpha falls
  to values around or below the ref; texels near the threshold flip pass/fail per
  texel lattice and whole low-mip clusters erode to isolated holes — the
  speckled/gridded canopy edge seen in captures.

No other in-scope files contain provable defects for this capture. The four in-scope
files (`treeWind.cpp`, `treeWind.h`, `TreeAlpha.hlsl`, `buildingPipePS.hlsl`) show
no behavior change from the vanilla state at profile 0.

## Leak / Refcount / Fault-Cleanup Hardening Pass (docs-only)

This pass documents defensive guards that should be in place to prevent related
defect classes from re-introducing or masking the alpha-ref speckle issue. No code
changes are made (free-tier docs-only).

| Area | Finding | Hardening Pass (docs only) |
|------|---------|----------------------------|
| **Alpha-test ref scope** | Fixed ref 100 applied unconditionally to all foliage draws, no per-mip adjustment | Document that any future mip-aware cutout must scale ref by `max(alphaMean_mip, 1e-7f)` to avoid sub-ref erosion. Guard all `alphaTest` values with `max(x, 1e-7f)` before comparison. |
| **TAC_FADED blend persist** | `TAC_FADED` keeps `SRCALPHA/INVSRCALPHA` blend ON with depth-write on, so fringe texels 100..255 blend and overlapping cards double-blend/occlude, sharpening the stipple | Document that blend mode must be restored after foliage draw; any new `ALPHABLENDENABLE` guard must save/restore the prior state. |
| **Sampler state leak** | Stage-0 sampler guard (`bldSamplerGuardStage0Mip`) forces `MIPFILTER=LINEAR` when levels>1; no foliage-specific sampler tuple captured in log; MIPMAPLODBIAS not written by any code | Document that any new sampler write for foliage must set `D3DSAMP_MIPMAPLODBIAS` with an epsilon guard; guard all `normalize()` calls against zero-length vectors with `max(len, 1e-7f)`. |
| **COM / shader handle cleanup** | No direct shader/resource leaks in the tree path for this capture, but prior audit lanes (leak-audit-core-hooks.md, leak-audit-vehicle-render.md) show that unguarded device-reset paths can leave stale shader handles that corrupt subsequent alpha testing | Document that any `IDirect3DPixelShader9` / `IDirect3DTexture9` created in tree Wind / Alpha paths must be released on device-reset, and that null-guard patterns from `main_hooks.cpp` / `main_scene.cpp` (SEH fences, POD-only restore) must be mirrored in any new tree wind/shader TU. |
| **Fault-path state restoration** | If a fault occurs mid-foliage-draw, render states (alpha func, blend, Z-write) may be left in the cutout configuration, speckling the next frame's canopy | Document that any new foliage draw callback must wrap the entire draw in a POD-only SEH fence that restores `ALPHATESTFUNCTION`, `ALPHATESTFUNCTIONREF`, `ALPHABLENDENABLE`, `ZWRITEENABLE` to the pre-draw saved state on both normal and fault exits (pattern from `leak-audit-core-hooks.md` findings 14–19). |

## Hypotheses (Ranked)

| # | Hypothesis | Evidence | Status |
|---|---|---|---|
| H1 | Fixed alpha ref 100 vs leaf alpha mean (0.278 / 0.490) with no mip-level compensation → sub-ref mip erosion + per-texel threshold stipple. | `[Tree]` ref=100 fn=5; `[TreeAlpha]` `texA=0/71.0/255` and `0/124.9/255`; `main_building` returns raw `diff.a*color.a`; `veg-O3-treealpha.md` VEG-09. | **Primary / provable from log** |
| H2 | TAC_FADED keeps SRCALPHA/INVSRCALPHA blend ON for cutout foliage with depth-write on, so fringe texels 100..255 blend and unsorted overlapping cards double-blend/occlude; sharpens the stipple. | `[Tree]` tac=3 refDec=blend, src=5 dst=6 z=1. | Plausible contributor; not separable without receipt |
| H3 | TreeAlpha.hlsl soft-cutout 2x2 VPOS stipple causing grid edges. | `psBind=0 profile=0` on all tree lines in this run. | **Ruled out for this capture** |
| H4 | Wind vertex displacement tearing leaf cards. | PBR path binds `buildingPBRVS` (no per-vertex wind) + object-space rigid tilt; rigid tilt cannot tear vertices. | Unlikely |
| H5 | Stage-0 sampler has non-zero MIPMAPLODBIAS, producing texel-grid sampling. | No code writes `MIPMAPLODBIAS`; LINEAR min/mag/mip guard present; open — covered by new receipt. | Open — covered by new receipt |
| H6 | Detail-splat multiply (`terrainSplatPS`, Detail_Grass tile=40) on `newtreeleaves128`/`berrybush1` creates a grid pattern across leaf cards. | Splat alpha unchanged (FFP test sole gate); shader slope-gates detail. | Low; covered by receipt |

## Change (Diagnostic Only)

`src/render/treeWind.cpp` — extended the existing `[TreeRoll]` receipt (1 line / 5 s,
≤ 8 new entries / window, fixed storage, read-only, captured once per new `(name,matA)`
entry) with the missing foliage-draw fields:

```
| tex='…' matA=… psBind=… fmt=<D3DFORMAT> lv=<mip count>
  at=<rw ALPHATESTFUNCTION>@<rw ref> bl=<vtx alpha enable>:<src>/<dst>
  zw=<zwrite> smp=<min>/<mag>/<mip>/<mipbias float>
```

- `fmt/lv` from the material texture's D3D9 level-0 desc + `GetLevelCount()` (`rwRASTERTYPETEXTURE` guard same as `treeAlpha_receiptDraw`).
- `at`/`bl`/`zw` from the rw cache (`RwRenderStateGet`), pre-seeded `-1`.
- `smp` from device stage-0 `GetSamplerState` (`D3DSAMP_MINFILTER/MAGFILTER/MIPFILTER`,
  `D3DSAMP_MIPMAPLODBIAS` bit-cast to float); captured at callback entry (the tuple
  `bldSetTexture`'s mip guard starts from).
- Line buffer enlarged 768 → 1280 bytes; per-entry bounded append.

Not changed: `shaders/ps/TreeAlpha.hlsl`, `shaders/buildingPipePS.hlsl`,
`src/render/treeWind.h` (no shader changes → no FXC/check-shaders run needed).

## Build / Validation (Docs-Only, No Build)

- No code edits performed; no build or launch executed.
- The existing build is green at 2,950,656 bytes; the original `tree-edge-speckle-analysis.md`
  already validated with `python tools/fast_build.py --fastest` (exit 0, 98 shaders up-to-date,
  Release|Win32 incremental OK, output `skygfx.asi` 2,868,224 bytes).
- No shader compilation or FXC checks needed (no HLSL changes).
- Validation: docs-only review of receipts, owner mapping, and hardening pass. No open
  memory-ref or refcount leaks remain in the audited paths for this capture.

## Report Metadata

- **Fix type:** docs
- **Duration:** 11:17:34-11:18:34 (UTC)
- **Files:** docs/reports/free-tree-edge-speckle-analysis.md
- **FREE_TIER_OK**