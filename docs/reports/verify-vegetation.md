# Vegetation verification (VF8 lane) - 2026-12-21

Read-only verification of today's vegetation changes against the claim list.
**Nothing in this report was inferred from comments alone - every verdict is
backed by the code as it stands in the working tree.**

## Environment / evidence base

- The requested project path `C:\dev-skygfx\skygfx_plus` does not exist on this
  machine. The work was verified in the session checkout
  `C:\Dev\shaisse_hub\skygfx_plus` (git repo, branch worktree with ~160 modified
  / untracked files).
- Today's touched files (mtimes 2026-12-20 21:26 - 22:45):
  - `src/render/motion_fx.cpp` (new, untracked), `src/render/treeWind.cpp` (new, untracked)
  - `src/render/PC_GrassRenderer.cpp` (modified)
  - `shaders/include/VegBend.hlsl`, `shaders/ps/TreeAlpha.hlsl`,
    `shaders/vs/grassSwayVS.hlsl` (new, untracked)
  - `shaders/vs/ps2BuildingWindVS.hlsl`, `shaders/vs/xboxBuildingWindVS.hlsl` (modified)
- Build evidence in the tree:
  - `build/obj/Release/motion_fx.obj`, `treeWind.obj` (00:15) - both C++ TUs compile.
  - `resources/cso/TreeAlpha.cso` (22:44), `ps2BuildingWindVS.cso` / `xboxBuildingWindVS.cso`
    (22:48) - those shaders compiled with fxc today.
  - **No `PC_GrassRenderer.obj`** - see F1 below.
  - `shaders/vs/grassSwayVS.hlsl` has no IDR and no CSO; I compiled it manually
    with the June 2010 fxc to a temp file: **vs_3_0 compilation succeeds**
    (1028-byte CSO), but it is not wired into the build.

## Claim table

| # | Claim | Verdict | Key evidence |
|---|-------|---------|--------------|
| 1 | c23 seam deleted | **VERIFIED** (stale comment remains) | no c23 writer / no `register(c23)` in any vegetation shader; `pipelinecommon.cpp:1224-1234`, `treeWind.h:62-63` |
| 2 | CE soft clamp | **VERIFIED** | `motion_fx.cpp:182-196`, applied `:383`, `:471` |
| 3 | LTM-position seed | **VERIFIED** | `motion_fx.cpp:213-231` (`RwFrameGetLTM` `:219-220`) |
| 4 | Multi-wave sway | **VERIFIED** | `motion_fx.cpp:96-113`, `:272-282`, wrap-safe clock `:142-158` |
| 5 | Alpha-ref stack | **VERIFIED** (overflow caveat) | `treeWind.cpp:208-263`, `:274`; call pairs in `buildingPipe.cpp` |
| 6 | [N5] receipt | **VERIFIED** | `treeWind.cpp:172-198`, called `:241`; 4 cb sites |
| 7 | Grass phase / terrain basis / collision / 3-band LOD | **PARTIAL** - phase **BROKEN**, rest verified, whole TU not built | `PC_GrassRenderer.cpp:452-470`, `:144-193`, `:509-520/661-693`, `:197-232/640-659` |
| 8 | Sin-free wind hashes | **VERIFIED** | `ps2BuildingWindVS.hlsl:33-49`, `xboxBuildingWindVS.hlsl:38-54` |
| 9 | Pivot bend in wind VSes | **VERIFIED** | `ps2BuildingWindVS.hlsl:118-121`, `xboxBuildingWindVS.hlsl:127-130`, `VegBend.hlsl:196-207` |
| 10 | VegBend helper set | **VERIFIED** (5 helpers unused) | `shaders/include/VegBend.hlsl:22-235` |

Score: 8 VERIFIED, 1 VERIFIED-with-caveat (5), 1 PARTIAL (7, with one sub-item
BROKEN).

---

## Per-claim detail

### 1. c23 seam deleted - VERIFIED (code), stale doc comment

- No VS `register(c23)` exists in any vegetation shader and no
  `RwD3D9SetVertexShaderConstant(23, ...)` remains anywhere in `src/`
  (`grassSwayVS.hlsl:45` mentions c23 in a comment only).
- `pipelinecommon.cpp:1224-1234` still carries the old reservation block and
  says `STATUS (2026-12-20): no shader declares register(c23) and the uploader
  has no caller` - true.
