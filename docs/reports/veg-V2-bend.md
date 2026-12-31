# RAGE per-vertex vegetation bend model (V2 lane) - exact extraction + our delta

Read-only lane. Sources are the real GTA V shader source on disk, plus our own
`treeWind.*` / `motion_fx.*`.

RAGE (all line refs relative to the Trees folder unless prefixed):

- `trees_windfuncs.fxh` (502 L) - the bend + micro-movement math
- `trees_common.fxh` (3499 L) - parameter defaults, CB layout, call sites
- `trees_shared.h` - feature switches / counts
- Base path: `E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\game\shader_source\Vegetation\Trees\`

Ours:

- `src/render/treeWind.cpp` (286 L), `src/render/treeWind.h`
- `src/render/motion_fx.cpp` (414 L), `src/render/motion_fx.h`

Companion report: `docs/reports/rage-vegetation-terrain.md` §1.1 covers the
broad tree-wind survey; this one drills into the bend model alone and adds the
CE (CryEngine) column from `docs/reports/cryengine-vegetation-terrain.md`.

---

## 1. The model in one paragraph

RAGE's tree bend is a **two-layer, per-vertex, painted-stiffness bend around a
pivot**, plus an additive **micro-movement** offset. The wind direction/magnitude
is a **bilinear blend of four wind basis vectors** driven by two smoothed
triangle waves (a gust rose). Every vertex carries amplitude, phase and
stiffness in its vertex colour. The bend rotates the vertex about a pivot and
then **re-normalises the offset to its original radius** - so the branch cannot
stretch radially (a "bend", not a "shear"), though it does not preserve edge
lengths between neighbouring vertices. A soft exponential clamp turns the wind
into a saturating spring. Micro-movement is three more smoothed triangle waves
summed along the model-space normal, added after the bend (no length
preservation).

---

## 2. Inputs

### 2.1 Vertex-colour channels (painted stiffness sources)

The wind code does not read `IN.Diffuse` directly; `TreesApplyMicromovementsInternal`
first remaps it (`trees_common.fxh:1187`):

```hlsl
float4 windMovementColour = GetWindMovementColour(IN);   // :1187
```

`GetWindMovementColour` (`trees_common.fxh:1086-1093`), with
`USE_ERIKS_TEMP_UMOVEMENT_COLOURS == 1` (`trees_windfuncs.fxh:11`):

```hlsl
#if USE_ERIKS_TEMP_UMOVEMENT_COLOURS
    return IN.Diffuse.bgbr;   // Red has stiffness, we use blue for both horizontal and vertical um movement.
#else
    return float4(IN.Diffuse.rgb, IN.Specular.r); // Stiffness channel in CPV1.
