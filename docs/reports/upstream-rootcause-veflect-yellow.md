# Upstream root cause — A: "some cars have no reflections" + B: "random yellow meshes"

Read-only investigation lane. Nothing built/deployed; no INI/source/E:\games write; game left alone.
Inputs: `src/render/vehiclePipe.cpp`, `src/render/vehicle_glass.cpp`, `src/extras/veh_shaders.cpp`,
`src/extras/brdfLibrary.h`, `src/render/buildingPipe.cpp`, `src/render/motion_fx.cpp`,
`shaders/vs/buildingPBRVS.hlsl`, live `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (session pid 26488,
20:21–20:39; the file was overwritten mid-investigation by a newer run pid 29296 21:01+ — the same
receipts repeat there and are cited where re-captured), `models\gta3.img` (DFF material dumps of
`broadway/savanna/blade/stallion`), screenshots `gta_sa_Brj8FyFyH6.jpg` (in-game 13:15) and
`gta_sa_dT8pWll7Ib.jpg` (in-game 13:25).

---

## 0. Answer first

**One upstream cause, two code sites (same defect class, not the same instruction).**

Both symptoms are the same failure of the shared framework: **a per-mesh render branch is chosen from
a narrow side-channel signal plus a whitelist of exemptions, instead of from the authoritative material
class / shading property.** Any mesh that is not on the whitelist silently inherits the wrong branch —
on vehicles that means "paint drawn as glass" (Symptom A), on buildings it means "vertex light clipped
to white, albedo shown at 100 %" (Symptom B). Every previous fix added a whitelist entry (alpha 0/16
ghost guard; `TreeWind_IsTreeAtomic` foliage cap; `bldYellowDayVerdict` detector) and left the ground
rule untouched, so the same defect keeps resurfacing on the next mesh class ("present in different ways").

| | side-channel used as the branch key | whitelist that "fixes" the exception | meshes outside the whitelist → wrong branch |
|---|---|---|---|
| **A** | `material->color.alpha < 200` | ghost-demote `alpha==0\|\|16`, `windscreen*` node, hardware names | `#emap<car>92body128` / `remap<car>92body128` **paint bodies** whose runtime paint alpha is 32/48/64 → **GLASS** path (`Glass_Vehicle`, opacity ≈0.19, glass c22) → no clearcoat / no env → flat panels |
| **B** | model flag `m_flags & 0x1800` (TREE/PALM) | day-lighting cap `foliageDim` | every non-tree world mesh (lampposts, telegraph/traffic poles, LOD/modded palms, signs) → `saturate(prelight + ambient·1 + Σ light·1)` clamps to **exactly 1.0** → albedo at full white → warm grade turns bright green/yellow-green into **neon olive-yellow**; and the cap wrongly fires on real doors/roads |

---

## 1. Symptom A — "our car got no reflections, the other one looks perfect"

### 1.1 CONFIRMED — paint bodies routed to the glass BRDF (alpha-fallback classifier)