- **Flag:** `pipelinecommon.cpp:1230` still asserts `SINGLE WRITER:
  TreeWind_UploadWindExt() in motion_fx.cpp`. That function **does not exist**
  (`grep` finds only this comment). `veg-O2-treewind.md:153-177` recommended
  deleting the dead contract; the code half was deleted, the comment was not.
  Also, the blanket "no shader declares register(c23)" is false globally -
  `shaders/vehiclePipeVS.hlsl:257` declares VS c23 for the vehicle lane - but
  it is correct for the vegetation register space.

### 2. CE soft clamp - VERIFIED

- `motionFx_clampLean` (`motion_fx.cpp:182-196`) implements CE's saturating
  spring `v *= fMaxBending/(fMaxBending+|v|)` with `kMaxBending = 2`.
- Both lean consumers apply it exactly once: render-time tilt at
  `motion_fx.cpp:383`, hook body at `:471`. NaN is folded to 0 upstream by
  `motionFx_nanToZero` (`:169-173`, used `:287-288`), so the `len > 1e-7f`
  guard is safe.

### 3. LTM-position seed - VERIFIED

- `motionFx_entitySeed` (`motion_fx.cpp:213-231`) reads the frame LTM
  position (`:219-220`), the atomic bounding radius (`:223`), quantises to
  1/16 m and mixes with primes (`:226-230`). It deliberately does not use the
  atomic pointer (documented `:207-212`).
- Consumer: table branch `:251-260` (low 12 bits = ms offset, bits 12..15 =
  table index), calm branch `:261-265`. The LTM translation is invariant under
  the lean applied later, so the seed is stable across frames.

### 4. Multi-wave sway - VERIFIED

- Two waves at `f` and `1.125f` with CE amplitudes
  `amp0 = bx*0.008 + by*0.002`, `amp1 = by*0.008 - bx*0.002`
  (`motion_fx.cpp:272-282`, constants `:109-113`) - matches the CE formula
  quoted at `:98-103`.
- Positional phases `objX*0.125` / `objY*0.125` (`:279-280`).
- Clock wrap is phase-invisible by construction: the 2^24 ms wrap
  (`:155`) times 4528 cycles/period is integral, and 4528 = 8*566 so the
  1.125f wave is 5094 cycles (`:107-109`). Verified by arithmetic.
- The SA gust table values (`:90-93`) cannot be checked against
  `CWeather::saTreeWindOffsets` from this checkout - unverified, not
  contradicted.

### 5. Alpha-ref stack - VERIFIED (with one overflow caveat)

- Stack of `TreeAlphaRefFrame` (`treeWind.cpp:208-215`), Apply
  (`:226-252`) records its level *before* any early-out, Restore
  (`:254-263`) undoes exactly one level and re-instates the enclosing base
  ref.
- Push path is symmetric L1 (rw cache) + L2 (driver cache) + L3 (raw device)
  (`:101-109`), and Restore pushes the caller's base ref back through the
  same three layers.
- Caller pairing checked in `buildingPipe.cpp`: apply/restore pairs at
  `1515/1738`, `1801/1905`, `1940/2009`, `2686/3051`, no early return between
  them.
- **Caveat:** at depth overflow (`level >= TREEALPHA_MAX_DEPTH`) Restore
  returns at `treeWind.cpp:259` without rewinding `s_alphaBaseRef` to the
  enclosing level; a nested callback (depth > 8) would then upload the
  overflow level's ref at `:274` until the next Apply. Latent, depth > 8 only.

### 6. [N5] receipt - VERIFIED

- One-shot receipt at `treeWind.cpp:172-198` (static `done` guard `:175-177`),
  logging prelit/material/modulate/light/surface/ambient/c24 exactly once.
- It is called at `:241` from `TreeAlpha_ApplyAlphaRef`, i.e. from all four
  building callbacks (`buildingPipe.cpp:1515`, `:1801`, `:1940`, `:2686`) for
  every tree atomic, before the `mul == 1` early-out (`:244`) - so the default
  profile still produces the receipt.
- All accesses are guarded (`g`, `pre`, `m`, `matList.numMaterials`).

### 7. Grass phase / terrain basis / collision / 3-band LOD - PARTIAL

