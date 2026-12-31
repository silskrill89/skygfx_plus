# veg-C2-ce-bend - CryEngine per-vertex vegetation bending, extracted exactly

Scope: read-only extraction of CE's vegetation bend from
`E:/SDKs/CRYENGINE-5/Engine/Shaders/HWScripts/CryFX/ModificatorVT.cfi`
(`_MainBending` :722-742, `_DetailBending` :749-793), plus the call chain and
vertex-colour plumbing that feeds them. Compared against our own wind math:

- `src/render/motion_fx.cpp` (wind field/gust/lean, folded child TU)
- `src/render/treeWind.h` / `src/render/treeWind.cpp` (register contract, alpha)
- `shaders/vs/ps2BuildingWindVS.hlsl`, `shaders/vs/xboxBuildingWindVS.hlsl`
- `shaders/include/WindHash.hlsl`

RAGE column sources are the local GTA V shader source under
`E:/dev(dave)/releases/GTASource/.../Vegetation/Trees/` (cited by file:line),
cross-checked with the in-project `docs/reports/rage-vegetation-terrain.md`.

---

## 1. Call chain (where the bend happens)

`_VTModify` handles `nType == VTM_BENDING` (:956-980):

```
956:  if (nType == VTM_BENDING)
957:  {
958:    half3 worldPos = half3(InstMatrix[0].w, InstMatrix[1].w, InstMatrix[2].w);
...
962:    half4 vBendingInfo = 0;
963:  #if %_VT_BEND
964:  #if %_RT_INSTANCING_ATTR
965:    vBendingInfo = IN.InstBendInfo;
966:  #else
967:    vBendingInfo  = Get_SPI_BendInfo(nInstance, worldPos.xyz);
...
971:  #if %_VT_DET_BEND
972:		const half3 vColor = IN.Color.xyz;
973:    const half4 vBendDetailParams = half4( bendDetailFrequency, bendDetailLeafAmplitude, bendDetailBranchAmplitude, vBendingInfo.w);
...
979:    _VTBending(inPos.xyz, vBendingInfo.xyz, vNorm.xyz, vColor, worldPos, vBendDetailParams);
```

`_VTBending` (:795-804) inverts the blue channel and runs detail first, then main:

```
797: #if %_VT_TYPE_MODIF && !%SILHOUETTE_PARALLAX_OCCLUSION_MAPPING
798:   half3 vVertexInfo = vColor;
799:   vVertexInfo.z = 1-vVertexInfo.z;
800:
801:	_DetailBending(worldPos, vPos, vNormal.xyz, vVertexInfo, vBendDetailParams);
802:   _MainBending(vPos, BendInfoLocal);
803: #endif
```

Note `worldPos` is the **instance origin** (`InstMatrix[*].w`), not the per-vertex
world position, so the object phase below is constant per tree instance.
`BendInfoLocal` = `vBendingInfo.xyz` (per-instance: `x,y` wind direction,
`z` bending strength, `w` reused as the detail speed at :973).

---

## 2. Vertex-colour semantics (CE)

Declared at :749-752:

```
749: // vVertexInfo.x = vertex color R ( edge info )
750: // vVertexInfo.y = vertex color G ( brach phase )
751: // vVertexInfo.z = 1 - vertex color B ( brach bend amount ), would save 1 alu with no inversion, but too late now for changing all assets
752: // vVertexInfo.w = bend detail branch amplitude
```

Consumed at :769-771 after the :799 inversion:

```
769: 		half fEdgeAtten = vVertexInfo.x;
770: 		half fBranchPhase = vVertexInfo.y;
771: 		half fBranchAtten = vVertexInfo.z;
```

Exact meaning:

| channel | authored | shader value | role |
|---|---|---|---|
| R | edge attenuation | `fEdgeAtten = R` | scales leaf/edge amplitude, multiplied into `vNormal.xy` |
| G | branch phase | `fBranchPhase = G` | added to the object phase, then used as the phase seed |
| B | branch stiffness | `fBranchAtten = 1 - B` | scales the vertical branch amplitude |
| A | unused here | - | not read by the bend path (`IN.Color.xyz` only, :972) |

