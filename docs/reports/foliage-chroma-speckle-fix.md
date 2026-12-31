# Foliage chroma / speckle fix — Red County 23:26:55–23:27:03 (build 2,735,616, preset 14 Maximum)

Date: 2026-12-25 / 2026-12-26 UTC · Fix type: materials · Lane: foliage-chroma-speckle-fix
Write scope: `src/render/treeWind.cpp/.h`, `shaders/ps/TreeAlpha.hlsl`, `shaders/buildingPipePS.hlsl`,
`src/render/bld_variants.cpp/.h`, `src/render/bld_receipts.cpp/.h`, `src/render/buildingPipe.cpp`,
`src/render/texalpha.cpp/.h`, this report.

## 0. Answer in one block

1. **Provable in-scope defect (fixed):** the Q26 arm in `texAlphaVerdict`
   (`texalpha.cpp:272`) classified EVERY alpha-carrying texture that had any zero-alpha texel as
   `TAC_CUTOUT`, even when the texture has a real partial-alpha population. SA foliage is
   soft-alpha (16-level alpha, ~30 % partial texels + holes), so all foliage became `CUTOUT`
   (`tac=2`), `TAC_FADED` became unreachable for foliage, and **the automatic TreeAlpha
   soft-cutout path never bound**: `[TreeAlphaGate] ps=1 active=0 autoSoft=0 tac=1`, every
   `[TreeAlphaBind]` line `psBind=0` for `planta256`/`kb_ivy2_256`/`newtreeleaves128`
   (`tac=2`), `[TreeAlphaMip]` and `[TreeAlphaCfg]` = **0 lines** (preset `treeAlphaMipBoost=1`
   was uploaded by nobody). Foliage was drawn with blend off + a hard alpha test
   (`[BldPbrTexRoll] ha=0`, `[Tree] tac=2 refDec=entry(rwFn=5 rwRef=1)`), on textures with
   **1 mip level** (`[BldMatSamp] newtreeleaves128 levels=1`) → hard, aliased cutout on soft
   leaf cards = the distant-canopy speckle/grain and ref-dependent erosion
   (`GREATER@1` vs `GREATER@100` on the same texture). Fixed by restoring `TAC_FADED` for
   genuinely soft-alpha textures (binary masks with ≤2 % fringe stay `CUTOUT`) and by making
   the TreeAlpha bind gate **per material** (drawn material's texture, not `materials[0]`) in the
   PBR callback.
2. **Pink/magenta + yellow blobs (NOT a foliage-material emitter — out-of-scope preset recommendation):**
   pixel evidence from `gta_sa_KFYZ0uqsU1.jpg` / `gta_sa_2xGACUA449.jpg` / `gta_sa_GEnNXnyk1M.jpg`
   shows a **clipped yellow core** (`R=G=255, B≈165`, e.g. `255,255,169`) with a **magenta fringe
   band** along geometry edges (`250,175,196`, `222,149,178` → `B>G`, `R` near clip) — an additive
   screen-space glow, not an albedo multiply. The run's additive sun-glare draw is live:
   `[SunGlare] cutscene=0 doglare=1 zen=0 zf=4` (25 lines / 4 min), called through the
   `doglare()` hook (`src/core/main_lights.cpp:69`) which forwards to `CVehicle::DoSunGlare`
   with **Z-test disabled (`zen=0`)**; at 07:47–07:55 the sun is low behind the Red County ridge, so
   the glare sprite is drawn over hills/foliage (yellow blob on the hillside, pink/yellow over the
   tree line, small glow under the tree at 07:55). Preset row 14 sets `doglare=1`
   (`src/core/presets_table.cpp:127`). **Recommendation (not changed here, file owned by lane 4):
   set row 14 `doglare` 1 → 0** (keep the `sunGlare` key default-off in Maximum). Verification
   after that change: no `[SunGlare] ... doglare=1` lines / no yellow-magenta sprite.
3. Suspects cleared by data: detail textures are **grayscale A8L8** (`models/Mobile_details.txd`,
   `D3DFMT_A8L8 = 51`, luminance replicated to RGB), leaf textures are A8R8G8B8/DXT5 olive/gray/
   dark-green with **no magenta/yellow texels** (`gta_tree_*.txd`), `main_terrainSplat` is a
   grayscale multiply + `microShade ∈ [0.5,1.5]` (bounded, cannot synthesize saturated chroma),
   stochastic PS (`simpleDetailStochasticPS`/`xboxBuildingStochasticPS`) is **never bound** on the
   PBR path in the window (every `[BldPbrTexRoll]` is `buildingPBRPS`/`terrainSplatPS`), and the
   TreeAlpha PS was provably inactive (`psBind=0` on all 34/64 binds of both runs).

## 1. Log receipts table (run 23:24:35 pid 20320 = `skygfx_dbg_2026-12-25_234702.log`)

| when | receipt (trimmed) | proves |
|---|---|---|
| 23:24:35.380 | `[Preset] applied=Maximum (Default)(14) bp=3 vp=10 cf=8 grade=1` | PBR pipe + preset 14 (detailMaps/stochastic/doglare/treeAlphaMipBoost ON) |
| 23:25:37.612 | `[TreeAlphaGate] ps=1 active=0 autoSoft=0 profile=0 mul=1.000 legacy=0 pipe=3 texAlphaClassify=1 tac=1` | CSO loaded, PBR pipe, gate closed; first tree atomic is bark (OPAQUE) |
| 23:25:37.612–23:27:00 | `[TreeAlphaBind] tex=planta256 tac=2 profile=0 psBind=0 ref=100 fmt=21` (same for `kb_ivy2_256`, `newtreeleaves128`, `newtreeleavesb128`, `kbtree3_test tac=1`, `vegaspalm01_128 tac=1`, `Gen_Log tac=1`, …) — all 34 lines `psBind=0` | every foliage texture classifies **tac=2 CUTOUT**, never `TAC_FADED (3)`; soft-cutout PS binds for none |
| whole run | `[TreeAlphaMip]` = **0**, `[TreeAlphaCfg]` = **0** | `treeAlphaMipBoost=1` (preset) never reaches PS c1.w; TreeAlpha PS never uploaded/bound |
| 23:26:57.670 | `[BldPbrTexRoll] … tex='newtreeleaves128' fmt=21 matA=255 tac=2 ha=0 detail='Detail_Grass' ps=terrainSplatPS \| … sm_redwood_bark tac=1 … ps=terrainSplatPS \| tree19Mi fmt=21 tac=2 ha=0 ps=buildingPBRPS` | foliage tac=2, blend off (`ha=0`); leaf/bark meshes even take the **terrain-splat** PS (detail multiply) instead of TreeAlpha |
| 23:26:57.670 / 23:27:02.666 | `[BldTACRoll] … newtreeleavesb128 tac=2 matA=255 alphaCarrying=1 forceALWAYS=0 … tree19Mi tac=2 … sm_redwood_branch tac=2 … Newtreed256 tac=2 …` | Q26 arm put all A8R8G8B8/DXT5 foliage into CUTOUT; ALWAYS guard working (`forceALWAYS=0`) |
| 23:26:57.883 | `[Tree] pbr tex='newtreeleaves128' matA=7 vtxA=0 hasAlpha=0 ps=1E8788D0 \| rw(… fn=5 ref=1) … tac=2 refDec=entry(rwFn=5 rwRef=1)` | hard cutout entry test kept with `GREATER@1` (matA=7); `ps=1E8788D0` = `terrainSplatPS` (`makePS(207): OK sh=1E8788D0`, 23:25:37.624) |
| 23:26:59.883 | `[Tree] pbr tex='newtreeleaves128' matA=255 … ps=1E8788D0 \| rw(… ref=100) … tac=-` | same texture drawn under `GREATER@100` in another pass → ref-dependent erosion |
| 23:25:57.635 | `[BldIblSamp] newtreeleaves128 s1 tex=0FDFCE78 levels=1 was min=3 mag=3 mip=2 … wrote=1` | detail texture bound on s1 has **1 mip level** → aliased detail at tile 40–160 |
| 23:25:38.874 | `[BldMatSamp] mat0 s0 tex='newtreeleaves128' levels=1 …` | leaf diffuse also 1 level (no mips) |
| 23:26:57.670 | `[BldSplatRoll] … newtreeleaves128 detail='Detail_Grass' tile=40 \| newtreeleavesb128 Detail_Grass \| Newtreed256 Detail_Grass \| desertgryard256 Detail_Grass tile=120 \| desgreengrassmix Detail_Grass` | splat detail multiply is live on foliage and hills in the capture window (CPU gate `bldSplatTerrainOnly=0`) |
| 23:26:51.746 / 23:26:55.748 | `[BldEntity] switch_in … alpha(rw fn=5 ref=100 vtx=1 \| … dev fn=5 ref=1 …)` / `ref=0` | ALPHAREF circulates 1↔100 between passes (context for the two `[Tree]` refs) |
| 23:25:37.622 … 23:26:57.669 | `[SunGlare] cutscene=0 doglare=1 zen=0 zf=4` (every ~10 s) | additive sun-glare draw is live and **Z-test disabled** (preset `doglare=1`) |
| 23:26:57.715 | `[PostFX] ColourFilter_Modern grading: r=1.027 g=0.958 b=0.818 luma=0.311 bright=0.962 tint=0.3`; `[PostFX] DrawIVGrade … gamma=0.70 exposure=1.10` | post chain global & warm; no local material coupling |
| 23:24–23:27 | `[BldPbrTexRoll]` PS values present: `buildingPBRPS`, `terrainSplatPS` only; no `simpleDetailStochasticPS` / `xboxBuildingStochasticPS` | `stochastic=1` is not consumed by the PBR building path (legacy `buildingPipe_selectPS` only, `bld_variants.cpp:121,138`) |

Same receipts re-confirmed in the 23:47:02 pid 21884 run (`skygfx_dbg.log` snapshot): `[TreeAlphaGate]
ps=1 active=0 autoSoft=0 … tac=1` (23:47:23.164), `[TreeAlphaBind] tex=planta256 tac=2 psBind=0`
(23:47:23.165), `newtreeleaves128 tac=2 psBind=0` (23:47:23.178), `[TreeAlphaMip]`/`[TreeAlphaCfg]` = 0,
`[SunGlare] … doglare=1 zen=0 zf=4` (23:47:23.843, 25 lines).

## 2. Root cause detail

### 2.1 Classifier (fixed)

`texAlphaVerdict` (`src/render/texalpha.cpp:272`):

```
zero>0 && !allZero && noPartial                    -> CUTOUT   (mask + <=2% fringe)
zero>0 && !allZero && carriesAlpha(format)         -> CUTOUT   <-- Q26 arm (REMOVED)
all-zero-ish || (zero==0 && noPartial)             -> OPAQUE
else                                               -> FADED
```

The Q26 arm made the middle case unreachable-adjacent for real SA foliage: the leaf TXDs carry 16
alpha levels (`gta_tree_boak.txd` `newtreeleaves128`: 4,757 zero / 4,783 partial / 6,844 opaque
texels; `kb_ivy2_256`: 7,010 / 3,042 / 6,332; `Newtreed256`: 8,326 / 1,617 / 6,441; `sm_redwood_branch`:
7,867 / 8,517 / 0). Every one of them hits the Q26 arm → `CUTOUT` → `TAC_FADED` unreachable for
foliage. The class-G "TAC_OPAQUE forces ALPHAFUNC=ALWAYS and exposes hidden RGB" defect that F2/Q26
addressed is already closed on the policy side by `bldTacOpaqueAlphaGuard` (proven live:
`[BldTACRoll] … alphaCarrying=1 forceALWAYS=0`; `alphaCarrying=0 forceALWAYS=1`), and by `FADED`
blending with the texture alpha so `alpha==0` texels contribute nothing.

### 2.2 Gate (fixed)

`TreeAlpha_Active` keyed the auto soft-cutout bind on the atomic's **first** material texture
(`treeWind.cpp` `treeAlpha_firstTexture`). The PBR mesh loop binds per mesh (per material); a tree
atomic mixing bark (OPAQUE) and leaves (FADED) could gate its leaf mesh on bark or its bark on leaves.
Added `TreeAlpha_ActiveMaterial(atomic, material)` (`treeWind.cpp:261`, declared `treeWind.h:142`)
which resolves the drawn material's texture for both the TAC class and the Q28 texel scale (c1.w),
and uses it in `buildingPipe_bindTreeAlpha` (`buildingPipe.cpp:1424`), the PBR splat-vs-TreeAlpha
selection (`buildingPipe.cpp:4251`) and `bldMeshTreeBind` (`buildingPipe.cpp:4279`). PS2/Xbox call
sites pass their material too (Console profile behaviour unchanged); `material == NULL` is
bit-identical to `TreeAlpha_Active(atomic)`.

### 2.3 What is NOT the emitter (evidence)

- **Detail maps**: `models/Mobile_details.txd` all 14 textures are `depth=16, d3dFormat=51 =
  D3DFMT_A8L8` (luminance + alpha, gray), rasterFormat 0x8000, numLevels=8 in TXD but the D3D9
  texture reports `levels=1` (`[BldIblSamp] … s1 … levels=1`). `main_terrainSplat`
  (`shaders/buildingPipePS.hlsl:251`) multiplies base by `w.x + (w.y*macro + w.z*micro)` (grayscale)
  and by `lerp(1, microShade, detailMix)` with `microShade = saturate(1+(nlBump-nlFlat)*0.5) ∈
  [0.5,1.5]`. A grayscale multiply + bounded shade cannot turn olive/gray foliage into saturated pink
  or yellow. It CAN add aliasing grain because the detail textures have one mip (`levels=1`) while
  sampled at `uv*tile` and `uv*tile*4` (tile 40–160) — see recommendation 2.
- **Leaf albedo**: decoded from `gta3.img` `gta_tree_boak/pine/palm/bevhills.txd` — olive/gray/dark
  green; `newtreeleaves128` A=0 RGB = (62,62,30), `kb_ivy2_256` (2,2,2), `planta256` (2,2,2), `tree19Mi`
  alpha-premultiplied (3,3,3 at A=7); zero magenta/yellow texels in any of them.
- **Stochastic**: only in `buildingPipe_selectPS` (legacy PS2/Xbox paths, `bld_variants.cpp:121,138`);
  PBR callback never selects `simpleDetailStochasticPS` / `xboxBuildingStochasticPS`.
- **TreeAlpha emitter**: provably inactive in the captured run (§1, `psBind=0` on every bind; no
  `[TreeAlphaCfg]`), so the shader was not in the pixel path at 23:26:55–23:27:03. The fix above
  re-enables it for soft foliage only after the classifier fix, with the documented contract
  (`ps_3_0`, c0/c1/c5/c12/c24, AUTO branch + Q28 boost) unchanged.
- **Additive sun glare (out of scope)**: `[SunGlare] … doglare=1 zen=0 zf=4` is the only live
  Z-disabled additive glow in the frame; the screenshot pixels (clipped `255,255,169` core with a
  `250,175,196` magenta fringe band at the hill/foliage silhouette) match an additive flare sprite
  with a warm core and magenta ring, not a material multiply.

## 3. Changes by file (diff)

| File | Change |
|---|---|
| `src/render/texalpha.cpp` | `texAlphaVerdict` (:272): removed the Q26 "any zero on alpha-carrying format → CUTOUT" arm. `zero>0 && !allZero && noPartial (≤2 % fringe)` → CUTOUT stays (any format); all-zero / truly opaque → OPAQUE; everything else, including soft-alpha textures with holes, → **TAC_FADED**. `(void)fmt` keeps the signature; header comment updated. `[TacClass]` receipt (`dxtA`, `bin`), cache, keys, bounds unchanged. |
| `src/render/texalpha.h` | Verdict contract comment updated (Q26 rule removed, rationale). |
| `src/render/treeWind.cpp` | Added `treeAlpha_mipTexSizeTex`, `treeAlpha_materialTexture(atomic, material)`, `treeAlpha_tacClassTex`, `treeAlpha_autoSoftCutoutTex`, `TreeAlpha_ActiveMaterial(atomic, material)` (:261); `TreeAlpha_Active(atomic)` delegates with `NULL`. Active gate also refreshes `s_treeAlphaTexSize` from the drawn material's texture for the Q28 c1.w upload. |
| `src/render/treeWind.h` | Declares `TreeAlpha_ActiveMaterial` (:142) with per-material contract note. |
| `src/render/buildingPipe.cpp` | `buildingPipe_bindTreeAlpha(atomic, material)` (:1424) and `bldMeshTreeBind(atomic, material, …)` (:4279) use the per-material gate; PBR splat-vs-TreeAlpha branch (:4251) uses it too (a FADED leaf mesh inside a mixed atomic takes the soft-cutout PS instead of the Detail_Grass splat); PS2/Xbox call sites pass `material`. |
| `docs/reports/foliage-chroma-speckle-fix.md` | This report. |

Not changed (in scope but no defect found): `shaders/ps/TreeAlpha.hlsl` (AUTO branch math/guards are
correct once the gate opens; `cov=saturate(a/max(effRef,1e-4))`, Bayer 4x4 bounded to (0,1), lift
`ref/alphamul+2/255`; c1.w==0 → lod 0 → boost 1.0 exact), `shaders/buildingPipePS.hlsl` (slope gate
present, bounded), `bld_variants.*`, `bld_receipts.*`.

## 4. Recommendations outside write scope

1. **Pink/magenta + yellow blobs — `src/core/presets_table.cpp:127`** (row 14 `Maximum (Default)`,
   `1, // sun glare ON`): set `doglare` **1 → 0** (or gate `CVehicle::DoSunGlare` behind a new
   preset-default-off key). Receipt proof: `[SunGlare] cutscene=0 doglare=1 zen=0 zf=4` and the
   clipped-core + magenta-fringe pixel signature. Keep the hook code (`src/core/main_lights.cpp:69`)
   as-is so the user-toggleable key still works.
2. **Detail aliasing grain — `src/extras/texdb_detail.cpp` / `Mobile_details.txd`**: the detail
   textures load with `levels=1` while sampled at tile 40–160 on distant hills; generate mips at load
   (or cap `tile`/fade the micro layer with screen-space UV footprint). Measured in this run:
   `[BldIblSamp] newtreeleaves128 s1 tex=0FDFCE78 levels=1`.
3. **`bldSplatTerrainOnly`** (preset row 14 column = 0): with this lane's fix, FADED foliage skips the
   splat via `TreeAlpha_ActiveMaterial`; walls/LOD/bark still rely on the shader slope gate. Leaving
   the column at 0 preserves the current look; setting the key to 1 in the preset would fail-close
   walls with `hasdetail=` if the user prefers.

## 5. Hardening / leak pass

- No new allocations, no heap, no locks: new helpers are pure reads; TAC lookups go through the existing
  memoised `bldClassifyTextureAlphaMemo` cache (hit per mesh).
- NULL-safety: `treeAlpha_materialTexture` checks `material`, `material->texture`,
  `texture->raster`, and falls back to the atomic's first texture; `treeAlpha_mipTexSizeTex`
  guards NULL raster/width/height and clamps to 4096 as before.
- Receipts: no new log tags; existing `[TreeAlphaGate]/[TreeAlphaBind]/[TreeAlphaMip]/[TreeAlphaCfg]`
  caps unchanged (bounded). `[TacClass]` still 64-cap on-change.
- `TreeAlpha_ActiveMaterial` only updates `s_treeAlphaTexSize` when the gate returns true, so the
  PS2/Xbox/legacy/OPAQUE paths keep the pre-Q28 c1.w = 0 behaviour.
- `legacyFaithful`: `treeAlpha_mipOn`/`TreeAlpha_ActiveMaterial`'s callers (`buildingPipe_bindTreeAlpha`,
  `bldMeshTreeBind`) still early-return on `bldLegacyFaithful()`; classifier is skipped in
  `bldMeshTACClassify` under legacyFaithful as before. Default-off semantics of `treeAlphaMipBoost`
  and `bldTacOpaqueAlphaGuard` preserved (classifier change does not touch either key).