#endif
```

So the packed `IN_Color0` consumed by the bend functions is
`(Diffuse.b, Diffuse.g, Diffuse.b, Diffuse.r)`:

| `IN_Color0` | source | meaning in the bend model |
|---|---|---|
| `.r` | `Diffuse.b` | horizontal micro-movement amplitude (`umScaleH`, `:156`) |
| `.g` | `Diffuse.g` | per-vertex **phase** 0..1 (`:158`) |
| `.b` | `Diffuse.b` | vertical micro-movement amplitude (`umScaleV`, `:157`) |
| `.a` | `Diffuse.r` | **branch stiffness** 0..1 (`:205-223`, `:365`) |

The foliage blend factor is `k = min(r, b)` (`:418`) / `max(r, b)` (`:476`) -
with the swizzle both collapse to the blue channel. The default (non-Erik)
layout moves stiffness to `Specular.r` (`:1091`).

Stiffness is the RED channel in the shipped layout; phase is GREEN; amplitude is
BLUE (both axes). That is the exact painted-stiffness source.

### 2.2 Global parameters

| Symbol | Register / source | Meaning |
|---|---|---|
| `triuMovement_GlobalPhaseShift` | `WindVector[3].w`, c188.w (`trees_windfuncs.fxh:46`) | global phase added to every vertex |
| `triuMovement_umHighLowBlend` | `WindVector[0].w`, c185.w (`:42`) | low/high wind-speed blend for micro-movement |
| `branchBend_Freq1`, `Freq2` | `WindVector[1].w`, `[2].w`, c186.w/c187.w (`:43-44`) | gust-wave frequencies |
| `branchBendEtc_WindVector[0..3]` | c185-c188 `.xyz` (`:37`) | the 4 wind basis vectors |
| `branchBend_WindSpeedUnrestricted` | c189.x (`:48`) | spring free length |
| `branchBend_WindSpeedSoftClampZone` | c189.y (`:49`) | spring soft zone |
| `branchBendEtc_GlobalAlphaCardStiffness` | c189.z (`:50`) | alpha-card stiffness |
| `branchBendEtc_UnderWaterTransition` | c190 (`:39`) | underwater blend plane |
| `branchBendEtc_AABBInfo[0..1]`, `HasSfxWind` | c191-c192 (`:56-60`) | SFX-wind volume |
| `branchBendEtc_SfxWindEval/ValueModulation` | c193/c194 (`:61-67`) | SFX-wind phase mod |
| `umGlobalPhaseShift` | c218.w (`trees_common.fxh:202-204`) | feeds `GlobalPhaseShift` |
| `umGlobalTimer` | `gUmGlobalTimer` (`trees_common.fxh:336`) | global time (seconds) |

Parameter **defaults** (`trees_common.fxh`):

```hlsl
umTriWave1Params            = float4(0.053, 0.020, 0.043, 0.110);  // :348
umTriWave2Params            = float4(0.046, 0.019, 0.028, 0.048);  // :357
umTriWave3Params            = float4(0.079, 0.012, 0.010, 0.029);  // :366
foliageBranchBendPivot      = float4(3.150, 0, 0, 0);              // :375
foliageBranchBendStiffnessAdjust = float4(0.0, 1.0, 0.0, 1.0);     // :384
umGlobalParams              = float4(0.025, 0.020, 1.000, 0.500);  // :396
WindGlobalParams            = float4(1.0, 5.0, 5.0, 1.0);          // :426
TREES_NUMBER_OF_BASIS_WAVES  = 3;                                  // trees_shared.h:16
TREES_SFX_WIND_FIELD_TEXTURE_SIZE = 4;                             // trees_shared.h:19
```

`umGlobalParams.z` doubles as `umStiffnessMultiplier` (`:403`) and
`umGlobalScaleH/V = umGlobalParams.xy` (`:408-409`).

---

## 3. Formula chain, step by step

### Step 0 - smoothed triangle wave (the only oscillator)

`trees_windfuncs.fxh:127-137`:

```hlsl
float2 TriangleWave(float2 x)        { return 1.0 - 2.0*abs(frac(x) - 0.5); }
float2 SmoothedTriangleWave(float2 x){
    float2 t = TriangleWave(x);      // T(0)=0, T(0.5)=1, T(1)=0
    t = t*t*(3.0 - 2.0*t);           // smooth at 0 and 1
    return 2.0*t - 1.0;              // -> [-1, 1]
}
```

Period 1 in argument units, output in `[-1, 1]`.

### Step 1 - stiffness from painted alpha

`trees_windfuncs.fxh:205-223`:

```hlsl
float ComputePhaseStiffness(float s, BRANCH_BEND_PROPERTIES p){
    float stiffness = s*(p.PhaseStiffnessAdjustHigh - p.PhaseStiffnessAdjustLow) + p.PhaseStiffnessAdjustLow;
    stiffness = 1.0 - exp(-stiffness);
    return stiffness;
}
float ComputeTrunkStiffness(float s, BRANCH_BEND_PROPERTIES p){   // same shape
    float stiffness = s*(p.TrunkStiffnessAdjustHigh - p.TrunkStiffnessAdjustLow) + p.TrunkStiffnessAdjustLow;
    stiffness = 1.0 - exp(-stiffness);
    return stiffness;
}
```

With the default adjust `(low=0, high=1)`: `stiffness = 1 - exp(-s)`. Note the
exponential map: painted `s = 1` yields stiffness `0.632`, **not** `1.0` - a
fully painted vertex still moves at ~37 %.

### Step 2 - wind basis (the gust rose)

`trees_windfuncs.fxh:294-306`:

```hlsl
float4 CalculateWindVector(float phase, float globalTimer, float onOffSwitch){
    float2 arg   = float2(branchBend_Freq1, branchBend_Freq2)*globalTimer
                 + float2(phase, phase)
                 + float2(triuMovement_GlobalPhaseShift, triuMovement_GlobalPhaseShift);
    float2 blend = SmoothedTriangleWave(arg);
    float2 invBlend = float2(1.0, 1.0) - blend;

    float4 factors = float4(invBlend.x*invBlend.y, blend.x*invBlend.y,
                            invBlend.x*blend.y, blend.x*blend.y);
    float3 newWind = factors.x*branchBendEtc_WindVector[0]
                   + factors.y*branchBendEtc_WindVector[1]
                   + factors.z*branchBendEtc_WindVector[2]
                   + factors.w*branchBendEtc_WindVector[3];

    float k = onOffSwitch;
    float3 finalWind = (1.0 - k)*branchBendEtc_WindVector[0] + k*newWind;
    return float4(finalWind, 0.0f);
}
```

Bilinear blend over the four corner vectors `WindVector[0..3]`. The weights sum
to 1 (`(ix+bx)(iy+by) = 1`) but are signed because `blend ∈ [-1,1]`, so the rose
can extrapolate past a corner. `onOffSwitch == 1` in the trunk path (`:375`), so
the `(1-k)` lerp is a no-op there.

### Step 3 - branch wind (trunk layer)

`trees_windfuncs.fxh:362-378`:

```hlsl
float trunkStiffness = ComputeTrunkStiffness(uMovementColour.a, bendProperties);
float phaseStiffness = ComputePhaseStiffness(uMovementColour.a, bendProperties);
vertexOneMinusTrunkStiffness = 1.0f - trunkStiffness;
float vertexOneMinusPhaseStiffness = 1.0f - phaseStiffness;