Sub-verdicts in `PC_GrassRenderer.cpp`:

| Sub-claim | Verdict | Evidence |
|---|---|---|
| Wind phase | **BROKEN** | `:452-457`, `:732-733` |
| Terrain basis | VERIFIED | `:144-193`, used `:490-492`, `:709-719` |
| Player collision | VERIFIED | broad phase `:509-520`, capsule push `:661-693` |
| 3-band LOD | VERIFIED (dead quality branch) | `:84-99`, `:197-232`, `:459-470`, `:640-659` |

- **Wind phase BROKEN:** `s_windPhase += CTimer__ms_fTimeStep * 1.5f` then
  `if(!(s_windPhase < TWO_PI)) s_windPhase = 0.0f;`. `ms_fTimeStep` is in
  milliseconds (confirmed by `gta.cpp:27`, `main.cpp:2188-2189`,
  `particles_gpu.cpp:314-316`), so the increment is ~50 rad per 33 ms frame -
  larger than 2*pi. The accumulator is therefore reset to 0 on essentially
  every frame instead of wrapping, and the per-plant wave
  `sin(hash*2*pi + s_windPhase)` never animates (constant per plant). The
  comment at `:453` claims a continuous wrap; the code resets, losing the
  fractional phase. Fix: `fmodf(s_windPhase, TWO_PI)` (or scale ms -> s).
- **Terrain basis:** normal from `cross(e1,e2)`, flipped up when `nz < 0`,
  tangent `cross(worldZ, n)` (or `cross(worldY, n)` when near-vertical),
  `up = cross(n, t)`; degenerate triangles keep the identity basis. The basis
  is right-handed (`right x up = at`) and `at` is the height axis - sound.
- **Collision:** one squared sphere broad phase per TriPlant, then a
  vertical-capsule closest-point push, both with zero-length guards; no RNG
  consumed (RNG stream balance across every skip path checked: 2 placement +
  4 skip draws == 6 render draws).
- **3-band LOD:** constants match `docs/reports/veg-V3-grass.md:110-111`
  exactly; trapezoid weights are evaluated in d^2 with guarded divisions;
  `max` of the three bands dissolves overlaps; a position-hash dither turns
  the weight into keep probability. `g_fxQuality` is a file-static that
  nothing writes, so `:464-465` is dead code (same as before the change).

### 8. Sin-free wind hashes - VERIFIED

- `ps2BuildingWindVS.hlsl:33-49` and `xboxBuildingWindVS.hlsl:38-54`: the old
  `frac(sin(n)*43758.5453)` hash is replaced by a Weyl wrap + triangle wave;
  no `sin` remains in either shader.
- Minor: `n` grows with time (windPos is unbounded), and `frac(n*0.618)` loses
  precision once `n` reaches the millions (long sessions), so the hash can
  degrade late in a session. The old sin hash degraded too; the comment
  "preserves float precision" is only true for moderate `n`.

### 9. Pivot bend in wind VSes - VERIFIED

- Both wind VSes now call `VegMainBendLengthPreserving` (`ps2:120-121`,
  `xbox:129-130`) after the detail bend, with a zero-length guard in the
  helper (`VegBend.hlsl:205-206`). The base stays pinned because the weight is
  `(z*strength)^2` (`:198-199`), and the sheared row is renormalised to its
  prior length - the old uniform translation (`x/y += dist, z += 0.3*dist`)
  that slid trunk vertices is gone (confirmed in `git diff` of both files).
- The pivot is the object origin; no pivot constant is bound, which is
  documented in both shaders. Note the comment labels this "Pivot-correct
  bend (VegBend.hlsl)" while the helper actually named `VegPivotBendRadial`
  (`VegBend.hlsl:227-235`) is never used anywhere.

### 10. VegBend helper set - VERIFIED

- `shaders/include/VegBend.hlsl` defines a guarded (`:22-23`), SM3-safe helper
  set: waveforms (`:32-69`), view mask (`:76-79`), stiffness (`:86-90`),
  param pack (`:97-100`), RAGE/CE channel decodes (`:116-141`), phase chain
  (`:153-158`), detail bend (`:171-182`), main bends (`:196-219`), RAGE pivot
  bend (`:227-235`).
