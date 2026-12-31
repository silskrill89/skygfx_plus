# Light rendering uniformity — lane report

Lane: investigate + fix inconsistent light rendering ("some lights normal, some fucked; make sure they all fine").
Project: `C:\Dev\shaisse_hub\skygfx_plus` (GTA SA ASI, RW 3.6 / D3D9 / SM3.0).
Evidence: latest complete runtime log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
(23:27:06.614–23:36:39.496, 15,574 lines, PID session; read-only). Config read-only:
`E:\games\gtasa_skygfx_plus\skygfx.ini` — `rwFixesEnable=1`, `coronaBlendShield=1`,
`pointLightSpriteFix=1`, `spriteStateShield=1`, `spriteFlushShield=1`, `coronaZtest=1`,
`legacyFaithful=0`. No build / taskkill / `E:\games` writes.

## 1. Log evidence — inconsistent class is vehicle lens side

Current session counts (exact grep):

| Receipt | Count | Observation |
|---|---:|---|
| `[VehLight]` | 70 | **70/70 `head=1 tail=0`; 0 with `tail=1`** |
| `[VehLight]` textures | 70 | `vehiclelights128` 32, `vehiclelightson128` 26, `lenscrack` 12 |
| `[VehPBRConst] path=light` | 42 | **42/42 `c23=(1.000,1.200,0.000,0.000)`** (headlight boost 1.2) |
| `[VehGlass2] light=1` | 39 | all `head=1 tail=0`, `blend=1 src=5 dst=2` (SRCALPHA/ONE) |
| `[LightSprite]` | 33 | all `head=1 tail=0`, identical state layers (`src=5 dst=2 fn=8`) |
| `[LensPolicy]` | 35 | `policy=clear` on stock/unknown models; no blackout skip |
| `[CoronaBlend]` | 162 | **162/162 `blend=1 src=2 dst=2`** (ONE/ONE additive) |
| `[CoronaDepthExit]` | 162 | all `zen=1 zf=4 ... OK`; **0 capture `0/8`** |
| `[SfFlushCorona]` | 8 | **8/8 `post(b=1 src=2 dst=2 op=1 zw=0 zen=1 zf=4 ok=1)`** |
| `[PtLightDiag]` | 126 | 123/126 bodies have registry entries (`coneBranch`/`glowBranch` > 0) |
| `[CoronaFlush] site=0x700BCD` | 160 | **160/160 `quads=0`** (no point-light quad flushed) |
| `[HaloDraw]` / `[ConeReceipt]` / `[CoronaDraw]` / `[CoronaSrc]` / `[PtLightCol]` / `[SpriteQuad] tag=ptlight` | 0 | no point-light **draw** executed this session |
| `[corona_entry_install]` / `[sprite_install]` / `[cone_install]` / `[pointlights_install]` | — | all `OK` (live verdict; no install MISMATCH) |
| `[coronaflush_install] 0x6FB621` | 1 | `op=C3` (SilentPatchSA defers CCoronas tail); `0x700BCD` OK |

Verdict: street-lamp/traffic-light coronas are uniform additive + canonical depth in
this run; point-light sprites did not submit in this capture (registry entries exist
but `quads=0`, so no draw receipt exists — not a hook skip). The proven wrong-rendering
class is **the vehicle lens path**: every shared-atlas material receives the headlight
tint `(1.00,0.97,0.90)` and boost `1.2`, including rear taillight materials, so rear
lights are washed/warm instead of deep red and `1.5` boosted. This matches the user's
rear-light report (`@601@` "some lights in rear look buggy") and the `@604@` night
taxi-row shot (some lights warm/normal, some rear lights wrong).

## 2. Light render path map (current tree)