float3 trunkWind        = WindVector[0].xyz;
float3 phaseVariationWind = CalculateWindVector(uMovementColour.g, globalTimer, 1.0f);

return trunkWind*vertexOneMinusTrunkStiffness
     + (phaseVariationWind - trunkWind)*vertexOneMinusPhaseStiffness*branchBend_PhaseVariationEnabled;
```

Two contributions: a base `trunkWind` scaled by flexibility, and a
phase-driven variation (using the GREEN phase channel) blended in by phase
flexibility.

### Step 4 - bend about the pivot (branch motion + length preservation)

`trees_windfuncs.fxh:381-404` (`ComputeBranchBend`):

```hlsl
float3 wind = mul(worldMtx, float4(totalWind, 0.0f))*triuMovement_NoBranchBending;  // world->model

float3 originalOffset = modelspacevertpos - float3(0.0f, 0.0f, bendProperties.PivotHeight);
float  originalLen    = length(originalOffset);

wind = ApplySoftClamp(wind, oneMinustrunkStiffness);      // step 5

float3 bentOffset = originalOffset + wind;
float  bentLen    = length(bentOffset);

float3 branchBendPos = bentOffset*(originalLen/bentLen) + float3(0.0f, 0.0f, bendProperties.PivotHeight);
return branchBendPos;
```

Key points:

- **Pivot** is `(0,0,PivotHeight)`, default `3.15` (`trees_common.fxh:375`). Z is up.
- **Length preservation is radial only**: `bentOffset * (originalLen/bentLen)`
  projects the bent offset back onto the sphere of radius `originalLen` around
  the pivot. Distance-from-pivot is exactly preserved; the direction changes.
  Edge lengths *between* vertices are not preserved - each vertex lands on its
  own sphere.
- `wind` is transformed into model space first (`mul(worldMtx, ...)`, per the
  `// Transform wind into modelspace.` comment at `:388`).

### Step 5 - soft clamp (saturating spring)

`trees_windfuncs.fxh:346-360`:

```hlsl
float l = length(abs(windByStiffness) + float3(0.001f, 0.0f, 0.0f));  // avoid zero length
float unrestricted = branchBend_WindSpeedUnrestricted*stiffness;
float softClampZone = branchBend_WindSpeedSoftClampZone*stiffness;

float k = max(0.0f, l - unrestricted)/softClampZone;
float softClamped = softClampZone*(1.0f - exp(-k)) + unrestricted;

float scale = fselect_gt(l, unrestricted, softClamped/l, 1.0f);
return windByStiffness*scale;
```

