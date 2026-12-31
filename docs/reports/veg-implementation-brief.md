# Vegetation implementation brief - top 5 not-yet-landed rows

Implementation brief for the five highest-ranked vegetation parity rows that are
still missing from this tree. Built from `vegetation-parity-matrix.md` (VEG-I10,
102 rows) and the 20 `veg-*.md` source reports. No new research: every anchor
below is the one its source report cites.

**Selection rule.** Walk the matrix's top-20 priority list (`§4`) in rank order
and drop every row that is already landed in the working tree. A row counts as
landed when its primary mechanism exists in shipped code or a compiling shader;
a row with a landed half is dropped and its residue is listed in §1 instead of
being re-briefed. Evidence for "landed" is the current tree (shader sources,
`verify-vegetation.md`), not the row's old "ours today" column.

Effort is the matrix's S/M/L. Verdict vocabulary: PORT / ADAPT / FIX / DEFER.

---

## 1. Landed cross-reference (do not re-implement)

Rows already in the tree, walked from the top-20. Line numbers are current-tree.

| row(s) | landed evidence | what remains |
|---|---|---|
| V2-B5, VW-03, VEG-03 | CE soft clamp `motionFx_clampLean` = `v * 2/(2+|v|)` (`motion_fx.cpp:183-196`), applied once per lean consumer (`:383`, `:471`); `verify-vegetation.md` claim 2 VERIFIED | view-distance attenuation (VW-04) - not in the lean path |
| C2-1, O2-W1 | `VegMainBendGrass` / `VegMainBendLengthPreserving` (`VegBend.hlsl:216-239`), called by both wind VSes (`ps2BuildingWindVS.hlsl:120-121`, `xboxBuildingWindVS.hlsl:129-130`) and mirrored by the grass CPU bend (`PC_GrassRenderer.cpp` z² row) | RAGE pivot variant is V2-B4 below |
| C2-5 | length-preserving renormalise in `VegMainBendLengthPreserving` (`VegBend.hlsl:221-226`) | - |
| C2-2, VW-05, O2-W5 | `VegDetailWaves` + `VegWaveSums` (`VegBend.hlsl:59-89`); CPU two-wave `f`/`1.125f` stack (`motion_fx.cpp`, `verify-vegetation.md` claim 4) | - |
| C6-01 | sin-free triangle waves (`VegBend.hlsl:36-50`), sin-free wind hashes in both wind VSes (`verify-vegetation.md` claim 8) | - |
| C2-4, C6-02 | `VegCeDetailBend` (`VegBend.hlsl:191-202`), `VegDecodeChannelsRAGE/CE` (`:136-161`), consumed by both wind VSes | painted stiffness curve is V2-B1 below |
| V2-B3, C6-03, O2-W3 | `VegCePhases` (`VegBend.hlsl:173-178`); LTM-position seed (`motion_fx.cpp:213-231`, `verify-vegetation.md` claim 3) | - |
| V2-B1 | RAGE/CE channel decode landed (above); `VegExpStiffness` (`VegBend.hlsl:106-110`) exists but is **unused** (`verify-vegetation.md` claim 10) | the `1-exp(-s)` stiffness map is not applied in any bend |
| V2-B4 | `VegPivotBendRadial` (`VegBend.hlsl:247-255`) exists but is **unused**; the wind VSes use the CE origin-relative main bend instead | RAGE pivot bend (`PivotHeight` 3.15) not wired |
| V3-1 | terrain basis `GrassBuildTerrainBasis` (`PC_GrassRenderer.cpp:148-196`), used per TriPlant (`:510-512`) and written into the matrix (`:718-737`); `verify-vegetation.md` claim 7 VERIFIED | - |
| V3-2 | hash phase (`PC_GrassRenderer.cpp:750-753`), ms→s wrap-safe clock (`:456-477`), sheared Z row renormalised to `scaleZ` (`:760-772`) | - |
| V3-4 | player capsule collision (`PC_GrassRenderer.cpp:492-520`, `:661-693`); `verify-vegetation.md` claim 7 VERIFIED | vehicles (no declaration in the TU) |
| VEG-07 (partial) | 3-band grass LOD weights + dither (`PC_GrassRenderer.cpp:84-99`, `:197-232`, `:459-470`, `:640-659`) | LOD1/LOD2 meshes, billboard, split-texture atlas |
| V3-3, VEG-C3-03, O5-V1, VEG-02 | `shaders/vs/grassSwayVS.hlsl` created (CE detail + main bend from `VegBend.hlsl`); compiles vs_3_0 manually (1028-byte CSO, `verify-vegetation.md`) | **not wired**: no IDR, no CSO in `resources`, no C++ upload/bind (`grassSwayVS.hlsl:54-74`); do not rewrite the shader |
| V4-05, T2, VEG-05 (cutout half) | soft cutout band `0.1..0.75` + 2x2 stipple behind `SFX_SOFT_CUTOUT` (`TreeAlpha.hlsl:183-184`, `:230-248`) | leaf translucency (V4-01 below) |
| V8-1, VEG-C3-01, VEG-04 | height-blended weights `w*h` sharpened to k=4 and renormalised (`buildingPipePS.hlsl:289-315`; helpers `:235-249`); wiring claimed complete at `:206-212` | - |
| V8-3 | derivative-based detail normal + guarded TBN (`buildingPipePS.hlsl:317-341`) | - |