| Light class | Path | Receipts | Render vs skip conditions |
|---|---|---|---|
| **Vehicle headlight/taillight lens** | `src/render/vehicle_glass.cpp:490` `vehLightSideFromGeometry`; `:649-842` `vehClassifyMesh`; `:225-246` `vehLensLightTint`/`[LensPolicy]`; `src/render/vehiclePipe.cpp:3024-3168` c22/c23 + VS upload; `:3342-3368` additive state; `shaders/ps/Glass_Vehicle.hlsl:140-160` light mode | `[VehLight]` `vehiclePipe.cpp:3084`, `[VehPBRConst]` `:3150`, `[VehGlass2]` `:3451`, `[LightSprite]` `vehicle_glass.cpp:56`, `[LensPolicy]` `:238` | Draws when `VEHMESH_LIGHT`: `surfType` head/tail OR light/lamp/lens name OR node light noun OR geometry side; skipped only `zeroAlpha && !glass && !light` (`vehicle_glass.cpp:704`); then additive SRCALPHA/ONE + depth test forced. |
| **Vehicle headlight beam / ground pool** | Game exe paths `CVehicle::DoHeadLightBeam 0x6E0E20`, `DoHeadLightReflection* 0x6E1440/0x6E1600` -> `CShadows`; our `shadowContract` hooks are off (`shadowContractEnable=0`) | No receipt in this lane | Outside allowed light files; world-space beam/pool, not sprite/lens; no current-log evidence; left untouched. |
| **CCoronas sprites** `CCoronas::Render 0x6FAEC0` tail `0x6FB621` | Entry hook `src/render/corona_window.cpp:547`; frame close `:420`; `src/core/main.cpp:703-708`; deferred per-flush atlas repair `src/render/spriteFlushShield.cpp:1060,1185` | `[CoronaBlend]`, `[CoronaDepthExit]`, `[SfFlushCorona]`, `[CoronaExit]`, `[SpriteQuad] tag=flush70CF20` | Entry/exit always pin additive ONE/ONE + canonical depth; SilentPatchSA `C3` tail defers batch into next `0x70CF20` caller; per-flush corona-atlas detector forces blend/depth; `coronaZtest=1` NOPs per-corona ztest toggle `0x6FB17C` (log line 430: `90`). No skip observed. |
| **CPointLights glow dots** `0x700B6B` -> `0x70E780` | `src/core/main_lights.cpp:291-449` colour/premultiply wrapper; `src/render/corona_draw.cpp:714-762` shield; `src/render/coronaShield.cpp:889-976` halo entry | `[PtLightCol]`, `[HaloDraw] site=glow0x700B6B`, `[CoronaDraw] site=glow0x700B6B`, `[CoronaSrc]`, `[SpriteQuad] tag=ptlight` | Glow only if registry `fogType` 1/2 and not `(fogType==1 && type==1)`; body hook `coronaShield.cpp:344` opens window. `f` clamped `[0,255]` (`main_lights.cpp:316-317`), premultiplied when live ONE/ONE (`:400-405`). |
| **CPointLights fog cone / ground pool** `0x700817` -> `0x70E780` | `src/render/coronaShield.cpp:984-1002` `halocone`; `:1028-1068` `haloConeDrawRepair`; `src/render/corona_draw.cpp:805-899` cone receipt/shield | `[ConeReceipt]`, `[CoronaDraw] site=cone0x700817`, `[HaloDraw] site=cone0x700817`, `[ConePremul]` | Cone only when `fogType==1 && type==1`; bypasses `0x700B6B` wrapper, so `haloConeDrawRepair` owns premultiply and f-range handling. **Fixed here: cone now clamps f like glow.** |
| **Traffic-light / street-lamp fixture & lens meshes** | Colored lamps are CCoronas (above); fixture/head meshes are building geometry (`src/render/buildingPipe.cpp:4582`, `src/render/building_materials.h:258-270` prelight/emissive classes; `src/core/weather_sun.cpp:93-129` light/illumination) | `[BldPrelight]`, `[BldTACRoll]`, `[Corona*]` | No separate traffic-light sprite path in our light files; no skip observed. Building prelight is out of this lane's allowed files; no change. |
| **Shader-side glow** | Only `shaders/ps/Glass_Vehicle.hlsl:140-160` emits the emissive lens (`interior = diff * lightBoost * tint`, alpha 1.0). No `*Light*.hlsl` file exists; other HLSL lighting is PBR direct/point lighting (e.g. `VehiclePBR_Modern.hlsl`, `PBR_Common.hlsl`), not lamp sprites. | — | Not changed; CPU c22/c23 now supplies correct red tail tint / 1.5 boost. |

