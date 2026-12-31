# CE vegetation performance techniques we can recycle - lane C6

Read-only survey. No code was modified for this report. Companion to
`docs/reports/cryengine-vegetation-terrain.md` (lane CE7, the functional port notes); this
lane only extracts the *cheapness* tricks.

## Sources read

CE (on disk, `E:\SDKs\CRYENGINE-5`, Copyright 2001-2015 Crytek):

- `Engine/Shaders/Vegetation.ext` (131 L) - material permutation flags as bitmasks.
- `Engine/Shaders/HWScripts/CryFX/Vegetation.cfx` (890 L) - VS/PS, grass path, interpolator packing.
- `Engine/Shaders/HWScripts/CryFX/VegetationTess.cfi` (167 L) - HS/DS pass-through (SM5, out of scope).
- `Engine/Shaders/HWScripts/CryFX/ModificatorVT.cfi` - `_DetailBending`, `_MainBending`, `DecodeBending`, `TriangleWave`, per-instance CB layout, vertex-colour semantics.
- `Engine/Shaders/HWScripts/CryFX/VertexLib.cfi` - shared VS i/o structs.
- `Engine/Shaders/HWScripts/CryFX/FXConstantDefs.cfi` - constant register packing.

Ours (compared against):

- `shaders/include/WindHash.hlsl`, `shaders/vs/ps2BuildingWindVS.hlsl`, `shaders/vs/xboxBuildingWindVS.hlsl`
- `src/render/PC_GrassRenderer.cpp`, `src/render/motion_fx.cpp`, `src/render/treeWind.cpp`

RAGE column: RAGE source is not in this lane's scope, so the RAGE anchors are quoted from
`docs/reports/cryengine-vegetation-terrain.md` (lane CE7) and are marked `[via CE7]`.

### Verification tags

- **[V-CE]** verified in the CE5 source on disk.
- **[V-PROJ]** verified in this project's source.
- **[EST]** my estimate of savings - not measured on hardware.

---

## 1. Technique table

Ranked by how directly each one drops into a vs_3_0/ps_3_0 atomic pass. "Applies to" names
our pass that would consume it.