Screenshot 13:25 (`gta_sa_dT8pWll7Ib.jpg`) shows two parked lowriders: a grey/faded classic with proper
clearcoat + env sheen, and a red one with a flame **paintjob** that is flat. `models\gta3.img`:
`broadway.txd` = `remapbroadway92body128 …`; `broadway1/2.txd`, `savanna1/2/3.txd`, `blade1/2/3.txd`
hold the paintjob bodies (`broadway92body256a/b`, `savanna92body256a/b/c`, `blade92body256a/b/c`).
The runtime log shows `savanna92body256b` loaded (paintjob #2) plus `#emapsavanna92body128`,
`#emapbroadway92body128`, `#emapblade92body128` (the remap bodies after the engine's `#emap` swap) —
i.e. the red car is a painted lowrider (`Savanna`/`Broadway` class), the good one is a car whose body
texture is `vehiclegeneric256` with `matA=0`.

Live receipts, pid 26488 (same build `d0886dd+1`):

```
[20:32:59.222] [VehPBRConst] frame=22483 path=glass tex='#emapbroadway92body128' forced=0 c22=(0.180,0.190,0.220,0.125) c23=(0.000,0.000,0.150,0.000)
[20:32:59.222] [VehGlass2]   frame=22483 tex='#emapbroadway92body128' surf=160 glass=1 light=0 head=0 tail=0 matA=32 hasA=1 opacity=0.13 zeroA=0 TAC=OPAQUE
[20:35:37.426] [VehGlassRefl] frame=49208 n=36 tex='#emapsavanna92body128' glass=1 light=0 opacity=0.19 envBound=1 s1ok=1 dims=512x512 ... ibl=1 s3=1E5E5A98 pipe=10 cube=1
[20:35:37.426] [VehPBRConst] frame=49208 path=glass tex='#emapsavanna92body128' forced=0 c22=(0.180,0.190,0.220,0.188)
[20:35:37.426] [VehGlass2]   frame=49208 tex='#emapsavanna92body128' surf=160 glass=1 ... matA=48 hasA=1 opacity=0.19 ...
[20:35:18.327] [VehGlass2]   demoted-glass draw tex='#emapsavanna92body128' matA=0 hasA=1 TAC=OPAQUE blend=0 shaderAlpha=1.00 atest=ALWAYS
[20:32:33.360] [VehGlass2]   demoted-glass draw tex='#emapblade92body128'    matA=16 hasA=1 TAC=OPAQUE ...
```
pid 29296 (21:03, same build, re-captured after the log rolled):
```
[21:03:03.772] [VehGlassRefl] frame=38803 n=22 tex='#emapblade92body128' glass=1 light=0 opacity=0.19 ...
[21:03:08.735] [VehGlass2] BODY-named glass -> opaque path tex='#emapblade92body128' matA=0 ... TAC=OPAQUE texHasAlpha=0 model=0
```
And the working car (frame 19241, `chassis_vlo` / `wheel_*_dummy` / `vehiclegeneric256`, `matA=0`) for contrast:
```
[20:31:02.116] [VehRefl]  frame=19241 n=1 path=pbr envBound=1 ibl=1 s3=1E5E5A98 envMap=0517B2B0 ... s1ok=1 envWeight=1.00 fresnel=0.40 spec=0.90 gloss=0.95 ...
[20:31:02.116] [VehPaint] frame=19241 draw=1 tex='vehiclegeneric256' matCol=(1.000,1.000,1.000) src=(255,255,255,0) env=(tint=1.00,1.00,1.00 eff=1.00 shine=0.90 mask=1) ibl=(w=0.50 bound=1) ...
[20:31:02.116] [VehGlassRoute] ... matA=0 verdict=opaque reason=ghost-demote node='chassis_vlo'
```

**Mechanism (exact code):**

* `src/extras/veh_shaders.cpp:545-567` `VehShaders_IsGlassTexture()`: positive glass name → true;
  then the **alpha fallback** at `:554` (`if(!hasAlpha || alpha >= 200) return false;`) and `:564`
  (`if(st != SURFACE_DEFAULT && st != SURFACE_CAR_BODY && st != SURFACE_CAR_GLASS) return false;`)
  — `SURFACE_CAR_BODY` is explicitly **allowed** to be claimed by the bare alpha byte.
  `ClassifyVehicleSurface()` collapses unknown names into `SURFACE_CAR_BODY` (`brdfLibrary.h:768-771`),
  so "BODY" carries no paint evidence either way.
* `src/render/vehicle_glass.cpp:629-630`: `isGlassMesh = VehShaders_IsGlassTexture(texName, hasAlpha, material->color.alpha) || windscreenNode;`
* `src/render/vehicle_glass.cpp:659-681`: the only defence is `ghostAlpha = alpha == 0 || alpha == 16`;
  `:666` demotes **only** when `surfType == SURFACE_CAR_BODY && ghostAlpha`.
* SA writes the **car-colour alpha** into the paint material's colour byte (`material->color` = car
  colour + alpha = paint shine): the DFF stores the P1 marker `3C FF 00 FF` (verified in
  `broadway/savanna/blade.dff` → `remap*92body128` = `(60,255,0,255)`), the engine overwrites the
  colour at runtime, and the logged material alpha is **32 / 48 / 64** on `#emap*` bodies
  (`#emapbroadway` 32, `#emapsavanna` 48, `#emapblade` 16/0 depending on the mesh/colour).
  `alpha == 16` and `alpha == 0` are always demoted (`#emapblade` shows up as "demoted-glass"),
  `alpha 17..199` is **not** → the panel is drawn through the glass branch:
  `c22 = (0.180,0.190,0.220,alpha)` = glass row (`[VehPBRConst] path=glass`), opacity 0.13–0.19,
  `[VehGlassRefl] glass=1` (the glass fresnel, not the paint clearcoat/env), no `[VehPaint]`/
  `[VehRefl]` paint row at all for those meshes → **flat panels, no side reflections**.
* No env asset is missing: every one of those lines still has `envBound=1 s1ok=1 ibl=1 s3=1E5E5A98`
  (cube is optional, `cube=1`). So the reflection *input* is present and simply never reaches the
  paint BRDF.

**Why "our car vs the other one":** the branch is decided per material by the paint colour's alpha
byte: `0/16` → demoted to paint (reflections work), `17..199` → glass (flat). Pay-n-spray / different
paint colour = different alpha = different car looks broken; same model with another colour can look
perfect. That is the "random per-car" behaviour the user reports.

**Rank: CONFIRMED** (code path + live receipts for 3 emap bodies + working `matA=0` control).

### 1.2 Secondary defect found on the same path — `model=0` (MED confidence, not a symptom cause)

`[LensPolicy] model=0`, `[CopTrim] model=0`, `[VehGlass2] … model=0` on every vehicle receipt.
`src/extras/veh_shaders.cpp:679-687` `VehShaders_GetModelIndex()` returns
`CVisibilityPlugins__GetAtomicId(atomic) & 0x7FF` — the **atomic id**, not the vehicle model index,
and it reads 0 here. Every per-model vehicle policy consumers (`VehShaders_SelectPaintType`,
`VehShaders_GetGlassTint`/LensPolicy, cop/taxi detection) is therefore fed model 0 → all cars take the
default row. Worth its own lane; it does not gate the reflection branch (paint row does not carry
`envEff`).

---

## 2. Symptom B — "random meshes flash yellow"

### 2.1 CONFIRMED — day vertex colour saturates to white; the cap is keyed on a model-flag whitelist

Screenshot 13:15 (`gta_sa_Brj8FyFyH6.jpg`): wooden telegraph / utility poles in the middle distance are
neon olive-lime; palm fronds and a tree canopy are yellow-lime too. Pixel measurement of that frame
(PIL, 1920×1080): yellow-green cluster **median RGB (170,167,61)**, max (181,179,80) → `R≈G`,
`B ≈ 0.36·G` — the exact signature already measured for the earlier yellow foliage
(`(122,117,38)` in `color-residue-fix.md` §1.5), i.e. **albedo shown at full-white vertex lighting**
through the warm `ColourFilter_Modern` grade (`r=1.037 g=0.971 b=0.825` at the same run), not an
authored yellow light.

Log, pid 26488, same run:

```
(219/219) [BldPrelight] scan=… yellow=0 tree=1 … dchr=0  (1 atomic dchr=3, day=(52..171,52..171,49..171))   → detector never fires
[20:31:01.753] [BldPrelight] … atomic=1D541F10 day=(52..171,52..171,49..171) dchr=3 night=(16..120,16..93,15..72) nchr=67   → day slot is (near) grayscale
[20:32:30.711] [BldBlack] pipe=sphere … tex='trafficlight_64' … vsLum=0.7773..1.0000 n=70 dn=(1.00,0.00) …
[20:32:34.720] [BldBlack] pipe=sphere … tex='lamppost'        … vsLum=0.7801..1.0000 n=67 dn=(1.00,0.00) …
```

`vsLum = …..1.0000` is the `saturate()` clamp in
`shaders/vs/buildingPBRVS.hlsl:108-118`:
```
float4 prelight = IN.DayColor * dayparam + IN.NightColor * nightparam;
OUT.Color = prelight * surfDiff;
OUT.Color.xyz += ambient * surfAmb;
for (i<7) OUT.Color.xyz += l * directCol[i] * surfLightScale;
OUT.Color = saturate(OUT.Color) * matCol;          // <- clips to 1.0
```
For a normal world material (`surfDiff = surfAmb = diffuse = 1`, e.g. `[BldBlack] … surfA=1.000
surfD=1.000` on `lamppost`/`trafficlight_64`) `prelight(≤0.65) + ambient(0.83) + sun(≥0.3)`
**always clips**; every sunlit face gets `In.Color = 1` and the texture albedo is shown at 100 %
brightness. Bright-green / yellow-green paints and leaf cards then read neon olive under the warm
ambient + filmic mid-tone saturation. Vanilla never loses the baked shading because the vanilla CPU
path scales the prelight (`Patch<uint8>(0x5D7200, 0xC3)` disabled it — `yellow-bug-residual-fix.md:34`).

**Why it is still on screen after `foliageDim` (color-residue-fix.md):** the cap is gated at
`src/render/buildingPipe.cpp:4576-4598`:
```
if(!bldLegacyFaithful() && (TreeWind_IsTreeAtomic(atomic) || treePS != NULL)){ ... ambScale 0.15, lightScale 0.0 ... }
```
`TreeWind_IsTreeAtomic` = `modelInfo->m_flags & 0x1800` (`src/render/motion_fx.cpp:73-84`). It is a
**model-flag whitelist**, and the live log shows it is both too wide and too narrow:

* **too wide (false positives)** — `foliageDim` fires on non-foliage atomics:
  pid 26488: `alleydoor9b` ×26, `sw_sheddoor2` ×10, `cunte_roadwideside` ×8, `Gen_Log` ×2;
  pid 29296: `Bow_Loadingbay_Door` ×7, `gragedoorkb2` ×2, `rollin` ×2, `pinewood` ×1, `Gen_Log` ×1.
  Those are real doors / loading bays / road shoulders being darkened to `ambScale 0.15, lightScale 0`.
* **too narrow (misses)** — never fires for the meshes actually glowing lime in the screenshot:
  `lamppost`, `lampost_16clr`, `metatelepole1`, `teleconect2`, `trafficlight_64`, `Tafficlights`,
  `Lamphead`, `des_pylon1`, and any modded/LOD palm whose model flags are not TREE/PALM (the
  `modloader\Original HQ Palms` assets already flagged in `color-residue-fix.md` §1.3, and the
  LOD trees). They keep the full `prelight + ambient + light` sum → clip → neon.

**Why "flashes on and off randomly":** the clipping term is `Σ l·directCol·(N·L)`
(`buildingPBRVS.hlsl:114-117`) — it only exceeds the headroom for faces turned toward the sun. As the
camera/player turns or the timecycle sun moves (and as LOD/distant stacks stream in and out) a given
mesh crosses in and out of the clamped state, so the same pole/palm is neon on some frames, normal on
others. That is a property of the shared VS, not of a particular asset.

**Rank: CONFIRMED** for the mechanism + the whitelist gap (log `vsLum` clamp, `yellow=0` everywhere,
pixel hue, `foliageDim` texture list). The remaining doubt is only *which* asset class each neon pole
belongs to (LOD vs full model) — irrelevant to the fix, because the fix removes the class gate.

### 2.2 Ruled out for B

* Authored yellow day prelight — detector `yellow=0`, `dchr=0` on 219/219 lines (day slot is
  luminance-only, `color-residue-fix.md` §1.3).
* `setDnParams`/DN balance wrong — `[BldEntity] dn=0.00`, `foliageDim balance=0.000 dayW=1.000`.
* Terrain splat / `Detail_Grass` — `[BldSplatRoll]` has no foliage/pole name that matters; splat is
  luminance-dominant (`buildingPipePS.hlsl:361-371`).
* Blue-ish night slot leaking — `night=(0..20,0..21,0..20)` at day (`balance=0` → nightparam 0).

---

## 3. Are A and B one root cause? (per @575@ methodology)

**Ground cause (shared): branch selection by per-class heuristics + whitelist, not by the material's
own class.** Concretely, both sites in this tree share the same anti-pattern:

1. a cheap side-channel (`material->color.alpha`, `modelInfo->m_flags`) decides a shading branch;
2. each bug report gets a *new exception entry* (ghost alpha 0/16, `windscreen*`, hardware names /
   `TreeWind_IsTreeAtomic`, `bldYellowDayVerdict`) instead of the branch being derived from the
   authoritative property (texture is paint / vertex colour is being clipped);
3. every mesh class not enumerated at the time of writing falls through to the wrong branch →
   "propagates through the system, presents in different ways".

They are **not** one shared instruction: A is in the vehicle material classifier
(`veh_shaders.cpp` + `vehicle_glass.cpp`), B is in the building PBR vertex-lighting path
(`buildingPipe.cpp` + `buildingPBRVS.hlsl`). One systemic fix pattern, two sites — both must be fixed
together or the next report will be the same bug on the next class.

---

## 4. Comprehensive fix (consistent across all mesh classes, DX9.0c / RW3.6, night untouched)

### 4.1 Vehicle paint-vs-glass (Symptom A) — class-authoritative, no new whitelist

Ground edit, **one place**: `src/extras/veh_shaders.cpp:545-567` (`VehShaders_IsGlassTexture`).
Add a paint-texture predicate and make the alpha-fallback refuse paint evidence:

```c
// SA car-paint textures: DFF source name "remap<car>92body*" -> runtime "#emap<car>92body*"
// (and paintjob bodies "<car>92body256a/b/c" carry the same "92body" token).
static bool vehNameIsPaintTexture(const char *n){
    return n && (strstr(n, "#emap") == n || strstr(n, "remap") == n || strstri(n, "92body"));
}
```
* in `VehShaders_IsGlassTexture()` right after the hardware veto (`:548`):
  `if(vehNameIsPaintTexture(texName)) return false;`  → body paint is never glass at any alpha
  (0/16/32/48/64/128) and `SURFACE_CAR_BODY` stays paint.
* `src/render/vehicle_glass.cpp:659-666` ghost guard: replace `ghostAlpha` with the same predicate
  (`material->color.alpha == 0 || == 16 || vehNameIsPaintTexture(texName)`) so the demote log/receipt
  (`reason="ghost-demote"` / new `reason="paint-alpha"`) still fires and no BODY-fallback path exists
  for paint. Leave real modded glass (unknown name, no `emap/remap/92body`, alpha<200) on the existing
  fallback, and `windscreen*` nodes unchanged.
* No shader/register change (c22/c23/c46/c28 path untouched); SM3.0 irrelevant; RW3.6 only reads
  `material->texture->name` (already used).
* Night-look: colour-agnostic, no lighting change.
* Receipts after fix: `[VehRefl] … path=pbr … envWeight=1.00` on the `#emap*` draws and
  `[VehPaint] … tex='#emapsavanna92body128' … env=(… eff=1.00 …)`; zero
  `[VehGlass2] tex='#emap…' glass=1` lines; `[VehGlassRoute] … reason=paint-alpha`.

### 4.2 Building day vertex lighting (Symptom B) — remove the class gate, make the clamp default-correct

Ground edit, **one place in the shader** + delete the whitelist:

* `shaders/vs/buildingPBRVS.hlsl:108-118`: the additive ambient/live-light term may never clip the
  vertex colour. Replace the hard sum with headroom-weighted energy:
  ```
  float3 pre = saturate(prelight.rgb * surfDiff);
  float3 add = ambient * surfAmb;
  for (i<7) add += l * directCol[i] * surfLightScale;
  OUT.Color.xyz = pre + add * (1.0 - pre);   // screen blend: <= 1, keeps prelight contrast
  ```
  `pre` stays the baked shading ratio; every mesh (poles, LOD/modded palms, doors, walls, signs) gets
  the same law — no class test; the neon blowout cannot exist because the albedo never leaves the
  headroom of the prelight. Dawn/night: `dayparam/nightparam` unchanged; at `balance==1`
  `pre = NightColor` exactly as today (the formula reduces to `pre + add*(1-pre)`, add≈0 at night
  ambient → bit-close to today's night).
* `src/render/buildingPipe.cpp:4576-4598`: delete the `TreeWind_IsTreeAtomic(atomic) || treePS` gate
  (it also wrongly dims `alleydoor9b`/`Bow_Loadingbay_Door`/`cunte_roadwideside`). Either remove the
  `foliageDim` block entirely (the VS headroom law covers foliage) or, if a scale knob is kept for
  art direction, apply it to **all** PBR building meshes and at `balance==1` skip as today
  (night byte-identical).
* Optional minimal-change fallback if a shader edit is not wanted in this lane: drop the
  `TreeWind_IsTreeAtomic` term and apply the existing `ambScale/lightScale` with gentler values
  (e.g. `ambScale 0.5, lightScale 0.5`) to every mesh (uniform, no class gate) — but this darkens
  lit walls; the VS headroom form is the ground fix.
* SM3.0-safe (add/mul/saturate only), no new register; DX9.0c PS untouched.
* Receipts after fix: `[BldBlack] … tex='lamppost'` `vsLum` max **< 1.0000**; no per-class
  `foliageDim` exceptions (or a uniform `dayCap` line naming the same texture on every class);
  screenshots: no pixel with `R≈G, B<0.4·G` on poles/palms (`gta_sa_Brj8FyFyH6.jpg` clusters).

---

## 5. Evidence ranking

| # | Claim | Rank | Key evidence |
|---|---|---|---|
| A1 | `#emap*/remap*` paint bodies with runtime `matA 17..199` take the GLASS branch (glass c22, opacity 0.19) → flat, no env | **CONFIRMED** | 5 receipts (pid 26488 20:32:59/20:35:18/20:35:37, pid 29296 21:03:03/21:03:08) + `veh_shaders.cpp:554,564` + `vehicle_glass.cpp:629,659-681` |
| A2 | env assets missing for that car (s1/s3/cube) | ruled out | `envBound=1 s1ok=1 ibl=1 s3=1E5E5A98` on the glass lines and `[VehRefl] envWeight=1.00` on the control car |
| A3 | c46/c28 clobber / `sharedConstsClobbered` F1 residual explains `envWeight=0.00` draws | ruled out | `envWeight=0.00` draws are documented matte trim: `[CopTrim] … surf=160->174(matte) envEff=0.00`, `[VehPaint] draw=4 env=(… eff=0.00)`; every paint draw has `1.00` |
| A4 | `model=0` on every vehicle (GetModelIndex returns atomic id) | hypothesis (real, side finding) | `veh_shaders.cpp:679-687`, `[LensPolicy] model=0`, `[VehGlass2] … model=0` |
| B1 | Day VS vertex colour clips to white (`saturate`), albedo at full brightness → neon olive under the warm grade; cap is TREE/PALM-only | **CONFIRMED** | `buildingPBRVS.hlsl:108-118`, `vsLum=0.7773..1.0000` on `lamppost`/`trafficlight_64`, pixel median (170,167,61), 219/219 `yellow=0` |
| B2 | White: `foliageDim` whitelist fires on doors/loading bays/roads and misses poles/LOD+modded palms | **CONFIRMED** | `buildingPipe.cpp:4577`, `motion_fx.cpp:73-84`, foliageDim tex list (both pids) |
| B3 | Authored yellow prelight / DN balance / splat as the emitter | ruled out | `dchr=0`, `balance=0.000`, `dn=0.00`, splat luminance-dominant |
| U | A and B share one instruction | ruled out | two sites (vehicle classifier vs building VS) |
| U | A and B share one ground defect class (whitelist branch selection) | **CONFIRMED (design)** | §3 table |

## 6. Suggested follow-up receipts for the implementation lane
```
[VehGlassRoute] … tex='#emapsavanna92body128' matA=48 verdict=opaque reason=paint-alpha
[VehRefl]  frame=… n=… path=pbr envBound=1 ibl=1 s3=… envWeight=1.00 …
[VehPaint] frame=… draw=… tex='#emapsavanna92body128' env=(tint=.. eff=1.00 shine=.. mask=1)
[BldBlack] … tex='lamppost' … vsLum=<min>..<max < 1.0000>
(no [VehGlass2] line with tex='#emap*' glass=1; no per-class foliageDim exception lines)
```

Fix type: analysis (upstream root cause: reflections + yellow meshes) | Duration: ~1h05m | Files: docs/reports/upstream-rootcause-veflect-yellow.md
