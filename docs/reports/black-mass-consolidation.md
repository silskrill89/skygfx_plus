# Black-mass consolidation - all evidence, one table, one verdict

Lane: IB10 (read-only apart from this file). Date: 2026-12-21.
Project: `C:\Dev\shaisse_hub\skygfx_plus`.

Sources consolidated (every artifact in the tree that names the black mass):

- `docs/artifacts/intro-{geometry,materials,lighting,shadows,alpha,pbr,lights,log-attribution,ui,water}-analysis.md`
- `docs/artifacts/shot-batch-S1.md` .. `shot-batch-S10.md`
- `docs/artifacts/shots-30min-B1.md` .. `shots-30min-B10.md`
- `docs/reports/shad-A1-captures.md`, `shad-A2-bestof.md`, `shad-A3-prepass.md`, `shad-A4-depthstencil.md`
- `docs/reports/shadow-contract-review.md`
- Source receipts (read-only): `src/render/buildingPipe.cpp` (`[BldBlack]`, `[ShadowState]`, `bld_shadow_in/out`, `[BldEntity]`), `src/render/statecontract.cpp` (`SP_ShadowDecal`, `SP_ShadowVolume`).

Tags as in the source docs: **[V]** verified, **[M]** measured pixels, **[INF]** inference, **[U]** unverified.

---

## 0. TL;DR

The "black mass" is not one defect. The corpus shows three members of one
symptom family, and only two of the five candidate hypotheses survive:

| Member | Best evidence | Status |
|---|---|---|
| **M1 giant world wedge/quad** (sky, buildings, road covered by one flat-black polygon) | B1-B10, intro batch, S1-S6 | dominant class; **(a) building PBR zero-output** is the best fit, **(b) opaque stencil volume** the un-excluded alternative |
| **M2 shadow decal skirt attached to vehicles** | B4 #2, B5 D5, B6 D2, B10 D2 | **(c) proven** - shadow decal drawn opaque |
| **M3 near-black whole frame at night** | intro-lighting #2, intro-materials MT-E | exposure/ambient, not a polygon mass - out of scope here |

**Verdict:** the single most likely cause of the *dominant* M1 class is **(a) - the
building PBR material path resolving to zero output** (ambient/prelight/IBL
product, with a missing or black texture as the sub-case), because M1 is
deterministic per asset, follows building silhouettes, and survives every ambient
fix. **(b)** is the strongest alternative and has never been tested in-game
(`shadowContractEnable=0` in every artifact, and the volume pass is capture-only).
The exact next action (§4) separates (a) from (b) in one run with two INI levers
and two existing receipts.

---

## 1. Fact checks against the source documents

These correct or sharpen claims the evidence table depends on:

1. **`[BldEntity] switch_in tex='' ps=00000000` is not evidence of an untextured
   draw.** At `buildingPipe.cpp:3440` the probe is called as
   `buildingPipe_logEntityState("switch_in", atomic, NULL, NULL, -1, -1)` - the
   material and PS arguments are literals. The receipt therefore always prints
   `tex=''` and `ps=00000000` at `switch_in`. S1 #1 and B1 D1 cite this line as a
   smoking gun; it is vacuous there. The valid per-mesh receipt is
   `[BldBlack]` (`buildingPipe.cpp:3028-3055`), called with the real material and
   `meshPS`.
2. **`SP_ShadowDecal` now matches the RAGE composite anchor** (`statecontract.cpp:213-237`:
   blend SRCALPHA/INVSRCALPHA, ZWRITE off, ZENABLE on, ZFUNC ALWAYS, alpha test off,
   ref 1, cull NONE, fog off). Old reports (`shadow-contract-review.md` §5)
   describe `LESSEQUAL` + alpha test on; those mismatch lists are stale.
   `SP_ShadowVolume` exists (`statecontract.cpp:250-289`) but has **no caller**
   (`shad-A4` F6).