Below `unrestricted` the wind passes through unchanged; above it the length
asymptotes to `unrestricted + softClampZone` exponentially. Called with
`stiffness = 1 - trunkStiffness`, so more flexible vertices get a larger free
zone.

### Step 6 - foliage / edge layer (branch vs edge blend)

`trees_windfuncs.fxh:407-440` (`ComputeBranchBend_Foliage`):

```hlsl
float3 alphaCardWind = branchBend_NoRegularWind*CalculateWindVector(umPhase, globalTimer, branchBend_NoAlphaCardVariation)
                     + branchBend_NoSfxWind*CalculatePhaseBasedSfxWind(modelspacevertpos, umPhase, globalTimer);

float3 branchWind = branchBend_NoRegularWind*ComputeBranchWind(uMovementColour, globalTimer, bendProperties, oneMinustrunkStiffness);

float k = min(uMovementColour.r, uMovementColour.b);                       // leaf-ness
float3 blendedWind = (1.0f - k)*branchWind + k*alphaCardWind*oneMinustrunkStiffness;
// ... same pivot re-normalise as step 4 (pivot 3.15)
```

`k = min(r,b)` tethers the leaf (alpha-card) motion to the branch: `k≈0` follows
the branch, `k≈1` follows the leaf wind (which uses the same trunk stiffness).
`umPhase` here is **derived from the normal**, not the green channel:

```hlsl
float umPhase = ComputeUmPhase(modelspacenormal);   // :184-189
// = sign(normal.z)*(normal.x + normal.y + normal.z)
```

The comment at `:450-451` explains why: *"We're deriving phase from the normal
because the test model doesn't have decent phase painted."*

The cheap variant `ComputeBranchBend_AlphaCardOnly` (`:467-498`) uses only a
global stiffness `1 - saturate(GlobalAlphaCardStiffness*umStiffnessMultiplier)`,
`k = max(r,b)`, and pivot `0`.

### Step 7 - micro-movement (additive, normal-aligned)

`trees_windfuncs.fxh:154-180`:

```hlsl
float umScaleH  = color0.r;                                  // horizontal amp
float umScaleV  = color0.b;                                  // vertical amp
float umArgPhase= abs(color0.g + triuMovement_GlobalPhaseShift);

float3 normalToUse = sign(modelspacenormal.z)*modelspacenormal;

float2 waveSum = 0;
for(int i=0; i<TREES_NUMBER_OF_BASIS_WAVES; i++){            // 3 waves
    float2 triWaveArg = float2(globalTimer, globalTimer)
                      * float2(umProperties.FreqAndAmp[i].x, umProperties.FreqAndAmp[i].z)
                      + umArgPhase;
    waveSum += SmoothedTriangleWave(triWaveArg)
             * float2(umProperties.FreqAndAmp[i].y, umProperties.FreqAndAmp[i].w);
}

float sumOfWaves = (1.0 - triuMovement_umHighLowBlend)*waveSum.x
                 + triuMovement_umHighLowBlend*waveSum.y;    // low/high wind blend

float3 micromovement = sumOfWaves*umScaleH*float3(normalToUse.xy, 0.0f)
                     + sumOfWaves*umScaleV*float3(0.0f, 0.0f, normalToUse.z);
```

`FreqAndAmp[i] = (freqLow, ampLow, freqHigh, ampHigh)`. Each wave contributes
`freq` on the time axis and `amp` on the output axis, low and high wind speeds
selected by `umHighLowBlend`.

### Step 8 - combine

`trees_windfuncs.fxh:448-460`:

```hlsl
float3 umColour = float3(IN_Color0.r, umPhase, IN_Color0.b);   // phase := normal-derived
float3 micromovement  = ComputeMicromovement(modelspacenormal, umColour, globalTimer, umProperties);
float3 branchBendPos  = ComputeBranchBend_Foliage(modelspacevertpos, worldMtx, IN_Color0, umPhase, globalTimer, bendProperties);
float3 newVertpos     = branchBendPos + micromovement*triuMovement_NouMovement;
```

The micro-movement is added **after** the length-preserving bend, so the final
position is not length preserving.

