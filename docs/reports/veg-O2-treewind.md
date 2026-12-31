# O2 - our tree-wind lane: current math, inefficiencies, candidate rows

Read-only trace of `src/render/treeWind.cpp/.h` and `src/render/motion_fx.cpp/.h`,
plus the call sites that feed them (`buildingPipe.cpp`, `main.cpp`) and the wind
VSes they pair with (`ps2BuildingWindVS.hlsl`, `xboxBuildingWindVS.hlsl`,
`WindHash.hlsl`).

Comparison source note: `docs/reports/veg-C2-ce-bend.md` does **not** exist in
this checkout. The CE bend model used below is the one already surveyed in
`docs/reports/cryengine-vegetation-terrain.md` section 1.1 (`ModificatorVT.cfi`
`_DetailBending`/`_MainBending`), with RAGE from
`docs/reports/rage-vegetation-terrain.md` section 1.1.

---

## 1. Current math

### 1.1 Wind table

`motion_fx.cpp:97-100` - `s_windTable[16]` = `CWeather::saTreeWindOffsets`
(same table the in-project port keeps as `extern float WindTabel[]` in
`PC_PlantsMgr.cpp:329`, used at `PC_PlantsMgr.cpp:354-360`):

```
1.0, 0.5, 0.2, 0.7, 0.4, 1.0, 0.5, 0.3, 0.2, 0.1, 0.7, 0.6, 0.3, 1.0, 0.5, 0.2
```

It is a 16-entry loop of gust amplitudes, linearly interpolated, indexed by time.

### 1.2 Clock (seam `Wind_ClockMs`)

`motion_fx.cpp:107-127`:

- `s_windTimeMs` is a `float` ms accumulator, `s_windTimeFrame` a frame guard.
- On the first atomic of each RW render frame (`RWSRCGLOBAL(renderFrame)`,
  `:113-115`) it adds `CTimer__ms_fTimeStep` once (`:116`) - pause-safe because
  the step is 0 while paused.
- Wraps at `2^24` ms (`:123-124`) so the float->uint conversions downstream
  stay defined; `2^24` is a multiple of 4096 and 65536, so every consumer's
  mask (`& 0x0FFF`, `>>12 & 0xF`) is phase-invisible across the wrap.
- `Wind_ClockMs()` (`:213-217`) is the exported seam; `MotionFxClockSeconds()`
  (`:230-234`) divides by 1000. **No caller of `MotionFxClockSeconds` exists**
  (grep over `src/`), so the "one family clock" accessor is currently dead.

Second, independent clock: `windPos` (`main.cpp:94`) advanced per frame at
`main.cpp:2116-2121` from the same `CTimer__ms_fTimeStep`:

```
freq = 0.01
modifierX = freq + freq * CWeather__WindDir.x   (same for Y)
windPos.x += modifierX * CTimer__ms_fTimeStep
```

`windPos` is unbounded (never wrapped) and is what both wind VSes actually
consume (`buildingPipe.cpp:622-623`, `:626`).

### 1.3 Lean (`treeWind_computeLean`, seam `Wind_ComputeLean`)

`motion_fx.cpp:169-205`. Output is the image of local +Z: `(outX, outY)` =
`k * WindDir.xy` (`:203-204`), after a NaN fold (`motionFx_nanToZero`,
`:138-142`).

Per-entity seed (`:179`): `seed = (uint32_t)(uintptr_t)atomic`. Deliberate
deviation from stock, documented at `:173-178`: gta_sa.exe seeds the gust branch
from `m_nModelIndex` (all instances in phase) and the calm branch from `this`;
this port seeds both from the atomic pointer.

Gust branch, `CWeather::Wind >= 0.5` (`:181-188`):

```
ticks = seed + (uint32)(t * 8)                  // game: ms << 3 + seed
i1    = (ticks >> 12) & 0xF                      // table index, 512 ms per entry
i2    = (i1 + 1) & 0xF
inter = (ticks & 0xFFF) / 4096
windValue = 1 + (1-inter)*table[i1] + inter*table[i2]
k = 0.015 * windValue * CWeather::Wind           // <= 0.015*2*Wind = 0.03
```

Calm branch (`:189-193`):