3. **The shadow contract has never been active in any capture.** The only receipt
   anywhere is `[ShadowContract] install SKIPPED (shadowContractEnable=0)`.
   Every shadow artifact was captured with it off. There is no positive or
   negative runtime evidence for the contract.
4. **`depthPrepassEnable = 0`** in the live INI and in every artifact that records
   it, so the quarter-res depth buffer is not a candidate for most captures
   (`shad-A3`, `shad-A4` §1).
5. **`(2,2,2)` is the grade's black floor, not a distinct source colour.** The
   same three bytes appear on building masses, vehicle shadow skirts and backdrop
   quads in the same frame (B4, B6, B10). It cannot discriminate between passes;
   shapes, ordering and receipts must.
6. **`[ShadowState]` has two producers sharing the tag:** `pipeProbeShadowState`
   at the real shadow sites (`main.cpp:1541-1561`, hooks `0x7113B8/0x711D95/0x70F9B8`)
   and the `bld_shadow_in/out` snapshot in the building `Switch`
   (`buildingPipe.cpp:3430-3504`, formatter `:3351-3398`, 23-state dev/drv table +
   L1 tuple + entry→exit delta). A drift quoted from `bld_shadow_in` is
   building-entry state, not stencil-pass state.

---

## 2. Evidence table

Columns: capture (build) | black area | exact colour | edges | occluded-by / blocks-what |
candidate chain | evidence for / against. Percentages are from the source doc;
"n.m." = not measured there.

### 2.1 M1 - giant world masses