| # | Category | Technique (CE) | CE anchor | What it buys | Applies to | Expected savings [EST] |
|---|---|---|---|---|---|---|
| 1 | wave eval | `TriangleWave(x) = abs(frac(x+0.5)*2-1)` instead of `sin` | `ModificatorVT.cfi:656-659`, used `:784`, `:875` | 4 waves from 1 vector `frac`+`mad`+`abs`; zero sincos | grass + tree VS | Replaces 4× `sin` per vertex (our `WindHash`): ~4 sincos (~8 slots each on vs_3_0) → ~3 vector ALU. Biggest per-vertex win for grass. |
| 2 | wave eval | multi-frequency in one op: `frac(in.xxyy * half4(f0,f1,f2,f3))` | `ModificatorVT.cfi:783` | 4 frequencies from 2 phase scalars in a single half4 multiply | grass + tree VS | ~3 ALU vs 4 separate phase builds; also halves live registers (half4). |
| 3 | wave eval / sincos reuse | one `sin` for both wind axes: `half2 vAddBending = sin((t*vFreq+vPhase)*PI) * vAmp` | `ModificatorVT.cfi:107-111` | x and y bending share one sinusoid; direction comes from `vAmp` only | tree VS (spatial gust) | 2 sincos → 1 vector sincos per vertex. |
| 4 | branchless mask | `fFlipNormal = min(eyeTangentDot + 0.1f, 1.f)`; `N *= fFlipNormal` | `Vegetation.cfx:437-440` | view-facing normal flip with no `if`/`sign` (sign pops, `min` is 1 ALU) | leaf/grass normal, `TreeAlpha.hlsl` | 1 ALU vs a branch + sign; removes a divergence point. |
| 5 | early-out / per-vertex vs per-pixel | grass lighting done per-vertex: `frontLight = saturate(dot(sunDir, N))` in VS, PS just multiplies | `Vegetation.cfx:447-455`, consumed `:766` | moves `N·L` from per-pixel to per-vertex; PS loses the whole 7-light loop for grass | grass PS/VS | Per-pixel dot over grass overdraw → per-vertex. Large on dense grass (PS is the overdraw-bound stage). |
| 6 | per-vertex vs per-pixel | bake `normal.z*0.25+0.75` in VS, read it in PS ambient | `Vegetation.cfx:455` (VS), `:743` (PS reads `cColor0.z`) | a PS expression becomes a free interpolant component | grass/leaf PS | 2 PS ALU → 0 (already in Color0.z). |
| 7 | packing | repurpose every float4 field: `baseTC.wz`, `backLight.w`, `binormVec.w`, `Pos.w`, `screenProj.z` | comment `Vegetation.cfx:319-323`, struct `:327-373` | carries terrain-blend UV, brightness, alpha-test, fog, blend amount in existing interpolators | our VS→PS structs | No ALU saved; saves interpolators (SM3.0 vs_3_0 has 12 output attrs), which is what lets the shader add features on low specs. |
| 8 | packing | vertex-colour channels as 4 bend masks: R edge, G branch phase, B stiffness, A branch amp | `ModificatorVT.cfi:749-752`, consumed `:769-771`, `:798-799` | a full bend model from one existing RGBA stream, no new vertex format | tree VS (we already have 2 colour streams) | Saves a vertex stream (bandwidth) and 0 ALU for decode (`half3 vColor = IN.Color.xyz` is a copy). |
| 9 | packing / precision | `half` for all bend math and i/o | `ModificatorVT.cfi:754-790`, `Vegetation.cfx:425-435` | 2 halves per register → more live values inside the 256-slot vs_3_0 budget | all our VS/PS | Register pressure only; may allow one more feature before hitting the vs attribute cap. |
| 10 | per-object vs per-vertex split | `DecodeBending`: per-object `BendInfo.w` scale + radius→freq from CB; per-vertex phase `vPos.xy*0.125`; shared `time` | `ModificatorVT.cfi:94-120` | expensive terms (freq, wind sample) hoisted to per-instance/per-draw; only cheap phase modulation per vertex | `motion_fx.cpp`, `treeWind.cpp` | 1 VTF + 1 sin per vertex → per draw; per-vertex left with ~2 ALU. |
| 11 | per-object vs per-vertex split | object phase `dot(worldPos.xyz, 2)` added to branch phase | `ModificatorVT.cfi:774-775` | de-syncs instances with one dot, no per-instance seed upload | `motion_fx.cpp:179` (currently a pointer seed) | 1 dot per vertex vs a per-atomic constant; also visually de-syncs for free. |
| 12 | constant reuse | one `time` constant `g_VS_AnimGenParams.z` drives every animated shader | `:96`, `:758`, `:874` | single upload per frame for all veg/cloth/hair | our c-register uploads | 1 constant instead of N per-system time uploads. |
| 13 | constant reuse / CSE | `cK = occl*falloff*filter` computed once, reused for diffuse *and* specular | `Vegetation.cfx:697`, `:705`, `:712` | one product feeds two accumulators | PBR/light loops | 2 ALU per light per pixel. |
| 14 | constant reuse / CSE | reuse the square `fBlendFactor*fBlendFactor` | `Vegetation.cfx:496` | no `pow` for the falloff | terrain blend | replaces `pow(x,2)` with a mul. |
| 15 | minimal fetches | ALU-only vegetation VS: object data from constants / `#fetchinst`, not per-vertex texture fetches | `ModificatorVT.cfi:500-509`, `:956-979` | instanced attributes fetched once per instance into the VS | our wind VS | Avoids per-vertex CB/texture reads; one fetch per instance. |
| 16 | early-out | separate techniques per pass (ZPass / ZPrepass / ShadowGen / MotionBlur) instead of branching | `Vegetation.cfx:837-887`, `:875-877` | depth-only prepass then ZEqual main pass kills overdraw for alpha-tested leaves | grass/tree draw | Overdraw cut proportional to leaf overlap; needs a depth prepass in our pipe. |
| 17 | early-out | compile-time permutations (`%GRASS`, `%LEAVES`, `%_RT_*`, `%BLENDLAYER`) compile whole branches away | `Vegetation.ext:26-131`, throughout `Vegetation.cfx` | zero runtime branch/register cost for disabled features | our shader variants | Dead-code removal; the alternative (`if (flag)`) costs register allocation even when off. |
| 18 | early-out | `clip(alpha - alphaTest)` + optional `if(!bDisableAlphaTestD3D11)` guard | `Vegetation.cfx:807-818` | texkill before heavy shading | `TreeAlpha.hlsl` | Standard alpha-test early-out. |
| 19 | minimal fetches | one detail texture drives bump + diffuse + gloss | `Vegetation.cfx:570-575` → `fragLib.cfi:372-393`, `:431-435` | 1 fetch, 3 uses | `buildingPipePS` detail path | Saves 2 samplers/taps; we already reuse 2 frequencies. |

---

## 2. The two-part split that matters most

`DecodeBending` (`ModificatorVT.cfi:94-120`) is the clearest example of CE's
per-object/per-vertex budget:

```
per draw / per instance (from CB or SPI buffer)        per vertex (in the VS body)
  BendInfo.x  vertical radius                          vPhase  = vPos.xy * 0.125          :97
  BendInfo.w  bend scale                              sin( (time*vFreq + vPhase) * PI ) :111
  fWaveFreq  = 0.4/(radius+1)+0.2        :100
  wind grid sample (1 VTF)               :104-105
```

Everything that is constant across the instance (frequency from radius, wind direction,
bend scale) is hoisted; the vertex shader only adds a phase from position and evaluates one
vector sinusoid. `_DetailBending` (`:754-793`) is the same idea in pure ALU: the object
phase is a single `dot(worldPos, 2)` (`:774`), and the four waves are one `frac` on
`half4` (`:783`).

Our current wind path (`shaders/include/WindHash.hlsl:27-45`) evaluates `WindHash`
(one `sin`) four times per vertex inside one `WindValueNoise`. That is the exact cost CE's
`TriangleWave` design avoids.

---

## 3. Candidate matrix rows

Format: `id | feature | RAGE | CE | ours | verdict | effort`. Effort S < 1 day,
M 1-3 days, L > 3 days. Verdicts use the CE7 vocabulary (GAP / PARTIAL / PARITY / SKIP).

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| C6-01 | Sin-free sway evaluation | 3 smoothed triangle waves, `trees_windfuncs.fxh:381-440` `[via CE7]` | `frac`+`abs` triangle wave, 4 waves per half4, `ModificatorVT.cfi:656-659,783-784` | 4× `sin` per vertex in `WindHash.hlsl:29` (`WindValueNoise` `:43-44`) | GAP | S |
| C6-02 | Vertex-colour bend masks | vcol R/G/B/A = hAmp/phase/vAmp/stiffness, `trees_windfuncs.fxh:154-180` `[via CE7]` | vcol R edge / G phase / B stiffness / A branch amp, `ModificatorVT.cfi:749-752,798-799` | prelit RGBA only; day alpha is the wind mask, `ps2BuildingWindVS.hlsl:36-38` | PARTIAL | S |
| C6-03 | Per-object / per-vertex wind split | global `c218.w` + per-vertex phase, `trees_common.fxh:202-204` `[via CE7]` | `DecodeBending` hoists freq/scale to CB, per-vertex only phase+sin; object phase `dot(worldPos,2)`, `ModificatorVT.cfi:94-120,774` | per-atomic pointer seed + one global scalar, `motion_fx.cpp:179` | GAP | M |
| C6-04 | Per-vertex grass lighting + packed normal | per-plant `sin` + collisions in VS, `grass.fx:682-741` `[via CE7]` | `frontLight = saturate(dot(sun,N))` in VS, `normal.z*0.25+0.75` packed into `Color0.z`, `Vegetation.cfx:447-455,743` | no grass VS: rigid CPU matrix bend, lighting left to the standard pipes, `PC_GrassRenderer.cpp:498-513` | GAP | M |
| C6-05 | Branchless masks + term reuse | n/a (deferred pipeline) | `min`-flip `:437`, shared `cK` `:697-712`, squared blend `:496` | per-vertex wind translate `ps2BuildingWindVS.hlsl:44-49`; no shared-term factoring in the tiny VS | PARTIAL | S |

---

## 4. Notes on the five rows

- **C6-01** is the only row with a real per-vertex instruction saving and it is
  self-contained: swap `WindHash`'s `frac(sin(n)*43758.5453)` for a `frac`-based triangle
  wave, or keep the hash for the lattice corners but replace the *animation* term. The
  lattice hash is only 4 calls because it is a value-noise, not the wave - the win is
  replacing the wave, not the hash. Verify the look change on trees before shipping.
- **C6-02** costs nothing at runtime because our tree VS already receives two colour
  streams (`ps2BuildingWindVS.hlsl:22-23`); it is an asset-painting + decode change.
- **C6-03** is the structural one: move frequency/scale/wind-direction to a per-draw
  constant (or per-instance fetch) and leave only `phase = dot(pos, k)` + one vector
  wave per vertex. This is the CE `DecodeBending` shape.
- **C6-04** depends on binding a grass VS in `grassRenderCallback` and exposing plant
  normal + colour; verify the SA plant atomic vertex format before committing (see CE7 §4
  item 3).
- **C6-05** is a grab-bag of 1-3 ALU wins; do it while touching the file for C6-01.

---

Fix type: ce-veg-perf | Date: 2026-12-20 | Files: docs/reports/veg-C6-ce-perf.md