## 3. Root cause of the vehicle-lens split failure

1. **Shared atlas lives on the chassis atomic.** Stock DFFs (`taxi.dff`, `copcarla.dff`,
   `infernus.dff` etc.) have one `vehiclelights128`/`vehiclelightson128` atlas used by
   multiple lens materials inside the `chassis` atomic; the frames named `headlights`,
   `taillights`, `taillights2` are childless dummy frames (no atomics).
   Read-only DFF probe of `taxi.dff`: dummy positions headlights `y=+2.369`,
   taillights `y=-2.726`, taillights2 `y=-2.738`; chassis `vehiclelights128` material
   mesh centroids: front pair `y=+2.30` (x ±0.89), rear pair `y=-2.68` (x ±0.90),
   centre lamp `y=+0.24`.
2. **The game whitens the marker RGB before our callback.** Runtime `[VehLight]` shows
   `matCol=(255,255,255)` for every stock lens material although DFF marker colours are
   `0x00AFFF` / `0xC8FF00` (front) and `0x00FFB9` / `0x003CFF` (rear). The exe light
   pre-pass at `0x4c8220` maps those markers to light flags and writes
   `material->color |= 0xFFFFFF`; `vehPaintSubstitute` (`src/render/vehicle_specular.cpp:771`)
   deliberately does not substitute `PAINTMARK_LIGHT` (`src/extras/veh_shaders.cpp:298-314`).
3. **Classifier had no side signal left.** `ClassifyVehicleSurface` maps `"vehiclelights"`
   to `SURFACE_CAR_HEADLIGHT` (`src/extras/brdfLibrary.h:671`), runtime `matCol` is
   white (so `matRed` is false), texture name contains no `tail/rear/brake`, and the
   node is `chassis` (so node name cannot help). Every lens therefore matched
   `isHeadlight` and received `VehShaders_GetHeadlightTint` + boost 1.2
   (`src/extras/veh_shaders.cpp:425-441`) instead of `GetTaillightTint` + boost 1.5
   (`:443-459`). Rear red texture pixels then got a warm/white wash and lower boost.

## 4. Fixes in our code

### 4.1 Vehicle lens side from geometry (primary fix)

- `src/render/vehicle_glass.cpp:490` — new `vehLightSideFromGeometry(atomic, material)`:
  sums the material's mesh vertices (`RpGeometry->mesh` -> `RpMesh` with matching
  `material`, `RpMesh.indices` into `morphTarget[0].verts`), transforms the centroid
  from atomic space to root-frame space (`RwFrameGetLTM` + `RwMatrixInvert`), and
  classifies `y > +0.10` front (head) / `y < -0.10` rear (tail); cached per
  `(material, geometry)` (128 direct-mapped entries, render thread only, O(1) after first frame).
  Dead-centre lamps (e.g. interior/dome at y≈0) stay unknown and keep legacy name/colour rules.
- `src/render/vehicle_glass.cpp:782-842` — classifier side precedence:
  `nodeTail`, explicit tail texture name, `SURFACE_CAR_TAILLIGHT`, or `geoLightSide < 0`
  => taillight; `nodeHead`, `geoLightSide > 0`, `SURFACE_CAR_HEADLIGHT`, light name
  => headlight; `matRed` only remains a fallback when geometry is unavailable.
  New route reasons: `lens-tail-node`, `lens-tail-geo`, `lens-head-node`, `lens-head-geo`.
- `src/render/vehicle_glass.h:72` and `src/render/vehiclePipe.cpp:2994` — pass owning
  `atomic` into `vehClassifyMesh` (optional; depth-prepass call at `:2922` keeps NULL).
- No tint formulas changed: `vehLensLightTint` still selects
  `GetTaillightTint`/`GetHeadlightTint` and boosts 1.5/1.2; the side bit now reaches it.
- `veh_shaders.cpp` marker/tint tables were **not** edited (out of lane); DFF probe showed
  the four lens markers already map correctly to front/rear via geometry.

### 4.2 Cone/glow intensity-range parity (uniformity hardening)