```
off = (seed + (uint32)t) & 0xFFF                 // 4096 ms period
k = sin(off * 2*pi/4096) * 0.005
if (Wind >= 0.2) k *= 1.6                        // -> 0.008
```

Palm term (`:196-198`): if `m_flags & 0x1000`, `k += Wind * 0.03` (permanent
downwind lean; the stock grass port keeps the equivalent as a commented
`atX += -0.07f * Wind` at `PC_PlantsMgr.cpp:365`).

### 1.4 Clamp bands

- CPU, both consumers: `motionFx_clampLean` (`motion_fx.cpp:148-155`) hard-caps
  each component at +/-0.25 - applied at `:291` (`TreeWind_ApplyToTransform`)
  and `:379` (`TreeWind_OnEntity`). The largest reachable `|k|` is 0.06
  (gust 0.03 + palm 0.03), so the band is ~4x defence only; NaN is already
  folded upstream.
- GPU wind VS: **no clamp at all**. `intensityMask = 1 - DayColor.a`
  (`ps2BuildingWindVS.hlsl:37-38`, `xboxBuildingWindVS.hlsl:45-46`) is in
  [0,1], and `dist = (noise - 0.5) * windIntensity * mask` (`ps2:45`,
  `xbox:50`) with `windIntensity = 2 + 1.5*Wind` (`buildingPipe.cpp:624`), so
  the object-space displacement is up to +/-1.0 (calm) to +/-1.75 (Wind=1)
  units, added to x and y identically and 0.3x to z (`ps2:47-49`,
  `xbox:52-54`).

### 1.5 Per-entity phase, two models

- CPU lean: per-atomic pointer seed (above), time from `s_windTimeMs`.
- VS sway: no per-entity seed at all. `setWindParams` (`buildingPipe.cpp:614-628`)
  uploads `windPos + frame LTM position` as c21 (`:620-626`); the noise lattice
  (`WindHash.hlsl:35-45`, stride 57) is sampled at `windPos + objectPos.xy`
  (`ps2:44`, `xbox:50`), so phase varies only smoothly with world position, not
  per instance. Both callbacks therefore disagree about what "this tree's
  phase" means.

### 1.6 The 0x534E90 hook

- Installed only when `config->treeWind` (`main.cpp:5658-5661`,
  `InjectHook(0x534E90, TreeWind_ModifyMatrixForTreeInWind, PATCH_JUMP)`;
  default 0 at `presets.cpp:315`, INI at `main.cpp:4442-4443`).
- `TreeWind_ModifyMatrixForTreeInWind` (`motion_fx.cpp:339-360`) is a
  replacement, not a wrapper: `__fastcall` receives `this` in ECX, matching
  thiscall for a void method with no stack args (`:342-346`).
- It bails unless the rw object is an `RpAtomic` (`:357-358`). Documented
  deviations from stock (`:350-357`): stock also leans clump trees via
  `rwObject->parent`, and stock checks the pause/menu flags 0xB7CB48/49 and
  calls 0x72C950 (entity position + at) before updating the frame - none of
  that is reproduced.