- `(void)fmt;` avoids an unused-parameter warning in the modified verdict function.

## 6. Validation

- `tasklist | grep -i gta_sa` → no game process before build.
- `python tools/fast_build.py --check-shaders` → exit **0**, **113 passed, 0 failed** (3.14 s). No
  shader files were modified by this lane.
- `python tools/fast_build.py --fastest` → attempt 1, exit **0** (MSBuild Release|Win32 85.15 s,
  96 shaders up-to-date, 0 failed). `build/obj/Release/{texalpha,treeWind,buildingPipe}.obj`
  recompiled 2026-12-26 00:00:58 UTC; deployed
  `E:\games\gtasa_skygfx_plus\skygfx.asi` = **2,760,704 bytes**, mtime **2026-12-26 00:01:00 UTC**.
- Not run: in-game verification (no game launch in this lane); expected receipts below.

## 7. Expected next-run checks

Search `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (new session banner after 2026-12-26 00:01 UTC):

| Expect | Meaning |
|---|---|
| `[TacClass] name=newtreeleaves128 class=3 dxtA=1 bin=0` (same for `newtreeleavesb128`, `Newtreed256`, `planta256`, `kb_ivy2_256`, `tree19Mi`, `sm_redwood_branch`, `sm_pinetreebit`, `kbtree3_test` stays `class=1` OPAQUE) | classifier restored TAC_FADED for soft-alpha foliage |
| `[TreeAlphaBind] tex=<leaf> tac=3 profile=0 psBind=1 …` (at least for atomics whose materials[0] is a leaf) | auto soft-cutout gate opens |
| `[TreeAlphaMip] key=1 on=1 legacy=0 pipe=3 profile=0 texSize=128 c1.w=128 boost=0.50/max4.00` and `[TreeAlphaCfg] … c1=(1.000,0.392) c24=(…) bind=1 anom=0` | Q28 boost uploaded, TreeAlpha PS active for soft foliage |
| `[BldPbrTexRoll] … newtreeleaves128 fmt=21 matA=255 tac=3 ha=<0/1> detail='Detail_Grass' ps=treeAlphaPS` (previously `ps=terrainSplatPS`, `tac=2`) | leaf mesh takes TreeAlpha PS, not the grass detail multiply |
| `[BldTACRoll]` foliage rows show `tac=3 … forceALWAYS=0` (no longer `tac=2`) | Q26 regression gone; `alphaCarrying=1 → forceALWAYS=0` guard intact |
| `[BldSplatRoll]` no longer lists `newtreeleaves128/newtreeleavesb128/Newtreed256` during tree-heavy frames (hills `desgreengrass*`, roads/`Gen_Log`/bark stay) | splat multiply dropped for soft foliage |
| Visual: distant canopies keep soft edges / fewer holes, no per-texel cutout erosion; `planta256`/`kb_ivy2_256` blends show | speckle fix |
| `[SunGlare] … doglare=1 zen=0` still present unless preset row 14 `doglare` is set 0 | yellow blob + magenta fringe persist until recommendation 1 lands (out of scope) |

Fix type: materials | Duration: 2026-12-25 23:30 - 2026-12-26 00:05 UTC | Files: src/render/texalpha.cpp, src/render/texalpha.h, src/render/treeWind.cpp, src/render/treeWind.h, src/render/buildingPipe.cpp, docs/reports/foliage-chroma-speckle-fix.md