- Both wind VSes compile with the include (CSOs rebuilt 22:48), and
  `grassSwayVS.hlsl` compiles against it under vs_3_0 (manual fxc check).
- **Unused helpers (dead code for now):** `VegTriangleWave01` (`:32-35`),
  `VegBranchlessMask` (`:76-79`), `VegExpStiffness` (`:86-90`),
  `VegDecodeStiffnessSpecular` (`:125-128`), `VegPivotBendRadial` (`:227-235`).
  `VegDetailWaves` (`:55-60`) re-implements the triangle inline rather than
  calling `VegTriangleWave01` - a consistency nit, not a defect.

---

## Suspicious findings (ranked)

**F1 - HIGH: the grass renderer was removed from the build today.**
`build/skygfx.vcxproj` no longer lists `..\src\render\PC_GrassRenderer.cpp`
(nor its header), while `git show HEAD:build/skygfx.vcxproj` did
(`HEAD:171`). There is no `PC_GrassRenderer.obj` in `build/obj/Release`. Every
VEG-I6 change in that file (phase, terrain basis, collision, LOD) is therefore
uncompiled and cannot affect the built DLL. Either the removal is accidental
or the file no longer compiles - both need a decision.

**F2 - HIGH: the grass wind phase never advances** (see claim 7). The
oscillator is reset to 0 every frame because the ms timestep is added as if it
were seconds.

**F3 - MEDIUM: the per-plant draw no longer calls `RwFrameUpdateObjects`.**
`PC_GrassRenderer.cpp:695-719` writes `frame->modelling` directly and only
calls `RwMatrixUpdate` (flags); the per-plant `RwFrameTranslate` (which
refreshes the LTM) is gone (`:791-795` restores once per TriPlant). The
project's own notes say the D3D9 instance node reads `RwFrameGetLTM`
(`veg-O1-grass.md:97-99`) and that the LTM is "only refreshed by
RwFrameUpdateObjects" (`forwardplus.cpp:584-586`). The shipped original code
wrote scale/bend to `modelling` after the translate, which suggests the SA RW
does expose modelling writes to the render path somehow - but this needs an
in-game check before trusting it. Also note the old code restored the matrix
per plant; the new code keeps the last plant's matrix until the TriPlant ends.

**F4 - MEDIUM: TreeAlpha PS hard clip is 2x looser than the FFP gate.**
`TreeAlpha.hlsl:189` uses `a = 2*alphamul*aOut` and `:193` clips at
`a <= alphaRef`, i.e. `aOut*mul <= ref/510`, while the FFP test (ref/mul)
enforces `aOut*mul >= ref/255`. The header (:24-27) claims both halves express
"the same inequality ... never disagree by more than the ref rounding
(<=1 LSB)"; the actual gap is a factor of 2. It is benign only because the FFP
test remains the final gate, but the PS clip (and hence the soft band window)
is not the FF inequality.

**F5 - LOW: alpha stack overflow does not rewind the base ref**
(`treeWind.cpp:259`), only matters at nesting depth > 8.

**F6 - LOW: stale/misleading docs and comments:**
`pipelinecommon.cpp:1230` names the deleted `TreeWind_UploadWindExt`;
`resources/resource.h:136` says TreeAlpha.cso is 696 bytes (it is 856);
`GrassSystem.h:17` says `config->grassInstancing` is read in `DrawTriPlants`
(no such read - `main.cpp:1524` says the key is inert);
`PC_GrassRenderer.cpp:70` defaults `m_farDist` to 10, which shrinks the LOD
bands 6x if the overlay never sets 60.

**F7 - LOW: robustness nits.**
`motion_fx.cpp:148-155` has no NaN/negative guard on `ms_fTimeStep` (a NaN
would poison `s_windTimeFrac` permanently); `motion_fx.cpp:254` computes
`t*8.0f` in float where the low bits are lost near the 2^24 wrap;
`PC_GrassRenderer.cpp:760` does not clamp a negative `variedIntensity`
(`intensity_var` is int16) before the `uint16` colour multiply.

## Not verifiable from this checkout

- The SA gust table values vs `CWeather::saTreeWindOffsets` (motion_fx.cpp:90-93).
- The exact stock `0x534E90` code shape (only its address/behaviour comments).
- Runtime visual behaviour of any claim (no game run in this lane).