| Capture (build) | Black area | Exact colour | Edges | Occluded-by / blocks-what | Candidate chain | Evidence for / against |
|---|---|---|---|---|---|---|
| `TFBi0pHUMw` (S1, B 12-20 21:43, GTAIV pipe) | ~60 % of frame; 56.7 % px ≤ L10; median L 2 [M] | (2,2,2) every sample [M] | razor-straight; apex ~(1072,330), lower edge ~1.1 px/row | covers sky + background building; ped/car/HUD render | BUILDING_GTAIV -> PS2 cb + IV shader swap; `[BldEntity]` (vacuous, §1.1) | **For (a):** black building atomics. **Against:** no `[BldBlack]` exists in the GTAIV path; cited receipt is vacuous |
| `7Lqk32t8vm` (B1, B 12-21 00:37, PS2Building) | **61.0 %** ≤ RGB 6; 19989/20000 samples exactly (2,2,2) [M] | (2,2,2) | one straight diagonal, slope -0.63 through (1225,0)-(60,734)-(1000,142); no curvature | trees, ped, ground, HUD drawn over it; sky above keeps normal gradient (63,171,251) | GTAIV/PS2 building path; sky state leak (`envmap.cpp:1265`); receipts: ZWRITE dev=0 forced TRUE, blend layer-3 drift | **For (a):** building callback receipts in window. **Against:** mass is behind nearer world; PS2 callback active, so PBR ambient cannot be the mechanism |
| `rqkz5OKvdd` (B2) | 30.3 % max RGB <24 [M] | (2,2,2) [M] | diagonal (1572,100)->(1124,500)->(1083,700) | sky, trees and a **lit building render correctly to its left** | building PBR ambient / BldDedup | **For (a):** one building black, neighbour lit, per-asset. **Against:** none direct |
| `qR1dcwi33o` (B3) | 20.3 % lum <7; largest black comp 265,584 px [M] | pure black | diagonal taper, upper-right | over sky + hill buildings; HUD on top; left building lit | building PBR material path | **For (a):** daylight 07:31 rules out night crush. Same frame also has a sky-coloured quad over the road (depth leak, separate) |
| `07epF1h8Fh` (B4) | 24.0 % pure black; mass 356,696 px (17.2 % of x>960,y<720) [M] | (2,2,2) 80,000/80,000 [M] | 4 px edge transition; jagged lower edge | covers sky above horizon **and road below** in one silhouette; adjacent road is hazy | shadow pass / black geometry **or** building PBR | **For (b):** no fog at horizon depth where road is fogged (shadow passes set FOG FALSE). **For (a):** same silhouette behaviour as a near wall |
| `n9KwcwpAw3` (B5) | 20.3 % max RGB <18 [M] | mean (15,14,14) top-left; (6,9,11) right band [M] | hard polygonal | over sky + upper palm canopy (fronds below y600 render normally) | shadow #1 / building A | **For (b):** same frame also has opaque black **vehicle shadow bands** 60-110 px wide to frame bottom - the shadow family is provably painting opaque in this frame. **For (a):** also a black car body (MT-C) |
| `Z0FUI2jFgy` (B6) | **28.6 %** one connected component [M] | (2,2,2) 16800/16800 [M] | perfect lines `x=1479-1.217y`, `y=0.23x+351`; corner ~(862,507); 1-2 px hard edge | drawn **behind car and road**, **over sky**; HUD on top | building PBR **or** shadow volume (contract off) | **For (b):** reads as ONE planar quad; ztest-on/zwrite-off volume explains ordering. **For (a):** a wall face is also one planar quad |
| `bo59G882o6` (B8) | 56,073 px black below HUD = 60.3 % of x1300-1920,y240-390 [M] | (2,2,2) [M] | diagonal upper edge, stepped lower | over sky; tree canopy above it; also flat grey/blue untextured backdrop quads | building PBR (`uploadSurfProps`, `selectPS`) | **For (a):** backdrop LOD atomics flat/untextured in same frame |
| `v8PXsLriEq` (B9) | ~10 % of frame; 51 % of top-right 1020x380 [M] | (2,2,2), std 0.0 [M] | crisp straight | palm silhouette and HUD draw in front | building PBR ambient (`GetTimecycleAmbientPBR` -> c4/c24) | **For (a):** building-mass shape. **Against:** in-front objects also fit ztest-on volume |
| `MrjafttDD4` (B10) | 23.6 % max ≤8; **20.4 % exactly (2,2,2)**; largest comp 14.2 % (295,313 px) [M] | (2,2,2), p99 2.0 [M] | `dx/dy = -1.2625`; 1-2 px transition | palms drawn in front; covers sky/road/buildings right half; car skirt 156,500 px (7.55 %) same colour | lane attributes wedge to shadow volumes; INI: `shadowContractEnable=0`, `stencilShadows=1`, `fixShadows=0` | **For (b):** straight diagonal, unbounded-looking coverage, palms in front. **Against:** no receipt at the volume draw; contract off does not own the volume |
| intro `5PWzZT1cfo` | n.m. (24/33 frames class A) | black crop ~#0a0a0a | straight | giant wall centre-left; peds/fence correct **in front** | building PBR material path | **For (a):** static wall, peds in front is normal world order |
| intro `urgshCWK76` ≡ `BJI7cNgNy1` | n.m. | black | pyramid wedges | whole buildings replaced; ground/lamp/cars normal | building PBR ambient | **For (a):** identical at the same corner across frames => deterministic per asset |
| intro `41UxR6bPwn` | n.m. | black | huge diagonal plane | spans the sky; trees visible above it; floating square sprites | building A+E; cull/ZWRITE snapshot (`buildingPipe.cpp:2465`) | **For (a)/(d):** plane in front of sky |
| intro `YpLpGmfsQ0` | n.m. | black | hard | awnings/buildings + car blotch | building PBR + vehicle | real device blend mismatch `dev=8` vs want 5 in this capture's log window |
| intro `P1wIrtWbxS`, `d9pJB7ltsX`, `UeEAjaV1bg` | n.m. | black | hard | black wedge + bush blob next to **correctly lit stone walls** | building PBR + tree alpha | **For (a):** local, not exposure |
| intro `lSYOMBkxnq`, `Ov49KyWvZM`, `MXpgRpFMLy`, `HYtWk3wZ2m`, `B1RWFm8dIR`, `jv71nty87b` | ~20/55 shots per intro-shadows ranking | black | geometric triangle edges | slice sky, buildings, ground | opaque shadow volume (intro-shadows #1) | **For (b):** shapes read as extruded prisms. **Against:** no runtime receipt; same frames are ranked building-class by intro-geometry |

### 2.2 M2 - attached shadow skirts (same fill, different geometry)

| Capture (build) | Black area | Exact colour | Edges | Occluded-by / blocks-what | Candidate chain | Evidence for / against |
|---|---|---|---|---|---|---|
| `07epF1h8Fh` (B4) | left blob 76.9 % black [M] | (2,2,2) | no alpha falloff | attached to car, not on ground | `CShadows::RenderStoredShadows` under disabled contract; vehicle PBR blend/zwrite | **For (c):** hard-edged decal, no soft alpha |
| `MrjafttDD4` (B10) | 156,500 px (7.55 %) [M] | (2,2,2) | 4 px transition | reaches ~170 px left of car | stored-shadow decal | **For (c)**, proven shape |
| `n9KwcwpAw3` (B5) | two bands 60-110 px wide [M] | pure black | hard | from car to frame bottom | stored-shadow decal | **For (c)** |
| `Z0FUI2jFgy` (B6) | x520-1110, y768-930 [M] | (2,2,2) | polygonal | under/left of car, wraps tyres | stored-shadow decal | **For (c)** |

### 2.3 M3 and the neighbouring classes (kept separate so they are not double-counted)

| Capture (build) | Black area | Exact colour | Edges | Occluded-by / blocks-what | Candidate chain | Evidence for / against |
|---|---|---|---|---|---|---|
| `zYUWfgpIXr`, `ZcRJDZYu44`, `OnR6R3j3dI`, `0ID0I4ITfl`, `5TwDYTpc2j` (night) | near-total black frames | - | no polygon edge | HUD/overlay still bright | exposure + ambient 0 (MT-E) | **Not M1:** whole frame, not a polygon; `[PBR-Ambient] raw=0`, `[Tonemap] amb=0` |
| `jtuQZNUql1` (B7) | upper half 82 % sky-or-black | - | clip lines at y=411 and y=471; 1-px rect at x395/y233 | world **missing**, stale night rect top-left | depth-stencil/viewport leak (hypothesis d) | **For (d):** unique capture with this signature; no polygon mass |
| `mvpGzagyoH` / `8WLsByjbke` (S9/S10) | block grid over whole frame | blocks (5,5,5)-(7,7,7) | axis-aligned cell ≈12.5 px | translucent overlay; scene visible | postfx low-res buffer (radiosity/SSAO/grain/SMAA) | separate class (screen-space overlay), not M1 |

---

## 3. Hypothesis discrimination

For each hypothesis: what the evidence says, what decides it, expected signature.

### (a) Building PBR ambient/texture collapse

**Evidence for.** `[PBR-Ambient] raw=(0,0,0)` in every 10 s sample of the intro run,
with `final` pinned to the 0.202 floor and `[Tonemap] amb=0`; SA ships
`surfaceProps.diffuse=0` with lighting baked into vertex prelight, so the
by-contract diffuse term is 0 and only ambient remains; M1 masses repeat at the
same corners across frames (deterministic per asset, not a race); a neighbour
building is lit while the mass is black in the same frame (B2); masses persist day
and night; `[BldBlack]` (`buildingPipe.cpp:2430-2444`) was written for exactly
this class ("giant uniform (2,2,2) masses in daylight, where the ambient term is
the only one left for baked-prelight assets").

**Evidence against.** The ambient floor (0.202) is applied every frame, and a
floored, textured building should not be 2/255 - so (a) needs a second black
factor (texture missing/black, matCol 0, or an IBL multiply). `[BldDedup]
tex_skips=64` over the whole run is small for a broad texture-bind failure. M1 also
appears in non-PBR building pipes (S1 GTAIV, B1 PS2Building), where the PBR
ambient path does not run. `(2,2,2)` is shared with the proven shadow skirt.

**Decides it.** `[BldBlack]` at the draw: it prints `tex`, `matCol`, `surfA`,
`surfD`, `c24` (what the PS ambient base got), `rawAmb` (before the floor),
`floored`, dedupe skips, `ps`, `hasAlpha`, device/rw ZWRITE, device blend/src/dst
and the atomic pointer. Also the forced-`BUILDING_PS2` A/B.
**Expected signature if true:** a `[BldBlack]` line whose atomic bbox covers the
mass, with `rawAmb≈0 floored=1` (ambient collapse) or `tex='(none)'`/
`matCol=0,0,0` (material black); the mass changes or disappears with
`buildingPipe=BUILDING_PS2` and does not change with `stencilShadows=0`.
If `[BldBlack]` shows `c24≈0.2` AND a live texture AND non-black matCol, (a) is
false at the PS input and the zero must come later (IBL - see (e)).

### (b) Stencil-volume slab drawn opaque

**Evidence for.** The volume pass draws unttextured, flat-shaded geometry with
blend ZERO/ONE; `[ShadowState]` shows real device-vs-driver drift at shadow code
(ZFUNC `0x200`, ZWRITE `0x400`, ZENABLE `0x100`); `[FlushDraw3L]` in B1's frame
shows `blend(rw=1 drv=1 dev=0)` - device blend off while both caches say on, the
one condition under which the volume geometry can write colour; M1 shapes are
triangular/prismatic and cover sky (unbounded z-fail volumes) while nearer
objects stay in front (ztest on, zwrite off); the class is pipeline-invariant;
the contract has never been enabled, so this lever is untested; intro-shadows
ranks it #1 (~20/55 shots).

**Evidence against.** `shad-A4` (the most rigorous report) ranks the desync #1 for
*grey splotches*, and says the black-slab variant needs the blend desync at the
volume draw, which no receipt shows yet; the composite would be full-screen and
ztest-off (contradicted by palms in front), so only the volume draw itself fits;
vehicle skirts are black while ped blob shadows are *missing*, not black, so the
shadow family is not uniformly opaque; no black volume cone is reported around
the peds that render normally (B1, B5); `SP_ShadowVolume` is not applied by
anything.

**Decides it.** `stencilShadows=0` at the same camera (and, in a test build,
`SP_ShadowVolume` applied via `stateTxnBegin` instead of capture-only), with
unthrottled `[ShadowState] shadow_state` before/after each volume draw including
blend enable/src/dst.
**Expected signature if true:** the mass disappears (or changes shape) with
`stencilShadows=0`; it survives `BUILDING_PS2`; at the volume draw the device
blend is off or src/dst differ from the RW request (ZERO/ONE); the mass silhouette
tracks a caster, not a building LOD.

### (c) Shadow decal with wrong blend

**Evidence for.** M2 is proven: vehicle skirts are hard-edged black polygons
attached to casters with no alpha falloff, and `SP_ShadowDecal` (the blend that
would make them soft) has never been applied because the contract is off.
**Evidence against.** It explains M2, not M1: a projected decal is tied to the
ground/caster, not a giant sky-covering plane.
**Decides it.** `shadowContractEnable=1` (after the probe plan in
`shadow-contract-review.md` §8) or a direct `stateTxnBegin(SP_ShadowDecal)` span.
**Expected signature.** Skirt becomes a modulated dark decal on the ground with
alpha falloff; the giant M1 mass is unchanged.

### (d) Depth-range garbage (a plane at the wrong depth)

**Evidence for.** B7: world missing behind hard clip lines, stale top-left rect,
1-px rect boundary - a DS/viewport leak, not a material. WVP audit logs degenerate
projections (`far=-0.00`) during reflection-camera samples; the sky pass leaves
ZWRITE off/CULLNONE/fog off (`envmap.cpp:1265`); `[BUILDING] ZWRITE off/desynced`
appears 29 times.
**Evidence against.** M1 masses have coherent polygon silhouettes with uniform
fill, not the "everything at one wrong depth" look; only B7 shows the classic
signature; `depthPrepassEnable=0` in the captures.
**Decides it.** Dump `GetDepthStencilSurface()` and `D3DVIEWPORT9` at the first
world draw; toggle `depthPrepassEnable` and skip the sky draw in A/B.
**Expected signature.** Mass tied to a DS/viewport change, disappears with the
prepass/sky toggled, or changes as a rectangular band (B7), not a triangle.

### (e) Sky/IBL capture black

**Evidence for.** The IBL cubemap is captured once per frame inside the building
callback; the building callback demonstrably runs with the 1024² env raster live
(`[BUILDING] cb camRas=... != screen`, 25x); `main_building`'s composite is
multiplicative (`baseColor * ibl`) and can never lift a black; night frames go
black while sprites bloom; a black IBL would also explain why the ambient floor
does not help (a zero multiply downstream of ambient).
**Evidence against.** IBL black darkens building surfaces; it does not by itself
produce a single sky-covering polygon with a razor edge, and the sky above the
edge is a normal gradient (B1), i.e. the visible sky is not black. `iblTex` is
logged non-null in vehicle receipts.
**Decides it.** Log `iblTex` pointer + weight per building draw and force the IBL
term to 1.0 (or bind a known-white cubemap) in an experiment; toggle
`bldEnvReflect`.
**Expected signature.** Masses vanish or brighten when the IBL is forced white;
`[BldBlack]` is silent (the black is downstream of its test).

---

## 4. Verdict and exact next action

**Verdict (single most likely cause).** For the dominant M1 class, the best-fitting
single cause is **(a): the building PBR material path resolves to zero output** -
one of `texture`, `matCol`, the ambient/prelight term, or the IBL multiply is 0 for
a subset of building atomics, and the 0.202 ambient floor only fixes the one term
that is already non-zero in the log. Confidence: medium-low. **(b)** is the
strongest alternative and is the only hypothesis that has never been tested
in-game; **(c)** is proven for M2 but does not explain M1; **(d)** is confined to
B7; **(e)** is a sub-case of (a) that the first receipt will separate.

**Exact next action (one run, one corner, two levers, three receipts).**

1. Reproduce at the B10 Las Colinas junction or the intro `urgshCWK76` corner
   (deterministic, daylight, mass + skirt in frame). Keep
   `pedShadows=1`, `fixShadows=0`, `depthPrepassEnable=0`, `shadowContractEnable=0`.
2. Capture **baseline**, then re-shoot the identical camera with
   **A: `buildingPipe=BUILDING_PS2`** and **B: `stencilShadows=0`** (restart per
   INI change; same save/time/weather).
3. Read, in order:
   - `[BldBlack]` lines (per black building draw): `tex`, `matCol`, `c24`,
     `rawAmb`, `floored`, `dedupe(tex=)`, `ps`, `zw`, `blend`.
   - `[ShadowState] bld_shadow_in/out` (building entry/exit 23-state drift + delta).
   - Unthrottled `[ShadowState] shadow_state` at the stencil sites
     (`0x7113B8/0x711D95/0x70F9B8`) including `blend dev(en/src/dst)` before and
     after each volume draw.
4. Decision matrix:
   - Mass gone in **A** -> (a) building path confirmed; use the `[BldBlack]`
     fields to pick texture vs matCol vs ambient vs IBL.
   - Mass gone in **B** -> (b) stencil volume confirmed; then apply
     `SP_ShadowVolume` and re-test.
   - Mass stays in both -> (d)/(e); dump DS/viewport at the first world draw and
     force the IBL white.

Do not change the ambient floor, the colour grade, or the decal blend before this
run: each of those has already been tried and each can mask the receipt that
decides.