Call site: `trees_common.fxh:1111`, inside
`TreesApplyBranchBendAndTriMicromovements_StiffnessInAlpha` (`:1095-1122`),
reached from `TreesApplyMicromovementsInternal` (`:1185-1213`) for the
`WIND_DISPLACEMENT` path (`:1190`).

---

## 4. Pseudocode

```
per vertex (model space, Z up):
  # painted channels (shipped layout)
  hAmp = vcol.b ; vAmp = vcol.b ; phase = vcol.g ; stiff = vcol.r
  k_leaf = min(hAmp, vAmp)                       # = vcol.b

  # stiffness (exponential map, defaults low=0 high=1)
  s_trunk = 1 - exp(-stiff)
  s_phase = 1 - exp(-stiff)
  flex    = 1 - s_trunk

  # gust rose: bilinear over 4 basis vectors
  b  = SmoothedTriangleWave( (Freq1,Freq2)*time + phase + globalPhase )
  w  = bilinear(WindVector[0..3], b)             # weights sum to 1, signed
  w  = lerp(WindVector[0], w, on)                # on = 1 for trunk

  # trunk layer
  trunkWind = WindVector[0].xyz
  branchWind = trunkWind*(1-s_trunk) + (w - trunkWind)*(1-s_phase)*phaseVarOn

  # leaf layer (phase from normal)
  umPhase  = sign(n.z)*(n.x+n.y+n.z)
  leafWind = CalculateWindVector(umPhase, time, alphaCardVarOn) + sfxWind(...)
  blended  = (1-k_leaf)*branchWind + k_leaf*leafWind*flex

  # world -> model, then soft clamp
  wind = worldToModel(blended) * noBranchBend
  wind = SoftClamp(wind, flex)                   # exponential saturating spring

  # bend about pivot, preserving radius
  off  = pos - (0,0,pivot)                       # pivot = 3.15
  L    = length(off)
  bent = off + wind
  pos  = bent * (L / length(bent)) + (0,0,pivot)

  # micro-movement, additive (not length preserving)
  waveSum = sum_i SmoothedTriangleWave(time*(fLow,fHigh)[i] + |phase+globalPhase|)
                     * (ampLow,ampHigh)[i]                          # 3 waves
  m    = lerp(waveSum.x, waveSum.y, highLowBlend)
  move = m*hAmp*(n.x,n.y,0) + m*vAmp*(0,0,n.z)
  pos += move * noUMovement
```

---

## 5. What our treeWind / motion_fx do differently

### 5.1 `treeWind.cpp` - no bend at all

`treeWind.cpp` is the **TreeAlpha** half only (`treeWind.cpp:1-17`): FusionFix
`OverrideTreeAlpha`/`TreeFxText` profiles and the PS lighting receipt. It:

- scales the FFP `ALPHAREF` to emulate `saturate(tex.a*alphamul) >= ref`
  (`treeAlpha_pushRef`, `:101-109`; `TreeAlpha_ApplyAlphaRef`, `:226-252`);
- uploads a PS `c1` (`alphamul, ref, profile, enable`) and `c24` (ambient with a
  `0.02` luminance floor) for the Console profile (`TreeAlpha_Upload`, `:265-286`).

No vertex bend, no stiffness, no wind. The wind sway is explicitly *not* here
(`:4-6`).

### 5.2 `motion_fx.cpp` - rigid object tilt, not a per-vertex bend

`motion_fx.cpp` ports SA's `CEntity::ModifyMatrixForTreeInWind` (0x534E90) and
adds a render-time matrix tilt for pipes with no wind VS.

**Lean magnitude** (`treeWind_computeLean`, `:169-205`) - a 1-D scalar `k`,
not a wind rose:

```cpp
if (CWeather__Wind >= 0.5f) {
    ticks = seed + (uint32_t)(t * 8.0f);
    i1 = (ticks >> 12) & 0x0F; i2 = (i1 + 1) & 0x0F;
    inter = (ticks & 0x0FFF) / 4096.0f;
    windValue = 1.0f + (1-inter)*s_windTable[i1] + inter*s_windTable[i2];
    k = 0.015f * windValue * CWeather__Wind;
} else {
    off = (seed + (uint32_t)t) & 0x0FFF;
    k = sinf(off * (6.28f/4096.0f)) * 0.005f;
    if (CWeather__Wind >= 0.2f) k *= 1.6f;
}
if (palm) k += CWeather__Wind * 0.03f;
leanX = k * CWeather__WindDir.x; leanY = k * CWeather__WindDir.y;   // clamped +-0.25
```

