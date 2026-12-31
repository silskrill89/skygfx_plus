# Vegetation alpha - RAGE (GTA V) survey + our comparison (lane V7)

Read-only source survey. RAGE sources under
`E:/dev(dave)/releases/GTASource/rage/GTAV Source/src/dev_ng/`; our sources under
`C:/Dev/shaisse_hub/skygfx_plus/`. No code was changed for this report.

## Convention note (T0-T9)

There is **no literal `T0`-`T9` alpha enum in this checkout**. A repo-wide grep
for `\bT[0-9]\b` finds only unrelated lane/step labels: the simplify ladder
`T1`-`T20` (`docs/MASTER-TODO.md:181-200`), SSAO temporal stages `T5`/`T7`
(`src/render/postfx.cpp:5103-5108`, `shaders/ps/SSAO_Temporal.hlsl:307,315`) and
the tonemap equation tags `T1`-`T10` (`docs/reports/rage-source-tonemap.md:47-99`).
The only named alpha classifier in-tree is **TAC**
(`src/render/vehiclePipe.cpp:211-216`). This report therefore compares against
TAC, and `T0`-`T4` below are ids local to its matrix rows, not an existing enum.

---

## 1. RAGE rules (file:line)

Tree anchors are in `game/shader_source/Vegetation/Trees/trees_common.fxh`
unless stated otherwise.

### 1.1 Cutout / alpha-test threshold

- **V1. Foliage alpha is never written and never blended; it is converted to
  coverage or discarded.** Source comment: "The alpha for trees is not written,
  nor is it blended, so we can convert it to coverage" (`:561-562`, repeated
  `:574-575`).
- **V2. The cutout test is per-material**: `AlphaScale * materialAlpha *
  textureAlpha` against an `AlphaTest` slider, not a fixed engine ref.
  `DiffuseColour.a = convertAlphaToCoverage(AlphaScale * alpha * DiffuseColour.a)`
  (`:1916`), `rageDiscard(DiffuseColour.a <= AlphaTest)` (`:1923`). Defaults:
  `AlphaScale` 1.0 (`:478-485`), `AlphaTest` 0.0 (`:487-494`).
- **V3. Low-quality mode biases the test by +0.07** to reduce shimmer:
  `rageDiscard(DiffuseColour.a <= AlphaTest + 0.07f)` (`:1920-1921`).
- **V4. SM4+ doubles alpha before testing** because MSAA resolve otherwise makes
  foliage too transparent: `convertAlphaToCoverage` returns `alpha * 2.0`
  (`:558-569`); SM3 returns alpha unchanged (`:566-568`).
- **V5. Grass uses its own ref**: `clip(int(alphaCmp >= grass_alphaRef)-1)`
  (`grass_batch.fx:1333`; PS3 comment says `AlphaRef = 48.0f`, `:1320`). LOD2
  grass uses a fixed 150/255: `const float alphaRef = 150.0f/255.0f`
  (`grass.fx:1646-1648`).
- **V6. Tool/imposter paths use a hard ref**: `AlphaTestEnable = true;
  AlphaRef = 90; AlphaFunc = GREATEREQUAL` (`:2859-2861`); billboard imposter
  kills at `billboard_alphaRef` (`billboard_nobump.fx:207-211`).
- **V7. Deferred tree technique disables the hardware alpha test**
  (`AlphaTestEnable = false`, `:2880`) - cutout is PS discard, not the
  fixed-function test.

### 1.2 Dithered / soft fading

- **V8. LOD fades use a screen-space alpha range + checkerboard discard, not
  blend**: `treeAlphaRange = float2(0.1,.75)` (`:609-613`); discard
  `(a < 0.75) && (SSAIsOpaquePixelFrac(pos) || a <= 0.1)` (`:2225`, `:2298`,
  `:2330`), then remap `(a-x)/(y-x)+1/255` for survivors (`:2211`, `:2332`).
- **V9. The stipple is a 2x2 checkerboard from pixel position**:
  `SSAIsOpaquePixelFrac(vPos) = frac(dot(vPos,.5f)) < .5f`
  (`game/shader_source/common.fxh:3307-3309`).
- **V10. The generic fade discard is a 2x2 ordered pattern and is SM4+ only.**
  `uint2 iPos = uint2(vPos) % uint2(2,2); float fadeVal = fadeParams[iPos.x +
  2*iPos.y]; rageDiscard(extraFlag && fadeVal < 1);`
  (`common.fxh:3323-3330`); the SM3 branch is an empty function
  (`common.fxh:3335-3342`).
- **V11. A randomized-dither variant exists but is compiled out**:
  `#define RANDOMIZED_DITHER (0)` (`:29`), implementation `:2071-2078`.