- `src/render/coronaShield.cpp:1028-1068` — `haloConeDrawRepair` now clamps `RwInt16 f`
  the same way the `0x700B6B` glow wrapper does (`main_lights.cpp:316-317`):
  `<0 -> 255`, `>255 -> 255`, `0..255` unchanged (legacyFaithful still passes f verbatim
  per W6). Previously a cone `f>255` reached `0x70E780` unclamped and could byte-wrap into
  white-hot/arbitrary values while the same light's glow dot saturated at 255.
  Additive premultiply uses the clamped `fPass`; `[ConePremul]` receipt now prints `fA=`.

### 4.3 Not changed / verified

- `Glass_Vehicle.hlsl` light branch alpha remains hardcoded 1.0 (additive lens); material
  alpha variation (204/230/175 on modded lenses) is not used for blending in this path,
  and changing it would dim stock/current outputs without evidence. Left intact.
- `lenscrack` (12 `[VehLight]` lines, surf=160, TAC=OPAQUE) still classifies as a lens
  candidate by its `lens` name; geometry side now routes it front/rear correctly when
  geometry is available. No name-based veto added.
- `coronaZtest=1` (INI) already NOPs the per-corona ztest-off branch `0x6FB17C`, so all
  CCoronas share depth-testing; no config change proposed.
- SilentPatchSA owns `0x6FB621` (`C3 RET`); deferred CCoronas batches are repaired at
  `0x70CF20` by `spriteFlushAdditiveReassert` (8/8 `[SfFlushCorona]` good here). No
  third-party change proposed.

## 5. Validation

| Check | Command | Result |
|---|---|---|
| Negative control | `cl /Zs ... %TEMP%\opencode\zs_negctl_lights.cpp` (`int broken( {`) | **exit 2, fatal error C1075** (expected) |
| Syntax `vehicle_glass.cpp` | `%TEMP%\opencode\zs_lights.bat src\render\vehicle_glass.cpp` (VS2022 x86 project defines/includes) | **exit 0** (only pre-existing `C4005 _CRT_SECURE_NO_WARNINGS`) |
| Syntax `vehiclePipe.cpp` | same bat, `src\render\vehiclePipe.cpp` | **exit 0** (same benign warning) |
| Syntax `coronaShield.cpp` | same bat, `src\render\coronaShield.cpp` | **exit 0** (same benign warning) |
| Shader gate | not run — **no HLSL edited** | n/a |

No build/deploy/taskkill, no `E:\games` writes (`skygfx.ini` and log only read).

## 6. Expected receipts after next run

- Rear lens (e.g. taxi `vehiclelights128` under chassis rear, or any `taillights*` node):
  `[VehLight] ... surf=167 head=0 tail=1 tint=(r,g,b)` with red-dominant tint
  (era/policy dependent; e.g. 90S clear ≈ `(0.995,0.061,0.046)`, PRE80 ≈ `(0.995,0.159,0.100)`);
  `[VehPBRConst] path=light ... c22=(r,g,b,1.000) c23=(1.000,1.500,0.000,0.000)`;
  `[VehGlass2] ... light=1 head=0 tail=1`; `[LightSprite] ... tail=1`.
- Front lens unchanged: `head=1 tail=0 tint=(1.00,0.97,0.90)`, `c23=(1.000,1.200,...)`.
- If route budget reaches the first lens meshes: `[VehGlassRoute] ... verdict=lens
  reason=lens-tail-geo` (rear) / `reason=lens-head-geo` (front).
- Cone draw with `f>255`: `[ConePremul] ... f=<raw> fA=255 a=1.000 out=(...)`; no wrapped
  byte output. Glow path unchanged.
- CCoronas/pointlight: no change expected to existing `[CoronaBlend]`/`[SfFlushCorona]`
  healthy receipts; point-light `[CoronaFlush] quads` should become >0 only in a frame
  where a CPointLights sprite is actually visible.

Fix type: light rendering uniformity | Duration: ~8 min (2026-12-27T23:38Z-2026-12-27T23:46Z) | Files: src/render/vehicle_glass.cpp, src/render/vehicle_glass.h, src/render/vehiclePipe.cpp, src/render/coronaShield.cpp, docs/reports/lights-uniformity.md