`seed` is the **atomic pointer** (`:179`), so phase is per-instance random, not
per-vertex and not painted.

**Two application paths:**

1. `TreeWind_ApplyToTransform` (`:279-334`): builds `R = Ry(b)*Rx(a)` with
   `a = -leanY, b = leanX` and post-multiplies the 3x3 of the WVP. This is an
   **orthonormal rotation** - it preserves *all* lengths exactly, but it is a
   rigid whole-object tilt about the model origin, with no pivot, no bend, no
   per-vertex variation.
2. `TreeWind_OnEntity` (`:363-393`): writes `m->at.x = leanX; m->at.y = leanY;`
   and `RwFrameUpdateObjects(frame)` - again a rigid frame tilt.

**VS `c23`** (`TreeWind_UploadWindExt`, `:398-414`): `{0.12, (windPos.x+windPos.y)*0.025,
0.35*CWeather__Wind, 1.0}` - a height mask + slow gust phase + amplitude for the
existing PS2/Xbox wind VS, still a per-vertex *sway offset*, not a pivot bend
with painted stiffness.

### 5.3 Delta summary

| Aspect | RAGE | Ours |
|---|---|---|
| Granularity | per-vertex | per-object (rigid) / per-vertex sway offset |
| Stiffness | painted per-vertex `1-exp(-s)` | global height mask `c23.x` only |
| Phase | painted green + global `c218.w` + normal fallback | per-atomic pointer seed |
| Wind field | 4-vector bilinear gust rose | single scalar `k` from a 16-entry table |
| Bend | pivot sphere re-normalised | rigid rotation (no pivot, no bend) |
| Length preservation | radial from pivot | all lengths (rigid), but no bend |
| Soft clamp | exponential spring | none |
| Micro-movement | 3 smoothed triangle waves, normal-aligned | none (sin on a 4096 ms period in the calm branch) |

---

## 6. Candidate matrix rows

`CE` = CryEngine, values from `docs/reports/cryengine-vegetation-terrain.md`
(`ModificatorVT.cfi`). Effort: S = small, M = medium, L = large.

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| V2-B1 | Per-vertex painted stiffness | vcol A `1-exp(-s)` (`trees_windfuncs.fxh:205-223`) | vcol B inverted (`ModificatorVT.cfi:798-799`) | none; global height mask `c23.x` (`motion_fx.cpp:406`) | GAP | M |
| V2-B2 | Wind basis / gust field | 4-vector bilinear over 2 smoothed tri waves (`trees_windfuncs.fxh:294-306`) | per-object `GetWind(bbox)` (`3dEngine.cpp:3386`) | single scalar `k`, 16-entry table (`motion_fx.cpp:181-193`) | GAP | M |
| V2-B3 | Phase source | vcol G + global `c218.w` + normal fallback (`trees_common.fxh:202-204`, `trees_windfuncs.fxh:158,184-189`) | vcol G + `dot(worldPos,2)` (`ModificatorVT.cfi:774-776`) | per-atomic pointer seed (`motion_fx.cpp:179`) | GAP | S |
| V2-B4 | Length-preserving pivot bend | sphere re-normalise about `PivotHeight=3.15` (`trees_windfuncs.fxh:392-401`) | `normalize()*fLength` about origin (`ModificatorVT.cfi:733-738`) | rigid orthonormal tilt, no pivot/bend (`motion_fx.cpp:303-332`) | GAP | M |
| V2-B5 | Soft clamp / wind-speed spring | `ApplySoftClamp` exp saturating (`trees_windfuncs.fxh:346-360`) | `max/(max+len)` + view attenuation (`3dEngine.cpp:3366,3394-3395`) | none | PORT | S |

V2-B4 note: our tilt is technically length-preserving (a rotation), so we are
not worse than CE on *lengths* - the gap is the bend (pivot + per-vertex), which
neither our CPU tilt nor a single rigid matrix can express. V2-B3 and V2-B5 are
the cheapest wins; V2-B1/V2-B2/V2-B4 all need per-vertex work in a wind VS.