- **V12. Grass fades with the same stipple**: `ConvertToCoverage` multiplies by
  `gAlphaToCoverageScale` only on SM4+ (`grass_batch.fx:486-492`); discard is
  skipped when MSAA scaling is active - "MSAA case doesn't need discard"
  (`:633-635`).

### 1.3 Alpha-to-coverage

- **V13. Tree "SSTAA" supersamples alpha 4x along ddx/ddy, tests each sample
  against `AlphaTest`, and emits a 4-bit coverage mask**:
  `GetDiffuseAlphaCoverage` (`:1802-1899`); four `tex2D` at derivative offsets
  (`:1812-1830`), `step(AlphaTest, subSample)` (`:1843`), discard if empty
  (`:1846`), `stepVal *= float4(1,2,4,8)` (`:1849`). The SM5 variant uses
  `EvaluateAttributeAtSample` per MSAA sample and sets bits (`:1869-1888`).
- **V14. Coverage is returned through the GBuffer coverage channel**:
  `result.coverage = Coverage` (`:2100-2102`); the technique uses
  `PS_GBUFFER_COVERAGE` (`:2988`), which is `ps_5_0` when `GBUFFER_COVERAGE`
  (`common.fxh:342-349`), with `uint coverage : SV_Coverage`
  (`game/shader_source/Lighting/lighting.fxh:129`).
- **V15. SSTAA is PC+SM4 only**: "SSTA is pretty expensive ... We'll leave it
  enabled on PC for now" (`:112-115`).
- **V16. Hardware alpha-to-coverage is a blend-state field, not a shader
  output**: `grcBlendStateDesc::AlphaToCoverageEnable`, `AlphaToMaskOffsets`
  (`rage/base/src/grcore/stateblock.h:190-229`); mask constants
  `ALPHATOMASKOFFSETS_DITHERED = 0x87`, `..._SOLID = 0xAA`
  (`rage/base/src/grcore/effect_values.h:143-150`).
- **V17. Grass pass1 enables alpha-to-coverage and selects the dither
  pattern**: `bsDesc.AlphaToCoverageEnable = debugEnableAlphaToMask1;
  bsDesc.AlphaToMaskOffsets = ... DITHERED : ... SOLID`
  (`game/renderer/PlantsMgr.cpp:1277-1278`), in a stencil-masked pass
  (`:4584-4618`; stencil `CMP_EQUAL` + `STENCILOP_REPLACE`, `:1233-1240`).
- **V18. PS3 has no alpha test in MRT mode**, so grass emulates it with a
  64x64 stipple texture (16x16 subtiles): `grass_batch.fx:1317-1330`,
  implementation `AlphaToMaskTex`/`AlphaToMask` (`:443-479`).
- **V19. On 360 the alpha-to-mask dither is disabled** to match PS3: "360:
  don't dither, make it look the same on both platforms" (`:2881-2884`).

### 1.4 Blend / premultiplied policy

- **V20. Foliage is opaque-with-cutout in the GBuffer; there is no
  premultiplied-alpha foliage blend.** The only premultiply references in
  `game/shader_source` are Scaleform UI (`Util/scaleform_shaders.fx:25`,
  `:205-208`) and a postfx band-aid (`PostFX/postfx.fx:2656`).
- **V21. Imposter billboards disable both alpha test and blend, and draw
  two-sided**: `CullMode = None; AlphaTestEnable = false;
  AlphaBlendEnable = false;` (`:3356-3367`). LOD2 billboards also force
  `CullMode = None` (`:2891`, `:2934`).
- **V22. Grass pass1 stages the SRCALPHA/INVSRCALPHA pair but disables blending**
  (cutout, not blend), writing only RGB to RT0: `bsDesc.BlendRTDesc[0].
  BlendEnable = FALSE; SrcBlend = BLEND_SRCALPHA; DestBlend =
  BLEND_INVSRCALPHA; RenderTargetWriteMask = COLORWRITEENABLE_RGB`
  (`PlantsMgr.cpp:1257-1262`). Pass2 is a mask/stencil pass, not a colour
  blend (blend only on the self-shadow MRT when `WRITE_SELF_SHADOW_TERM`):
  `:1484-1523`.
- **V23. In the mirror pass, cutout may use hardware alpha test at ref 128/255
  while alpha-blending passes are forced to `BS_Default` (no blend)**:
  `RenderPhaseMirrorReflection.cpp:101-104`, `:802-813`.

### 1.5 Sorting / pass assignment