- `TreeWind_OnEntity` (`:362-393`) skips WIND-owned atomics (`:368-369`), takes
  the frame's modelling matrix and LTM (`:371-375`), computes and clamps the
  lean (`:377-379`), writes `m->at.x/.y` absolutely (z untouched, `:385-386`)
  and calls `RwFrameUpdateObjects` (`:392`, matching stock's 0x7F0910 tail).

### 1.7 Render-time tilt (PBR / GTAIV paths)

`TreeWind_ApplyToTransform` (`motion_fx.cpp:278-334`) is called after
`pipeGetComposedTransformMatrix` in the PS2 callback only when the IV shader is
bound (`buildingPipe.cpp:1470-1471`) and in the PBR callback when
`buildingPBRVS` exists (`:2486-2487`). It only runs for WIND-owned atomics
(`motion_fx.cpp:285-286`), so it never stacks with the hook.

The stored matrix is `(W*V*P)^T` (`pipelinecommon.cpp:617-618`; the operands are
already transposed by `RwToD3DMatrix`/`transpose` at `:589-609`). Post-
multiplying the 3x3 by `R^T` equals pre-multiplying the math product by `R`, and
in D3D row-vector order the leftmost matrix acts first - so this is a genuine
local-space rotation about the model origin, with translation and the
homogeneous row untouched (`:317-333`).

Angles: `a = -leanY`, `b = leanX` (`:303-304`), `R = Ry(b)*Rx(a)`
(`:311-315`), from the small-angle inversion of "image of +Z" (`:293-302`,
verified against stock's `at.x = leanX`).

### 1.8 VS c23 (`windExt`) contract

`TreeWind_UploadWindExt` (`motion_fx.cpp:398-414`) writes c23 =
`{0.12, (windPos.x+windPos.y)*0.025, 0.35*Wind, 1}`. The register contract is
documented at `treeWind.h:50-56` (heightScale / gustPhase / gustAmp / enable).

**It is never called** (no reference outside its definition and the header
declaration), and **no shader declares `register(c23)` in either wind VS**
(`ps2BuildingWindVS.hlsl:1-11`, `xboxBuildingWindVS.hlsl:1-19`). The height
mask and gust described in the contract do not exist at runtime.

### 1.9 treeWind.cpp itself

`treeWind.cpp` contains no wind math - only the TreeAlpha/profile half:
ambient floor mirror of `bldFloorAmbient` (`:40-61`), profile knobs
(`:69-76`), `TreeAlpha_Active` bind gate (`:119-133`, Console profile only),
`TreeAlpha_SetProfile` (`:139-160`, FF values 0.625/1.0/4.0), the nested
ALPHAREF latch (`:226-263`) and c1/c24 upload (`:265-286`). Defaults are inert
(`treeFx=0` -> alphamul 1.0, profile 0).

---

## 2. Inefficiencies and gaps

1. **Dead c23 contract.** `motion_fx.cpp:398-414` + `treeWind.h:50-56`: the
   height mask, gust phase and gust amplitude are uploaded nowhere and read by
   no shader. The "height mask only" stiffness row in the veg reports is
   therefore actually *nothing* on the VS side.
2. **Two clocks.** `s_windTimeMs` (`motion_fx.cpp:107-127`) and `windPos`
   (`main.cpp:2116-2121`) both derive from `CTimer__ms_fTimeStep` but are not
   shared; only one wraps. `MotionFxClockSeconds` (`:230-234`) has no consumer.
3. **Float ms accumulator.** `s_windTimeMs` is float: near the 2^24 wrap the ulp
   is 1 ms, so the 4096 ms sine phase quantizes to 1 ms and `(uint32)(t*8)` to
   8 ms steps. A `uint32` accumulator with `& 0xFFFFFF` would be exact,
   cheaper, and remove the conversion-UB audit comment entirely.
4. **Unbounded `windPos`.** Never wrapped (`main.cpp:2120-2121`); after hours
   of play the float loses sub-unit precision and the VS noise lattice
   (`floor`) starts stepping. The CPU clock wraps; the GPU clock doesn't.
5. **VS sway is a translation, not a bend, and ignores wind direction.** The
   same `dist` is added to x and y (`ps2:47-48`, `xbox:52-54`) - a fixed
   diagonal in object space, `0.3*dist` in z - regardless of
   `CWeather::WindDir` (which only drives the CPU lean). Trunk vertices with
   mask > 0 slide instead of staying planted.
6. **No height weighting.** No `saturate(z * heightScale)` anywhere; c23.x is
   unused (item 1). The CPU tilt only looks right because SA trees are authored
   base-at-origin (`motion_fx.cpp:273-276`).
7. **Per-atomic per-frame cost.** `motionFx_lean` -> `Wind_ComputeLean` ->
   `treeWind_computeLean` runs `treeWind_modelInfo` (`:64-77`: plugin read +
   table check) and, in calm weather, `sinf` for every tree atomic every frame
   (`:191`), on top of the hook's `RwFrameGetLTM`/`RwFrameUpdateObjects`.
   `TreeWind_ApplyToTransform` additionally does 4 transcendentals
   (`:305-306`) and a full 3x3x3 multiply (`:317-332`) although `R` has a
   structural zero at [1][0] and is `Ry*Rx` - it can be expanded by hand or
   hoisted per frame since wind changes slowly.
8. **Identity band.** `motionFx_noiseAmp` (`:243-248`) returns 1.0 and
   `motionFx_lean` (`:251-258`) multiplies by it twice per call - pure
   overhead until the noise lane exists.
9. **Threshold discontinuities.** At `Wind = 0.2` the calm amplitude jumps
   0.005 -> 0.008 (`:192`); at 0.5 the formula swaps (`:181`) from max 0.008 to
   0.0075..0.03. Stock has the same shape (`PC_PlantsMgr.cpp:344-361`), so this
   is parity, but visible as a pop when weather crosses.
10. **Hook deviations.** Clump trees (non-atomic rw object) lose sway entirely
    (`:350-358`), pause/menu flags and the 0x72C950 position call are missing
    (`:354-357`).
11. **Pointer-seed aliasing.** Atomic allocations are aligned, so the table
    phase (bits 12..15) aliases for atomics 0x1000 apart; more importantly the
    seed makes same-model instances out of phase, unlike stock (documented at
    `:173-178`).
12. **No soft clamp / distance attenuation / temporal smoothing** - a hard
    +/-0.25 cap (`:148-155`) and a per-frame recompute that snaps whenever
    `WindDir` changes. CE's `max/(max+|v|)` and view-distance fade
    (`3dEngine.cpp:3394-3395`) are CPU-only and cheap.

---

## 3. Candidate matrix rows

Columns: `id | feature | RAGE | CE | ours | verdict | effort`.
RAGE/CE anchors are from the two vegetation reports (CE5 files); ours are
file:line in this checkout.

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| W1 | Per-vertex bend (trunk planted, canopy curves, length preserved) | Branch bend around `PivotHeight`, offset re-normalised to original length (`trees_windfuncs.fxh:381-404`) | `_MainBending`: `fBF = z*strength; fBF *= fBF; xy += bend*fBF`, then `normalize(v)*length` (`ModificatorVT.cfi:722-742`) | Rigid local tilt of WVP (`motion_fx.cpp:278-334`) or absolute `at.x/.y` overwrite (`:362-393`); old pipes rigidly translate vertices (`ps2BuildingWindVS.hlsl:47-49`) | GAP | M |
| W2 | Painted stiffness / height mask | vertex alpha -> `1-exp(-(s*hi+(1-s)*lo))` (`trees_windfuncs.fxh:205-223`) | vertex-colour B = stiffness, inverted (`ModificatorVT.cfi:749-752, 795-804`) | `heightScale` c23.x documented but never uploaded and never read (`treeWind.h:50-56`, `motion_fx.cpp:398-414`); VS mask is only `1-DayColor.a` (`ps2:37-38`) | GAP (dead contract) | S-M |
| W3 | Per-vertex / per-instance phase | per-vertex `color.g` + global `c218.w` (`trees_common.fxh:202-204`) | per-vertex `dot(vPos, fBranchPhase)` + per-object `dot(worldPos, 2)` (`ModificatorVT.cfi:774-776`) | per-atomic pointer seed in CPU lean (`motion_fx.cpp:179`); VS uses global `windPos + LTM pos` only (`buildingPipe.cpp:620-626`, `ps2:44`) | PARTIAL | S |
| W4 | Gust field + soft clamp + distance attenuation | 3D SFX wind texture over tree AABB + `ApplySoftClamp` (`trees_windfuncs.fxh:309-338, 346-360`) | `GetWind(bbox)` + `max/(max+\|v\|)` + view-distance fade + temporal smoothing (`3dEngine.cpp:3366-3422`) | single `CWeather::Wind` scalar, hard +/-0.25 cap (`motion_fx.cpp:148-155, 181-193`) | GAP | S |
| W5 | Multi-wave / direction-consistent sway | 3 smoothed triangle basis waves, low/high blend (`trees_windfuncs.fxh:127-180`) | 4 triangle waves, two phase streams, edge along normal.xy, branch along z (`ModificatorVT.cfi:780-790`) | 1 table-lerp wave (CPU, `motion_fx.cpp:182-192`) or 1 value-noise (VS, `WindHash.hlsl:35-45`); VS ignores `WindDir`, x==y displacement (`ps2:47-48`) | PARTIAL | S-M |

Effort key: S < 1 day, M 1-3 days, L > 3 days. W2's "S" half is only the
upload+shader wiring (making the documented mask real); the painted mask from
vertex colour is the "M" half.