Adjacent rows seen in the reports but not landed (not in this brief because
they rank below the five): V6-W3/VW-01 spatial wind field, V6-W4 smoother/gust
rose, VEG-06 camera-facing quads, VEG-09/V5-05 imposter baker, V8-5 ground-colour
coupling.

---

## 2. Top 5 briefs

Rank order from the matrix top-20 after §1: **V6-W1** (#2), **T0** (#5),
**O3-VEG-08** (#12), **V4-01** (#13), **C1-V2** (#14). Five items; nine
top-20 rows were dropped as landed (or landed with a residual noted in §1).

### 2.1 V6-W1 - Timecycle wind-speed multiplier

- **What it changes.** Vegetation wind strength stops being raw
  `CWeather::Wind` and becomes that scalar times a wind-speed multiplier,
  matching RAGE's one timecycle wind input. Every consumer today reads the
  game global directly: `buildingPipe.cpp:349`, `motion_fx.cpp:253-288`,
  `PC_PlantsMgr.cpp:344-365`, `PC_GrassRenderer.cpp:29-30`.
- **Formula / anchor.** RAGE:
  `m_windSpeed = m_wind * 12.0 * TCVAR_WIND_SPEED_MULT` (`weather.cpp:1145`);
  the var is the only timecycle input to wind, default `1.0`, bank range `0..1`
  (`TimeCycle.h:615`; `TimeCycle.cpp:730`). Ours:
  `windIntensity = 2.0 + 1.5*CWeather__Wind` (`buildingPipe.cpp:349`).
  **Finding:** SA's `CColourSet` (`src/rw/gta.h:305-335`, size `0xAC`) has no
  wind field - its last named field is `lodDistMult` (`0xA8`). A literal timecycle read is
  impossible; the honest port is a multiplier owned by our config (default
  `1.0`) applied to `CWeather__Wind` before the affine map. Do not repurpose
  `lodDistMult`.
- **Target file and function.** `src/render/buildingPipe.cpp` `setWindParams`
  (c22 upload, `:349`); `src/render/motion_fx.cpp` `treeWind_computeLean`
  (`:253-288`); `src/render/PC_PlantsMgr.cpp` `CalculateWindBending`
  (`:344-365`); `src/render/PC_GrassRenderer.cpp` per-TriPlant bend (`:747-758`).
  Config plumbing in `src/skygfx.h` + `main.cpp` INI/preset.
- **Slot / register budget.** Zero new shader registers or slots - the
  multiplier is folded into the CPU scalar before the existing `c22` upload.
  No VS/PS edit. One config float.
- **Proof required.** Fixed camera/time/weather A/B at multiplier `0.5 / 1.0 /
  2.0`; log the effective scalar; assert `1.0` is bit-identical to today (same
  `c22` values in the log); confirm no `CColourSet` offset/static_assert changed.
- **Risk.** This is a new knob, not a literal RAGE port. Applying it after
  `2.0 + 1.5*Wind` would scale the base `2.0` too - it must scale `Wind`
  first. Clamp negative/NaN; `CWeather::Wind` is `0` until the first weather
  update (`gta.h:339` note).
- **Acceptance.** At fixed weather and camera, multiplier `2.0` doubles the
  tree-lean and grass-bend amplitude relative to `1.0`, and `1.0` reproduces
  today's uploaded constants exactly.

### 2.2 T0 - Per-material cutout threshold

- **What it changes.** Foliage draws cut against the material's own alpha ref
  (scaled by its alphamul) instead of TAC's forced `GREATER @ 0x60`; TAC stays
  only as the classifier for textures whose alpha channel is unused.
- **Formula / anchor.** RAGE:
  `a = AlphaScale*alpha*tex.a; discard(a <= AlphaTest)`, `AlphaTest` default
  `0` (`trees_common.fxh:478-494`, `:1916-1925`; low-quality bias `+0.07` at
  `:1920-1921`). CE: `clip(diffuse.a - alphaTest)` (`Vegetation.cfx:807-818`).
  Ours: TAC_CUTOUT forces GREATER at `0x60` (`vehiclePipe.cpp:2677-2745`; V7
  cites the drifted `:4328-4359`); `TreeAlpha.hlsl` already compares
  `a = treeAlpha.x*aOut` against `treeAlpha.y` (`:217-228`).
- **Target file and function.** `src/render/vehiclePipe.cpp` TAC alpha policy
  (CUTOUT branch `:2730-2745`); the PBR texture classifier in
  `src/render/buildingPipe.cpp` (`:2964-2984`, per `veg-O3-treealpha.md`);
  `shaders/ps/TreeAlpha.hlsl` `main` stays the final PS gate.
- **Slot / register budget.** Zero new shader slots. Ref and alphamul already
  live in PS `c1.x/c1.y` (`TreeAlpha.hlsl:165`) and the FFP ref state. State-only
  change.
- **Proof required.** Per-material log (model id, texture, TAC class, ref,
  alphamul) at a fixed camera in a palm-heavy spot; A/B captures of the
  frond-erosion case and the solid-black potted plant
  (`docs/artifacts/alpha-defects.md` #3, #10); a body-panel regression set with
  unused DXT alpha must keep its current class.
- **Risk.** TAC exists because SA TXDs carry unused alpha in DXT3/5 - leaking
  the material ref to non-foliage dissolves body panels. The dual pass
  (`main.cpp:237-244`) and the PBR classifier overwrite the ref after the tree
  push, so ordering is the real bug (`veg-O3-treealpha.md` deviations 1-2). A
  ref of `0` accepts invisible texels. `COLOR0.a` differs per pipe
  (`veg-O3-treealpha.md` §7).
- **Acceptance.** A tree atomic with material ref `r` is cut at `r` (not 96),
  the known eroded frond keeps its full silhouette, and the body-panel alpha
  regression captures are unchanged.

### 2.3 O3-VEG-08 - View-facing normal flip for foliage

- **What it changes.** The foliage PS flips the shading normal toward the
  viewer so back faces are not shaded as if front-facing, using CE's branchless
  `min` mask.
- **Formula / anchor.** CE:
  `fFlipNormal = min(eyeTangentDot + 0.1f, 1.f); N *= fFlipNormal`
  (`Vegetation.cfx:437-440`). The helper already exists as
  `VegBranchlessMask(dotVal) = min(dotVal + 0.1, 1.0)` (`VegBend.hlsl:96-99`)
  but is unused (`verify-vegetation.md` claim 10).
- **Target file and function.** `shaders/ps/TreeAlpha.hlsl` `main` (input
  `:201-204`, clip `:217-228`) plus every VS that can bind it: `ps2BuildingVS`,
  `ps2BuildingWindVS`, `xboxBuildingVS`, `xboxBuildingWindVS`, `buildingPBRVS`.
  The header already proposes normal in `TEXCOORD0.z` (declared, never written)
  and a light/eye constant in `c25` (`TreeAlpha.hlsl:116-119`).
- **Slot / register budget.** ps_3_0: one interpolator (`TEXCOORD0.z` already
  declared - no new PS input), ~3-5 ALU (`dot` + `min` + `mul`), one new PS
  constant `c25` (eye or light dir; `TreeAlpha.hlsl:116-119` proposes `c25`);
  no sampler.
  VS side: the ps2 pipe needs a NORMAL stream in its vertex declaration
  (`veg-O3-treealpha.md`); xbox already has NORMAL.
- **Proof required.** fxc ps_3_0 compile with slot count; A/B orbit around a
  canopy at fixed sun; verify every TreeAlpha-bound VS writes the new component
  (or the PS guards a default) and no pipe regresses.
- **Risk.** Five VS variants to plumb; the ps2 VS has no NORMAL input today;
  `COLOR0.a` differs per pipe (`veg-O3-treealpha.md` §7); without back-lighting
  (V4-01) the flip alone only changes ambient/floor shading, so the visible
  payoff is small. `VFACE` is not a substitute - it flips against the camera,
  not the light.
- **Acceptance.** A back-facing leaf card shades with the same N·L response as
  a front-facing one at the mirrored angle, and every TreeAlpha-bound VS
  supplies a defined normal (default `(0,0,1)` when absent).

### 2.4 V4-01 - Two-sided back-lighting (normal flip + back-face tint)

- **What it changes.** After cutout, the tree PS lights both sides of a leaf:
  flip N toward the light, light the "wrong" side as front-facing, and tint the
  light on back faces by `lerp(albedo, 1, 0.5)`.
- **Formula / anchor.** RAGE:
  `b = (dot(N,L) < 0) ? -1 : +1; N *= b` (`dir.fxh:96-103`); back tint
  `t = 0.5; tint = lerp(diffuseColor.rgb, 1.0, t); lightColor *= tint` when
  `!bScatter && useBackLighting && b < 0` (`dir.fxh:158-172`); diffuse
  `saturate(dot(N,L))` (`lighting.fxh:1505`). CE: ThinTranslucencyBRDF
  (`shadeLib.cfi:621-630`, `:649-677`).
- **Target file and function.** `shaders/ps/TreeAlpha.hlsl` `main`, lighting
  block (`:250-271`). It needs N and L from the same VS plumbing as
  O3-VEG-08. Do **not** port the SSS/thickness term (V4-02) - there is no
  shadow map in the forward tree path.
- **Slot / register budget.** ps_3_0: one interpolator (normal), one constant
  (sun direction in `c25`), ~6-10 ALU (`dot`, compare/mul, tint lerp, N·L);
  no sampler. `c1.z/.w` are dead when bound and can carry flags
  (`TreeAlpha.hlsl:152`).
- **Proof required.** fxc slot count; dawn/dusk A/B with the sun behind the
  canopy (back-lit leaves brighten and take the tint, not black); front-face
  pixels bit-identical to today; confirm the tint uses leaf albedo, not white.
- **Risk.** The source rates it DEFER/Later because the forward path lacks a
  light direction and any thickness source. Prelit vertex colours already fold
  ambient, so adding N·L can double-light; night/lightning ambient can clip;
  double-sided geometry may need a facing sign we do not have.
- **Acceptance.** With the sun behind a leaf card, its back face receives the
  same diffuse N·L as the mirrored front face plus the 0.5-albedo tint, and
  front faces render exactly as today.

### 2.5 C1-V2 - Cap / parallel-view opacity falloff

- **What it changes.** Foliage viewed edge-on (parallel to the view) fades
  through its alpha test instead of staying a hard, flickering card. CE remaps
  the alpha-test threshold by the view·normal term and clamps it with the cap
  falloff.
- **Formula / anchor.** CE `Vegetation.cfx:502-509`, `shadeLib.cfi:682-700`,
  consumed at `CommonZPass.cfi:110-112`. **The veg-C1 report gives anchors
  only, not the extracted formula** - the implementing lane must re-read those
  lines and write down the exact expression before coding. Nothing is invented
  here.
- **Target file and function.** `shaders/ps/TreeAlpha.hlsl` `main` (ref compare
  `:217-228`, band `:230-248`) with the same normal/view interpolants as
  O3-VEG-08; `src/render/treeWind.cpp` `TreeAlpha_Upload` (`:265-286`) if a new
  constant is needed.
- **Slot / register budget.** ps_3_0: one interpolator (normal or view dir -
  `TEXCOORD0.z` is free), ~4-6 ALU (`dot`, `saturate`, `mad`), no new sampler.
  Ref stays in `c1.y`; the falloff factor fits in `c1.z/.w`, which are dead when
  bound (`TreeAlpha.hlsl:152`) - zero new c-registers if packed there.
- **Proof required.** Extract and document the CE expression with line
  anchors; fxc slot count; orbit capture around a palm at fixed sun; edge-on
  coverage must fade monotonically while face-on is unchanged; check the soft
  band interaction (band is empty when ref ≥ 0.375, `TreeAlpha.hlsl:63-65`).
- **Risk.** Highest extraction risk of the five - the exact CE math is in no
  report yet. The PS ref cannot override the FFP test (the final gate), so the
  visible effect may be confined to the soft band. It interacts with T0 (both
  touch the ref) and with the band constants; over-fading erases thin fronds.
- **Acceptance.** As `|view·N| → 0` foliage coverage falls smoothly to zero
  instead of popping, while face-on coverage is byte-identical to today.

---

## 3. Order and dependencies

1. **V6-W1** - independent, CPU-only, smallest risk.
2. **T0** - touches the alpha-ref policy; land before C1-V2.
3. **O3-VEG-08** - VS normal plumbing; prerequisite for V4-01 and useful to
   C1-V2.
4. **V4-01** - reuses O3-VEG-08's normal/light inputs.
5. **C1-V2** - re-reads CE first; reuses the same interpolants, keeps the ref
   math additive on top of T0.

Perf note (`veg-O5-perf.md`): no vegetation-specific measurement exists. Any
row that claims a cost change needs the controlled baseline first - fixed
INI/camera/time/weather, `profilerGpuTimers=1`, repeated runs - because HUD FPS
is demonstrably noisy.

Fix type: docs | Duration: 2026-12-22T13:19:17Z-2026-12-22T13:31:39Z | Files: docs/reports/veg-implementation-brief.md