- **V24. Pass sort conventions**: `RPASS_VISIBLE` `SORT_ASCENDING_PEDS_BIASED`,
  `RPASS_LOD` `SORT_ASCENDING`, `RPASS_CUTOUT` `SORT_DESCENDING`,
  `RPASS_DECAL` `SORT_ASCENDING`, `RPASS_FADING` `SORT_DESCENDING`,
  `RPASS_ALPHA` `SORT_DESCENDING`, `RPASS_WATER` `SORT_DESCENDING`,
  `RPASS_TREE` `SORT_ASCENDING` (`game/renderer/renderListGroup.cpp:48-55`).
  Ascending on the distance sort value = near-to-front (early-Z); descending =
  far-to-near (blend correctness).
- **V25. Trees are routed exclusively to RPASS_TREE and never to the normal
  visible/LOD/fading passes**: `PostScan.cpp:1633-1639` ("if tree type object
  then add to tree pass and skip to next object"), fading objects to
  `RPASS_FADING` (`:1641-1647`), and objects below `ALPHA_CULL_THRESHOLD` are
  dropped first (`:1623-1630`).
- **V26. Tree sorting defaults ON but is toggleable**:
  `bool g_SortTreeList=true;` (`Renderer.cpp:229`), extern `Renderer.h:57`.
- **V27. Trees are split into opaque and cutout buckets, and the cutout bucket
  can request sub-sampled alpha**: `RPASS_TREE` + `RB_OPAQUE` / `RB_CUTOUT`
  (`RenderListBuilder.cpp:137-138`), `RENDERFLAG_CUTOUT_USE_SUBSAMPLE_ALPHA`
  (`:192`).
- **V28. Tree imposter fade is driven by the same distance sort value**, so the
  sort key doubles as the LOD/fade key: `RenderListBuilder.cpp:2588-2594`,
  `PostScanDebug.cpp:1441`.

---

## 2. Comparison with our conventions

### Our classifier: TAC

- Enum: `TAC_UNKNOWN=0`, `TAC_OPAQUE=1`, `TAC_CUTOUT=2`, `TAC_FADED=3`
  (`src/render/vehiclePipe.cpp:211-216`); rationale in `:196-210` (SA TXDs carry
  unused DXT3/5 alpha; blending them dissolved body panels).
- Verdict is applied per draw at `:4296-4314`; the alpha-test policy at
  `:4328-4359`: **CUTOUT = `GREATER` at ref `0x60` (96/255)**, OPAQUE = `ALWAYS`,
  FADED/UNKNOWN keep the entry test.
- TAC currently reaches only the PBR building path: `src/render/buildingPipe.cpp:1386`
  (`TAC (texAlphaClassify) ... PBR yes`).

### Our tree path

- PS clip: `if(saturate(aOut * treeAlpha.x) < treeAlpha.y) discard;`
  (`shaders/ps/TreeAlpha.hlsl:128-136`), `aOut = tex.a * color.a * colorScale.x`
  (`:134`). CPU moves the FFP ALPHAREF by `1/alphamul` so both halves express
  the same inequality (`TreeAlpha.hlsl:17-30`).
- Profiles (PC 0.625 / PC+ 1.0 / Console 4.0) and the "Console only binds the
  PS" rule: `TreeAlpha.hlsl:12-15`, `:32-39`.

### Our grass path

- `ZWRITEENABLE FALSE`, `ZTEST TRUE`, `SRCALPHA/INVSRCALPHA`, then
  `ALPHATESTFUNCTIONREF 0` + `ALPHATESTFUNCTIONALWAYS` (`src/render/PC_PlantsMgr.cpp:497-506`);
  restore `GREATEREQUAL` @ 0 at `:621-626`. `dualPassGrass` is a config toggle
  (`src/skygfx.h:355`).

### The pipe-wide pin

- `pipeEnterAlphaMode` re-asserts the canonical pair `SRCALPHA/INVSRCALPHA`
  (`src/render/pipelinecommon.cpp:1937-1940`), `BLENDOP_ADD` (`:1944`),
  vertex-alpha baseline off (`:1952-1953`), and `ALPHATESTENABLE TRUE`
  (`:1994`), plus the ref 0 -> 1 bump (`:1989-1992`).

### Where that differs from RAGE

| Axis | RAGE | Ours | Delta |
|---|---|---|---|
| Alpha meaning | Per-material alpha scale x texture alpha vs per-material ref (V2) | TAC class per texture; CUTOUT forces GREATER @ 96; tree alphamul/ref (V-comparison above) | RAGE keeps artists' ref; ours overrides per class - good for body panels, can over-cut fronds |
| Card blend | None - opaque GBuffer + coverage/discard (V1, V20) | Pipe pin forces SRCALPHA/INVSRCALPHA + alpha test on every draw (pin above) | **Pin wins over material**: additive corona cards get opaque black backgrounds (`docs/artifacts/alpha-defects.md` #1-2, #11-18) |
| Fade | Alpha-range checkerboard discard (V8-V10) | No stipple fade; FFP ref only; grass ref 0/ALWAYS | Missing soft LOD fade; ref 0 accepts invisible texels (the solid-black potted plant noted at `pipelinecommon.cpp:1960-1966`) |
| Coverage | SSTAA 4-tap mask on SM5, hardware A2C for grass (V13-V17) | None (no MSAA, ps_3_0 has no `SV_Coverage`/uint bit ops) | **SKIP**; approximate with ordered dither |
| Sorting | Dedicated RPASS_TREE ascending; fading/alpha descending (V24-V25) | SA/RW submission order; no foliage pass; dual-pass gate `src/render/vehiclePipe.cpp:1469` | Partial - no near-to-far cutout ordering |

Foliage symptoms in our captures: flat-yellow canopies with a correct silhouette
(`alpha-defects.md` #4-10) mean the cutout works and colour/lighting is lost;
palm-frond erosion (#3) points at the ref derived from the atomic user value
(`src/render/buildingPipe.cpp:410-411`); grass flat-yellow (#10) points at the
plant pass (`PC_PlantsMgr.cpp:504-505`). RAGE's per-material alpha scale (V2) is
the closest reference design for all three: one alpha value, one ref, no global
pin.

---

## 3. Candidate matrix rows (5)

Format: `id | feature | RAGE | CE | ours | verdict | effort`
(RAGE = GTA V, CE = CRYENGINE 5; effort S < 1 day, M 1-3 days, L > 3 days.)

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| T0 | Per-material cutout threshold (alpha scale x tex alpha vs ref) | `AlphaScale * alpha * tex.a` vs `AlphaTest` slider, default ref 0 (`trees_common.fxh:478-494, 1916-1925`) | `clip(diffuse.a - alphaTest)` (`Vegetation.cfx:807-818`) | TAC_CUTOUT forces `GREATER` @ `0x60` (`vehiclePipe.cpp:4343-4352`); tree CPU ref/alphamul (`TreeAlpha.hlsl:128-136`) | **PORT** - honour the material ref for foliage, keep TAC only for the unused-channel case | S-M |
| T1 | MSAA alpha-to-coverage for leaf cards | SSTAA 4-tap mask via `SV_Coverage` (`trees_common.fxh:1802-1899, 2988`); grass `AlphaToCoverageEnable` (`PlantsMgr.cpp:1277-1278`) | none - plain clip | none (ps_3_0, no MSAA) | **SKIP** real A2C; **PORT** ordered-dither approximation | S (dither) / L (A2C) |
| T2 | Soft LOD fade for foliage | `treeAlphaRange (0.1,0.75)` + checkerboard discard + 2x2 fade (`trees_common.fxh:609-613, 2220-2241`; `common.fxh:3307-3343`) | none | no stipple fade; FFP ref only | **PORT** - 2x2 VPOS dither is ps_3_0-cheap | S |
| T3 | Blend policy for foliage / effect cards | No blend, no alpha write for trees (`trees_common.fxh:561-575`); grass pass1 blend off (`PlantsMgr.cpp:1257-1262`) | standard alpha blend + clip | `pipeEnterAlphaMode` pins SRCALPHA/INVSRCALPHA + atest TRUE for every draw (`pipelinecommon.cpp:1937-1994`) | **FIX** - restore the material blend pair for additive/foliage draws | M |
| T4 | Foliage pass assignment and sorting | Dedicated `RPASS_TREE` ascending (front-to-back), fading/alpha descending, trees excluded elsewhere (`renderListGroup.cpp:48-55`; `PostScan.cpp:1633-1647`) | object-manager LOD, material batching (`Vegetation.cpp:777-789` per CE report) | submission order, no foliage pass; dual-pass gate (`vehiclePipe.cpp:1469`) | **PARTIAL** - add near-to-far cutout ordering | M |

---

## 4. Limits

- Shader sources and the grass/tree render-state slice of `PlantsMgr.cpp` were
  read; tree blend states in the GBuffer phase were inferred from the shader
  contract (V1, V7) and the technique blocks, not from a capture.
- RAGE is an SM5 + MSAA target. Our ps_3_0 pipeline has no `SV_Coverage`, no
  compute, and no uint bit ops, so V13-V17 are context, not port targets.
- CE anchors come from `docs/reports/cryengine-vegetation-terrain.md` (CE5),
  not from a fresh CE source read.
- Absence of a defect in `alpha-defects.md` means "not seen in the sample",
  not "not in the set".

Fix type: veg-alpha | Lane V7 | Read-only | Files: docs/reports/veg-V7-alpha.md