So B behaves as a stiffness (B=1 → no branch motion, B=0 → full branch motion);
the prompt's shorthand "B=1-stiffness" is the *post-inversion* attenuation, i.e.
authored B is stiffness and `1-B` is compliance. `vColor` is `IN.Color.xyz`
(the mesh's vertex colour stream), not the day/night prelight channel.

---

## 3. `_DetailBending` - exact formula chain (:754-793)

Header comment (:744-747) is **stale**: it claims
`vBendDetailParams = (time, frequency, leaf amp, phase)`, but the code reads:

```
758: 		const half fTime = g_VS_AnimGenParams.z;
760: 		half fSpeed = vBendDetailParams.w;
761: 		#if %_VT_GRASS
762: 			fSpeed *= (vPos.z);
763: 		#endif
765: 		half fDetailFreq = vBendDetailParams.x;
766: 		half fDetailLeafAmp = vBendDetailParams.y;
767: 		half fDetailBranchAmp = vBendDetailParams.z;
```

i.e. `(freq, leafAmp, branchAmp, speed)` with speed = per-instance `vBendingInfo.w`
(:973). `fTime` is the engine animation-time parameter (time-based, cf.
`CloakLayer.cfx:88` where `AnimGenParams = { PB_time ... }`).

Phases (:773-776):

```
774: 		half fObjPhase = ( dot(worldPos.xyz, 2) );
775: 		fBranchPhase += fObjPhase;
776: 		half fVtxPhase = ( dot(vPos, fBranchPhase) );
```

- `dot(worldPos.xyz, 2)`: scalar broadcast → `φ_obj = 2·(wx + wy + wz)`.
- `φ_branch = G + φ_obj`.
- `φ_vtx = φ_branch · (px + py + pz)` (scalar broadcast again).

Wave stack (:779-787):

```
779: 		// x: is used for edges, y is used for branch
780: 		half2 vWavesIn = fTime;
781: 		vWavesIn += half2(fVtxPhase, fBranchPhase);
783: 		half4 vWaves = (frac( vWavesIn.xxyy * half4(1.975, 0.793, 0.375,  0.193) ) * 2.0 - 1.0) * fDetailFreq * fSpeed;
784: 		vWaves = TriangleWave( vWaves );
787: 		half2 vWavesSum = ( (vWaves.xz + vWaves.yw)) ;
```

`TriangleWave` (:656-659) is the **unipolar absolute** triangle:

```
656: float4 TriangleWave( float4 x )
657: {
658:   return abs( frac( x + 0.5 ) * 2.0 - 1.0 );   // range [0,1]
659: }
```

**Exact frequency pairing** (the `.xxyy` swizzle matters): with
`u = fTime + φ_vtx`, `v = fTime + φ_branch`,

```
vWavesIn.xxyy * (1.975, 0.793, 0.375, 0.193) = (1.975u, 0.793u, 0.375v, 0.193v)
vWaves   = ( T(1.975u), T(0.793u), T(0.375v), T(0.193v) )        T = TriangleWave
vWavesSum.x = T(1.975u) + T(0.375v)      // "edge" sum
vWavesSum.y = T(0.793u) + T(0.193v)      // "branch" sum
```

So the comments at :779/:786 describe the two *output* sums, not two clean
per-phase oscillators: the `.xxyy` cross-couples the edge and branch phases
(the edge sum is driven by the branch phase through the 0.375 wave and the
branch sum by the vertex phase through 0.793). This is worth knowing before
copying the frequencies 1:1 - a "clean" `.xyxy` port would change behaviour.

Application (:789-790):

```
789: 		// Edge and branch bending (xy is used for edges, z for branches)
790: 		vPos += vWavesSum.xxy * half3(fEdgeAtten * fDetailLeafAmp * vNormal.xy, fBranchAtten * fDetailBranchAmp);
```

Concretely:

```
p.x += edgeSum · R · leafAmp · n.x
p.y += edgeSum · R · leafAmp · n.y
p.z += branchSum · (1-B) · branchAmp
```

Properties:
- Edge motion is **horizontal only**, along the model-space normal xy (no z,
  no back-face sign fix - RAGE does `sign(n.z)*n`, CE does not).
- Branch motion is **vertical only** (+z), always upward because of the abs
  triangle ([0,1] and [0,2] sums) - a DC bias, not an oscillation around zero.
- `fDetailFreq` and `fSpeed` are **frequency** multipliers (inside the triangle),
  not amplitudes. Amplitudes are `leafAmp`/`branchAmp`.
- `fSpeed *= vPos.z` for grass (:762): higher blades wave faster.
- `vNormal` is never written back (`inout` in `_VTBending` but unused), so shading
  uses the unbent normal.

---

## 4. `_MainBending` - exact formula chain (:722-742)

```
727: 		half fBF = vPos.z * vBendParams.z;
728: 		fBF *= fBF;
730: 		#if %_VT_GRASS
731: 			vPos.xy += vBendParams.xy * fBF;
732: 		#else
733: 			half fLength = length(vPos.xyz);
735: 			half3 vNewPos = vPos;
736: 			vNewPos.xy += vBendParams.xy * fBF;
738: 			vPos = normalize(vNewPos) * fLength;
739: 		#endif
```

- `fBF = (z · strength)²` - quadratic height weight, symmetric in z (a model
  whose origin is mid-tree bends above *and* below the origin).
- Direction is the per-instance wind direction `vBendParams.xy`, not the normal.
- Grass: free xy translate (can stretch).
- Trees: radial **length preservation** - keep `|p|` from the model origin,
  redistribute the added xy offset by renormalising. It runs *after* detail
  bend, so the preserved length is the already detail-displaced length, and
  branch z-motion changes the amount the main bend renormalises.
- Because `fBF` uses the post-detail `z`, vertical branch oscillation modulates
  the main bend quadratically.

---

## 5. Pseudocode (exact port order)

```hlsl
// in: p (local pos), n (model normal), C (vertex colour rgb),
//     B (BendInfoLocal = windDir.xy, strength), D = (freq, leafAmp, branchAmp, speed)
//     t (time), worldPos (instance origin)

float phiObj    = 2.0 * (worldPos.x + worldPos.y + worldPos.z);
float phiBranch = C.g + phiObj;
float phiVtx    = phiBranch * (p.x + p.y + p.z);

float u = t + phiVtx;
float v = t + phiBranch;

float k  = D.x * D.w;                       // freq * speed
// tri(x) = |frac(x+0.5)*2-1|  (CE TriangleWave); saw(x) = 2*frac(x)-1
float w0 = tri(saw(1.975*u) * k);
float w1 = tri(saw(0.793*u) * k);
float w2 = tri(saw(0.375*v) * k);
float w3 = tri(saw(0.193*v) * k);

float edgeSum   = w0 + w2;
float branchSum = w1 + w3;

p.x += edgeSum   * C.r * D.y * n.x;
p.y += edgeSum   * C.r * D.y * n.y;
p.z += branchSum * (1-C.b) * D.z;

// main bend, on the already-displaced p
float fBF = (p.z * B.z) * (p.z * B.z);
// grass:  p.xy += B.xy * fBF;
// trees:
float len = length(p);
float3 q  = p;  q.xy += B.xy * fBF;
p = normalize(q) * len;
```

---

## 6. Side-by-side: CE bend vs our treeWind / motion_fx

| Dimension | CE (`ModificatorVT.cfi`) | Ours |
|---|---|---|
| Bend model | Two per-vertex layers: detail (edge + branch waves, :754-793) then main (height² wind-dir bend, :722-742) | Whole-object rigid lean: `treeWind_computeLean` (`motion_fx.cpp:170-205`) applied as WVP tilt (`motion_fx.cpp:278-334`) or `at.x/at.y` write (`motion_fx.cpp:362-393`); per-vertex path only in the old PS2/Xbox VS (`ps2BuildingWindVS.hlsl:36-49`, `xboxBuildingWindVS.hlsl:44-54`) |
| Per-vertex signal | Painted R/G/B + positional phase `φ_vtx = φ_branch·Σp` (:773-776) | 2D smoothstep value noise over `windPos + p.xy` (`WindHash.hlsl:35-45`); no painted channels, no per-vertex phase |
| Phase | Per-instance world phase + painted G + local-position dot (:774-776) | Per-atomic seed from pointer (`motion_fx.cpp:179`); global `windPos` in VS |
| Waveform | 4 hard abs triangles, unipolar [0,1] (:783-784, :656-659) | Noise lattice: `frac(sin(n)*43758.5453)` white hash + smoothstep (`WindHash.hlsl:27-45`); CPU lean: 16-entry wind table lerp or `sinf` (`motion_fx.cpp:97-100,181-193`) |
| Direction | Edge along `normal.xy`, branch +z (:790) | Fixed diagonal `(1,1,0.3)` translate (`ps2BuildingWindVS.hlsl:47-49`); CPU lean along `CWeather::WindDir` (`motion_fx.cpp:203-204`) |
| Mask | Vertex colour R (edge), 1-B (branch) (:769-771) | Day-colour alpha: `intensityMask = 1 - dayColor.a` (`ps2BuildingWindVS.hlsl:37,45`; same in xbox :45,50) |
| Height response | `(z·strength)²` in the main bend (:727-728) | None in the VS. `c23.x heightScale = 0.12` is computed (`motion_fx.cpp:406`) but see gap below |
| Length preservation | `normalize(q)*len` for trees (:733-738) | None - additive translate in VS, rigid rotation on CPU |
| Normal handling | Uses `vNormal.xy`, never updates it (:790) | Not used at all in the wind VS |
| Per-instance params | `InstBendInfo` / `Get_SPI_BendInfo` (:962-968) | `windPos`, `windIntensity = 2 + 1.5·Wind` (`buildingPipe.cpp:614-628`) |
| Gust / height mask seam | n/a | `c23 windExt = {heightScale, gustPhase, gustAmp, enable}` (`treeWind.h:50-55`) is uploaded by `TreeWind_UploadWindExt` (`motion_fx.cpp:398-414`) but **no shader reads c23 and nothing calls the uploader** (grep: only the definition and the header decl) - dead seam today |
| Grass | `fSpeed *= z` (:762), free xy translate (:731) | CPU matrix bend per plant (`PC_GrassRenderer.cpp:498-513`) |

---

## 7. Candidate matrix rows

Effort: S < 1 day, M 1-3 days, L > 3 days.

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| C2-1 | Height-weighted main bend along wind dir | Pivot bend around `PivotHeight`, length-preserving (`trees_windfuncs.fxh:381-404`) | `fBF=(z·strength)²; p.xy += windDir·fBF` (`ModificatorVT.cfi:727-731`) | None per-vertex; whole-object lean only (`motion_fx.cpp:170-205`) | PORT (CE z² form first; RAGE pivot is the follow-up already ranked in `rage-vegetation-terrain.md` #3) | S |
| C2-2 | Multi-frequency triangle stack | 3 smoothed triangle waves, summed, low/high wind blend (`trees_shared.h:16`; `trees_windfuncs.fxh:127-151,154-180`) | 4 raw abs triangles at 1.975/0.793/0.375/0.193 (`:783-784`, `:656-659`) | One 2D smoothstep value-noise lattice (`WindHash.hlsl:35-45`) | PORT (keep `.xxyy` pairing or document a deliberate `.xyxy` change; CE is unipolar, RAGE bipolar) | S-M |
| C2-3 | Edge/leaf motion along horizontal normal | `normalToUse.xy`, with `sign(n.z)` back-face fix (`trees_windfuncs.fxh:154-180`) | `p.xy += edgeSum·R·leafAmp·n.xy` (`:790`) | Fixed diagonal `(1,1,0.3)` translate (`ps2BuildingWindVS.hlsl:47-49`) | PORT on xbox (NORMAL is in the stream, `xboxBuildingWindVS.hlsl:26`); DEFER on ps2 (no NORMAL in `VS_INPUT`, `ps2BuildingWindVS.hlsl:18-24`) | S-M |
| C2-4 | Painted branch stiffness + vertical branch motion | Vertex alpha = stiffness; foliage blend `k=min(r,b)`; pivot bend (`trees_windfuncs.fxh:205-223,407-440`) | `p.z += branchSum·(1-B)·branchAmp`, `B` from `vColor.b` inverted at `:799` (`:790`) | No branch term and no painted channels; only the day-alpha mask (`ps2BuildingWindVS.hlsl:37`) | PORT but needs a data decision: SA's COLOR0/COLOR1 are prelit day/night, so R/G/B must come from a repurposed channel or a new stream | M |
| C2-5 | Length-preserving displacement | `bentOffset·(originalLen/bentLen)` around the pivot (`trees_windfuncs.fxh:381-404`) | `p = normalize(p')·|p|` (`:733-738`) | None (additive translate; rigid CPU rotation) | PORT (cheap, prevents canopy stretching once xy/z offsets grow) | S |

---

## 8. Gotchas worth carrying into any port

1. **Unipolar waves.** CE's `TriangleWave` is `abs(...)` ∈ [0,1] and the sums are
   [0,2]: the bend has a positive DC bias (leaves push along +normal, branches
   always rise). RAGE's `SmoothedTriangleWave` returns `2t-1` ∈ [-1,1]
   (`trees_windfuncs.fxh:132-137`), centred on zero. Do not mix the two.
2. **`.xxyy` cross-coupling.** Edge sum = `T(1.975u)+T(0.375v)`, branch sum =
   `T(0.793u)+T(0.193v)`; not two waves per phase.
3. **Frequency vs amplitude.** `fDetailFreq`/`fSpeed` scale the wave argument;
   only `leafAmp`/`branchAmp` are amplitudes.
4. **Stale normal.** CE never updates `vNormal` after displacement; lighting and
   card orientation do not follow the bend.
5. **Post-detail main bend.** `fBF` uses the detail-displaced z, and the
   preserved length is the post-detail length - the layers are coupled, not
   independent.
6. **`z²` is symmetric.** With a mid-tree origin, vertices below the origin bend
   in the same wind direction as those above (`fBF` is a square, not `saturate`).
   Our planned `c23.x heightScale` saturate mask (`treeWind.h:51-52`) behaves
   differently; pick one deliberately.
7. **Grass deviates** twice: no length preservation (:731) and speed scaled by
   height (:762).
8. **Dead seam in ours.** `TreeWind_UploadWindExt` (`motion_fx.cpp:398-414`) is
   never called and no shader declares `c23`, so `windExt` (height mask, gust
   phase/amp) does nothing today. A bend port that wants a height mask should
   either wire this or delete it to avoid two competing mechanisms.
