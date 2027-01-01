# Vehicle unification — ONE vehicle resolver, many sliders, past-title presets, chrome = metal + texture detail

Date: 2026-12-31 (UTC) · Lane: unified vehicle system (+ chrome-detection scope extension) · Status: code complete, `cl /Zs` 2/2 exit 0 (pre-existing `C4005` only), `--check-shaders` **113 passed / 0 failed**, runtime capture pending.

User requests (verbatim):
- @294@: *"based on that logic make sure there is one vehicle system that gets broken down same way and all parts get unified whilst legacy funciotn gets rpeserved so we have basicaly many sliders lettign us gett many looks and wher eapproeriate we can selecty presets based on past titles so peopel can quickly tuen the look and perfeomcen whislt our modern one basically inherits all the nbenfits of all the layers we have combined togeher into one ultra realistic and period fitting system"*
- @298@: *"verify tha tchrome detcion works proeprly and replaces assets rpoerly so that when chrome properly working if htereis diffuse texutes or anyting baekd they get reated proprerly and arent jsut turend randomly refeclitve, actualy make the matierla metal and use exsiting tgextruer data fo aditional deatiling to make teh marriage moother thaniks to our unifed mateiral liberary"*

## 0. TL;DR

1. **ONE resolver.** New free vehicle-owned files `src/render/vehicle_system.h` + `vehicle_system.cpp` own:
   `Veh_ResolveParams(config → VehParams)` (title preset + sliders → one per-draw param block), `Veh_MaterialClass()` (the authoritative material class — paint/chrome/glass/light/tire/wheel/cabin/trim/dirt/matte/plastic), `Veh_ChromeAllowed()` (the one chrome-promotion predicate), and **one `[Veh]` correlation receipt**. Pattern copied from `atmos_system.h` / `Atmos_Resolve` (`docs/reports/atmosphere-unification.md`).
2. **Every side-channel branch site in the Env/Modern vehicle callback now reads the resolved block** instead of a literal or its own config read: glass opacity/fresnel, cabin tint floor, matte demotion threshold, chrome promotion, chrome roughness, env gain, gloss gain, spec/clearcoat gain, rim gain, wet gain, wheel alpha-clip ref, PBR layer mask (`c46.x`), chrome texture-detail flag (`c43.x/y/z`). 20 substitution sites in `src/render/vehiclePipe.cpp`, 1 HLSL consumer block (`VehiclePBR_Modern.hlsl main()`), 10 new `Config` fields appended at END of `Config` (after the SSAO lane's 6).
3. **Legacy preserved byte-identical.** `legacyFaithful` never reaches EnvPBR (callback head forwards to the game's own PC callback — unchanged), so the resolver is inert under legacyFaithful; the resolver also pins itself to identity (`out.legacy`). The **`modern` row is the identity preset** (all gains 1.0, `layers = config->vehPBRLayers`, every substituted value is `x * 1.0f` or an untaken `!= 1.0f` branch) → shipped defaults reproduce the pre-resolver output bit-for-bit. Legacy PS2/Spec/Xbox/leeds/Mobile callbacks are untouched.
4. **Many sliders → many looks.** 10 new keys (all *0 = inherit the preset*, the deferred `main_config` patch adds read/save) + the ~25 existing vehicle keys are the single slider layer the resolver consumes. Full table §3, menu row spec §5.
5. **Presets by past title.** `vehicleStyle = auto | ps2 | xbox | vc | sa_classic | modern` (0..5; **auto = follow `vehiclePipe`**, so `modern` is what the default MODERN/GTAIV/NEO pipe and every fresh install resolve to). Each preset is one row of `kPresets[]` in `vehicle_system.cpp` = the documented param block (§4) **and** the performance tier (its `layers` mask removes per-pixel shader work). `modern` = combined best = all layers (PBR + env + IBL + clearcoat + rim + sky + normal buffer) + texel-detailed metal chrome.
6. **Chrome (§6).** Consolidated 3 detectors into `Veh_MaterialClass` + `Veh_ChromeAllowed`. Fixed the "randomly reflective" side-channel: the frame-name keyword walk (`chrome/bumper/trim/exhaust/grille/muffler/wing/spoiler`, 16 parent frames, `markAtomicMaterialsChrome` sets bit 3 on **every** material of the atomic) promoted whole atomics — car paint, cabin, glass, decals — to `SURFACE_CAR_CHROME`. Now only unpainted hardware may be promoted. Chrome is now **textured metal**: the diffuse texel drives metal F0, reflection hue, reflection coverage and roughness (SM3.0 albedo→metal via `c43`, no SM4 metalness texture, no new register); `chromeTextureDetail = 0` keeps the legacy flat mirror.

## 1. Side-channel inventory (site → current branch → resolver mapping)

Every vehicle-side decision that was made independently BEFORE this lane (file:line = post-edit `vehiclePipe.cpp` unless noted):

| # | Site | Current branch (side-channel) | Resolver mapping |
|---|---|---|---|
| 1 | `vehicle_glass.cpp:690-750` `vehClassifyMesh` — glass route | `VehShaders_IsGlassTexture(texName, hasAlpha, material->color.alpha)` (name table + **alpha<200 fallback**) + `windscreen*` node | `Veh_MaterialClass()` — class first (windscreen→GLASS, cabin→CABIN veto, paint marker / paint-texture→PAINT, lens→LIGHT, tire→TIRE, name-table glass, then the alpha fallback only for unknown names, chrome→CHROME, wheel→WHEEL). `vehClassifyMesh` stays the route owner (legacy `[VehGlassRoute]` tokens intact) and its vetoes now agree with the class |
| 2 | `vehicle_glass.cpp:672` `vehNameIsCabin` — cabin veto | name nouns `interior/cabin/dash/seat/carpet/console/upholst/headrest/armrest` | folded into `Veh_MaterialClass` (`VEH_MAT_CABIN`) — one predicate, four consumers (glass veto, cabin alpha policy, matCol lift, chrome gate) |
| 3 | `vehiclePipe.cpp:3038` glass opacity | `opacity = material->color.alpha / 255` | `× vp.glassOpacity` (slider `vehGlassOpacity` / preset: ps2 0.80, xbox 0.95, vc 0.90, sa 1.00, modern 1.00) |
| 4 | `vehiclePipe.cpp:3114` glass reflection strength | `glassC23[2] = gtStr` (lens policy) | `× vp.glassFresnel` (slider `vehGlassFresnel` / preset: ps2 0.30, xbox 0.60, vc 0.85, sa 0.45, modern 1.00) |
| 5 | `vehiclePipe.cpp:3813` cabin tint floor | hard literal `cabinTintMax >= 0.05f` | `>= vp.cabinLight` (slider `vehCabinLight`, preset default 0.05) |
| 6 | `vehiclePipe.cpp:3937` matte/unpainted-trim demotion | hard literal `lo >= 224` | `>= vp.matteThreshold` (slider `vehMatteThreshold`, preset default 224) |
| 7 | `vehiclePipe.cpp:3954-3966` frame-name chrome promotion | `VehShaders_FrameNameIsChrome(atomic)` → `surfType = SURFACE_CAR_CHROME` (whole atomic) | `frameNameChrome && Veh_ChromeAllowed(surfType, texName, paintMarker, cabin, unpaintedBodyTrim, modulate)` — see §6 |
| 8 | `vehiclePipe.cpp:3902` threshold chrome | `rawShininess >= refl.chromeThreshold && (hasEnv1\|\|hasEnv2)` (default 0 = off) | kept (env-map property of the material, not a frame name); documented, still opt-in |
| 9 | `vehiclePipe.cpp:4033` chrome roughness | `glossiness = refl.chromeGloss` only | `× vp.chromeRoughMult` (`vehChromeRoughness`; branch not taken at 1.0) |
| 10 | `vehiclePipe.cpp:4055` paint BRDF upload | `glossiness` (paint row / BRDF row / chrome row) | `× vp.glossGain` (preset: ps2 0.85, xbox 1.00, vc 0.95, sa 0.90, modern 1.00) |
| 11 | `vehiclePipe.cpp:4124` env reflection weight | `refl.EnvIntensity()` | `× vp.envGain` (preset: ps2 0.75, xbox 1.00, vc 1.25, sa 0.85, modern 1.00) + `ReflectionProfile.chromeEnvBoost` untouched |
| 12 | `vehiclePipe.cpp:2793-2794` c44 `{chromeClearcoat, envSpecularityMult}` | direct `refl.chromeClearcoat / refl.envSpecularityMult` | `× vp.clearcoatGain` (`vehPaintClearcoat`; ps2 0, xbox 0.85, vc 0, sa 0.35, modern 1.0) and `× vp.specGain` (ps2 0.5, xbox 1.25, vc 0.8, sa 0.75, modern 1.0) |
| 13 | `vehiclePipe.cpp:3575 / 4161 / 4202-4247` PBR layer mask | `config->vehPBRLayers` (5 sites) | `vp.layers` (MODERN = `config->vehPBRLayers`; ps2 0x27, xbox 0x7F, vc 0x27, sa 0x67) |
| 14 | `vehiclePipe.cpp:3649` wheel alpha clip | hard literal `0x60` (5 writes) | `vp.wheelClipRef` (`vehWheelClipAlpha`, preset default 0.376 → 96 = 0x60) |
| 15 | `vehiclePipe.cpp:4314` wet roads on cars (PS c20.z) | `vehWetClamp(vehWetEnv ? WetRoads : 0)` | `vehWetClamp((...) * vp.wetGain)` (preset: ps2 0, xbox 0.6, vc 0.25, sa 0.5, modern 1.0) |
| 16 | `vehiclePipe.cpp:4705` c43 `vehAlphaParams` | `{0,0,0,shaderAlpha}` | `{vp.chromeTexDetail, isChrome, vp.rimGain, shaderAlpha}` |
| 17 | `VehiclePBR_Modern.hlsl main()` — rim | hard literal `0.10 * lB3` | `* rimGain` (`c43.z`, `vehRimLight`) |
| 18 | `VehiclePBR_Modern.hlsl main()` — metal response | `kr = max(kr, metallicness * 0.65)`; `reflTint = white↔matCol`; `F0 = grey(specularF0)`; no texel input | `metalW = chromeTextureDetail * metalFlag * metallicness`; texel drives `F0`, `reflTint`, `kr` floor and `glossiness` (§6.3) |
| 19 | `vehicle_env.cpp:745-1050` `ResolveReflectionProfile` | reflection profile (OFF/SPECULAR/BALANCED/FULL) + override mask | **kept** as the user-knob layer; the resolver reads the same config knobs and applies preset gains on top. One `refl` copy per callback (unchanged) |
| 20 | `veh_specular.cpp` `[VehSun]` / `vehSunPinUpdate` / `uploadLights` | vehicle light pin adoption — env/game light property, not a material branch | kept as-is (no side-channel defect; the light pin is a frame-level engine property) |
| 21 | `envmap.cpp` `EnvCadenceDecide` / `RenderSphereReflections` | env capture cadence (quality budget) | untouched (out of the look-switch contract; cost is already driven by `envMapSize`, `envMapUseLODs`, `envMapFarClipMult`) |
| 22 | PS2 / Specular / Xbox / leeds / mobile callbacks (`vehiclePipe.cpp:550-2097`) | own per-pipe env/spec logic, `vehResolveLegacyReflScalars()` | **unchanged** (legacy preserved; `vehicleStyle=auto` maps PS2→ps2 / XBOX→xbox / VCS→vc / PC·SPEC·ENV→sa_classic so an existing INI's look is a no-op) |

Every `× 1.0f` row is IEEE-exact identity; row 9/18 are guarded by `!= 1.0f` / `metalW == 0` (identity lerp). Chrome promotion (row 7) and chrome metal detail (row 18) are intentional behavior fixes — see §6 and §7.

## 2. Resolver architecture

### 2.1 `src/render/vehicle_system.h` (new) — API

```cpp
enum VehStyle { VEH_STYLE_AUTO=0, VEH_STYLE_PS2=1, VEH_STYLE_XBOX=2,
                VEH_STYLE_VC=3, VEH_STYLE_SA_CLASSIC=4, VEH_STYLE_MODERN=5 };
enum VehCostTier { VEH_COST_TIER_PS2=0, XBOX=1, VC=2, SA=3, MODERN=4 };
enum VehMaterialClass { UNKNOWN, PAINT, CHROME, GLASS, LIGHT, TIRE, WHEEL,
                        CABIN, TRIM, DIRT, DECAL, MATTE, PLASTIC, OTHER };

struct VehStylePreset { int style; const char *name; int layers; int costTier;
    float envGain, fresnelGain, specGain, glossGain, clearcoatGain, rimGain,
          glassOpacity, glassFresnel, cabinLight, matteThreshold, wheelClip,
          wetGain, chromeTexDetail, chromeRoughMult; };

struct VehParams { int style; const char *styleName; int costTier, layers;
    float envGain, fresnelGain, specGain, glossGain, clearcoatGain, rimGain, wetGain;
    int wheelClipRef; int matteThreshold; float glassOpacity, glassFresnel,
    cabinLight, cabinLift, chromeTexDetail, chromeRoughMult; bool legacy; };

void Veh_ResolveParams(VehParams &out);            // ONE resolver
const VehStylePreset *Veh_StylePreset(int style);  // preset table row
const char *Veh_StyleName(int); const char *Veh_CostTierName(int);
int  Veh_StyleForPipe(int vehiclePipe);            // AUTO -> concrete style
VehMaterialClass Veh_MaterialClass(const char *texName, int surfType, int matAlpha,
                                   bool paintMarker, const char *nodeName);
const char *Veh_MaterialClassName(VehMaterialClass);
bool Veh_ChromeAllowed(int surfType, const char *texName, bool paintMarker,
                       bool cabinMesh, bool unpaintedBodyTrim, bool modulate);
bool Veh_ChromeName(const char *texName);
void Veh_Receipt(const VehParams&, const char *route, const char *cls,
                 const char *texName, int chrome, int metal);
```

`Veh_ResolveParams` is a pure read of `config` (style + the 10 appended fields) → `VehParams`; no hidden state, idempotent per callback, called **once per EnvPBR callback** at `vehiclePipe.cpp:2772` (same place as `ResolveReflectionProfile()`). `vehLegacyFaithful()` → `out.legacy=true`, slider overrides skipped.

### 2.2 `Veh_ResolveParams` precedence

```
style  = config->vehicleStyle                       (1..5, explicit)
       : Veh_StyleForPipe(config->vehiclePipe)      (0 = auto)
row    = kPresets[style]
params = row values                                 (MODERN row = identity)
then, per slider: if(field > 0) param = field       (0 = inherit the preset;
                                                     vehChromeTexDetail < 0 forces 0)
MODERN keeps layers = config->vehPBRLayers; ps2/xbox/vc/sa_classic use row.layers
```

### 2.3 ONE receipt — `[Veh]`

Emitted from the mesh loop of EnvPBR (`vehiclePipe.cpp:3152` glass/light, `3674` rubber/wheel, `4042` opaque) via the single `Veh_Receipt()`:

```
[Veh] style=modern(modern) tier=4 layers=0xFF route=opaque class=chrome tex='vehiclegeneric256' mat=chrome chrome=1 metal=1 envGain=1.00 fresnelGain=1.00 specGain=1.00 glossGain=1.00 clearcoatGain=1.00 glass=(op=1.00 fres=1.00) cabinLight=0.050 matteThr=224 wheelClip=96 rimGain=1.00 wetGain=1.00 chrome=(detail=1.00 rough=1.00) legacy=0 n=1/96
```

- Change-gated on `(route, class, tex pointer, chrome, metal)` + 12 quantized params; first call always prints, later prints need a change **and** the 2 s `dbglog_throttle("Veh")`; hard cap 96 lines/session.
- Legacy tokens are **untouched and still emitted** at their original sites: `[VehRefl]`, `[VehGlassRoute]` / `[VehGlassRefl]` / `[VehGlass2]` / `[VehInterior]`, `[VehPaint]`, `[VehBlack]`, `[VehPBRConst]`, `[CopPaint]`, `[CopTrim]`, `[WheelSpec]`, `[LensFinal]`, `[VehSun]`. `[Veh]` is appended, not a replacement — no parser breaks.

## 3. Slider list (key / range / default / drives what)

New keys appended at END of `Config` (`src/skygfx.h:1148-1190`); **all are 0 = inherit the style preset default** until the `main_config.cpp` patch lands (§9) — the resolver then uses the preset value (the same default a saved INI would carry). Existing keys are consumed by `ResolveReflectionProfile()` / the mesh loop as before; every one of them still works.

| Key | Type / range | Default (modern) | Drives what (resolver → register) |
|---|---|---|---|
| `vehicleStyle` | int 0..5 (names accepted by the deferred parser patch) | 0 = auto → `modern` on the default pipe | style row: all gains + layer mask + cost tier |
| `vehGlassOpacity` | float 0..2 | 0 → 1.00 | Glass_Vehicle `c22.w` opacity = α/255 × gain (`vehiclePipe.cpp:3038`) |
| `vehGlassFresnel` | float 0..2 | 0 → 1.00 | Glass_Vehicle `c23.z` glass reflection strength (`:3114`) |
| `vehCabinLight` | float 0.01..0.25 | 0 → 0.050 | cabin matCol tint-lift threshold (`:3813`) |
| `vehMatteThreshold` | float 32..255 | 0 → 224 | unpainted-trim demotion colour floor (`:3937`) |
| `vehWheelClipAlpha` | float 0..1 | 0 → 0.376 (=96=0x60) | wheel/rubber cutout `ALPHAREF` (`:3649`) |
| `vehRimLight` | float 0..4 | 0 → 1.00 | PS `c43.z` rim gain (`VehiclePBR_Modern.hlsl` rimLight; 0 = off) |
| `vehPaintClearcoat` | float 0..1 | 0 → 1.00 | PS `c44.x` clearcoat lobe gain (`:2793`) |
| `vehChromeTexDetail` | float −1..1 | 0 → 1.00 (MODERN); ps2/vc/sa 0.00 | PS `c43.x/y` metal albedo detail; **<0 = force 0 (flat mirror)** |
| `vehChromeRoughness` | float 0..2 | 0 → 1.00 | chrome BRDF roughness multiplier on `chromeGloss` (`:4033`) |
| *(existing)* `vehEnvIntensity` 0..0.4 | 0.4 | env coverage `c3.x` (× `envGain`) |
| *(existing)* `envFresnel` | 0.4 | legacy Env cb env lerp weight |
| *(existing)* `envPower` | 20 | sun-glint exponent `c1.y` (PS) |
| *(existing)* `envShininessMult` / `envSpecularityMult` | 1 / 1 | env shininess shaping / `c44.y` spec combine (× `specGain`) |
| *(existing)* `vehPBRLayers` | 255 | `c46.x` layer mask (MODERN only; other styles override) |
| *(existing)* `vehPrelightFallback` | 0.15 | VS lit-colour floor (VS c28.x) |
| *(existing)* `pbrIblAmbientWeight` | 0.5 | PS `c20.x` IBL ambient weight |
| *(existing)* `vehEnvFallback` / `vehEnvStrengthMode` / `vehEnvMask` | 1/1/1 | PS `c20.y` / `c44.z` / `c20.w` |
| *(existing)* `vehWetEnv` | 1 | PS `c20.z` wet response (× `wetGain`) |
| *(existing)* `vehEnvGlint` | 0 | PS `c44.w` mobile-style sun glint |
| *(existing)* `vehChromeEnvThreshold` | 0 | env-map-shininess chrome promotion (0 = off) |
| *(existing)* `vehAutoChrome` | 1 | frame-name chrome walk (now gated by `Veh_ChromeAllowed`) |
| *(existing)* `chromeF0` / `chromeGloss` / `chromeMetallic` / `chromeEnvBoost` / `chromeClearcoat` | 0.56 / 0.90 / 1.0 / 1.0 / 0.6 | chrome metal: F0 (`c22.y`), gloss (`c22.x`), metallicness (`c22.w`), env boost (`c3.x`), clearcoat (`c44.x`) |
| *(existing)* `envMapSize` / `envMapUseLODs` / `envMapFarClipMult` | — | env capture cost/quality (`envmap.cpp`) |

> `vehGlassOpacity` .. `vehChromeRoughness` are additive; values clamp in `Veh_ResolveParams` (NaN/non-finite falls back to the preset value via `vehFiniteGain`).

## 4. Preset table (past title → param block → expected look → cost tier)

Source of truth: `kPresets[]` in `src/render/vehicle_system.cpp`. Layer bits: `base=1 env=2 spec=4 rim=8 IBL=16 sky=32 clearcoat=64 normalbuf=128`.

| style | cost tier | layers | envGain | specGain | glossGain | clearcoat | rim | glass op/fres | wet | chrome detail / rough | expected look |
|---|---|---|---|---|---|---|---|---|---|---|---|
| **ps2** (GTA3/VC/SA PS2) | 0 (cheapest) | 0x27 base+env+spec+sky | 0.75 | 0.50 | 0.85 | 0.00 | 0.00 | 0.80 / 0.30 | 0.00 | 0.00 / 1.00 | vertex-lit body with an envmap bounce; dimmer glass, no IBL/clearcoat/rim, dry, simple flat mirror chrome |
| **xbox** | 1 | 0x7F + rim+IBL+clearcoat | 1.00 | 1.25 | 1.00 | 0.85 | 1.00 | 0.95 / 0.60 | 0.60 | 0.50 / 1.00 | sharper direct-light specular and rim, visible clearcoat + IBL, semi-detailed metal chrome |
| **vc** (Vice City PC) | 2 | 0x27 | 1.25 | 0.80 | 0.95 | 0.00 | 0.00 | 0.90 / 0.85 | 0.25 | 0.00 / 0.85 | heavy mirror-like env reflection, bright glass sheen, no clearcoat, glossier flat chrome |
| **sa_classic** (SA PC) | 3 | 0x67 + clearcoat | 0.85 | 0.75 | 0.90 | 0.35 | 0.35 | 1.00 / 0.45 | 0.50 | 0.00 / 1.00 | original SA material response: moderate env, light clearcoat + rim, half wet, flat chrome |
| **modern** (DEFAULT, GTAIV/NEO/MODERN pipe) | 4 (full) | config (0xFF) | 1.00 | 1.00 | 1.00 | 1.00 | 1.00 | 1.00 / 1.00 | 1.00 | **1.00** / 1.00 | combined best of every layer: PBR base + env + IBL + sky tie + clearcoat + rim + wet-night response + glass Fresnel + cabin fix + wheel clip + **texel-detailed metal chrome**; bit-identical to the pre-lane look except the chrome fix |

`auto` (the default when `vehicleStyle` is absent/0) resolves through `Veh_StyleForPipe(config->vehiclePipe)`:

| vehiclePipe | CAR_PS2 | CAR_PC | CAR_XBOX | CAR_SPEC | CAR_MOBILE | CAR_NEO | CAR_LCS | CAR_VCS | CAR_ENV | CAR_GTAIV | CAR_MODERN |
|---|---|---|---|---|---|---|---|---|---|---|---|
| → style | ps2 | sa_classic | xbox | sa_classic | xbox | modern | ps2 | vc | sa_classic | modern | **modern** |

So the existing preset system (`ApplyPreset` → `vehiclePipe`) already selects the matching title look without any menuing: vanilla baseline (`vehiclePipe = CAR_PS2`) → `ps2`; the default/max preset (`CAR_MODERN`) → `modern`; Xbox preset → `xbox`; VCS → `vc`. (`src/core/presets_vanilla.cpp` unchanged — the explicit `c->vehicleStyle` write is the deferred patch §9.)

## 5. Menu spec (proposals only — menu files are menu-lane owned, not edited)

`src/core/menu_settings.cpp` (vehicle section, after the chrome rows ~line 1975):

| Row label | key | widget | range/step |
|---|---|---|---|
| Vehicle style | `vehicleStyle` | combo: Auto, PS2, Xbox, Vice City, SA Classic, Modern | 0..5 |
| Glass opacity | `vehGlassOpacity` | slider | 0.0..2.0 step 0.05 |
| Glass reflection | `vehGlassFresnel` | slider | 0.0..2.0 step 0.05 |
| Cabin light floor | `vehCabinLight` | slider | 0.01..0.25 step 0.005 |
| Matte trim threshold | `vehMatteThreshold` | slider | 32..255 step 1 |
| Wheel alpha clip | `vehWheelClipAlpha` | slider | 0.0..1.0 step 0.01 |
| Rim light | `vehRimLight` | slider | 0.0..4.0 step 0.05 |
| Paint clearcoat | `vehPaintClearcoat` | slider | 0.0..1.0 step 0.05 |
| Chrome texture detail | `vehChromeTexDetail` | slider | −1..1 step 0.05 (neg = flat mirror) |
| Chrome roughness | `vehChromeRoughness` | slider | 0.0..2.0 step 0.05 |

`menu_core.cpp` known-key table: add the 10 keys. `menu_settings.cpp` category classifier: they belong to the vehicle category (same branch as `vehPBRLayers`).

## 6. Chrome detection (scope extension @298@)

### 6.1 Detection inventory — what exists today (file:line) + live-fire evidence

| Detector | Site | Rule | Live-fire (`E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, read-only, pid/run 18:45–18:53) |
|---|---|---|---|
| **A. Name table** (authoritative) | `src/extras/brdfLibrary.h:654` `{ "chrome", NULL, SURFACE_CAR_CHROME, BRDF_CTX_BOTH }` (first-match-wins, `ClassifyVehicleSurface` → `VehShaders_GetSurfaceType`); BRDF row `brdfLibrary.h:457` `Car Chrome 0.56 / 0.90` | any texture name containing `chrome` | `:593` `texdb: classify 'chromeffect' surfaceType=161 (Car Chrome)`; `:594` `'chromepipe2_32hv'`; `:598` `'cj_chrome2'`; `:599` `'cj_chrome2_cstvunit'` |
| **B. Frame-name keyword walk** | `src/extras/veh_shaders.cpp:803-806` `chromeFrameKeywords = {chrome,bumper,trim,exhaust,grille,muffler,wing,spoiler}`, `:824-876 VehShaders_FrameNameIsChrome` (walks **16 parent frames**), `:809-822 markAtomicMaterialsChrome` (ORs bit 3 into `surfaceProps.specular` of **every material of the atomic**); consumed `vehiclePipe.cpp:3954-3966` | frame node name matches → whole atomic `= SURFACE_CAR_CHROME` | `:4829` `[CopPaint] frame=50370 draw=0 tex='vehiclegeneric256' surf=161(chrome) cls(flags=0x37 mod=0 rawShine=0.000 frameChrome=1 promo=0 thr=1.807) matCol=(1.000,1.000,1.000) … c22=(0.980,0.560,0.000,1.000) c23=(0,0.200,1.000)`; **16 `frameChrome=1` receipts** in the run (all `vehiclegeneric256`, flags 0x37 = no MODULATE → legit unpainted trim; `c22.z=0.000` = neutral metal tint, `c22.w=1.000` metallic) |
| **C. Env-map shininess threshold** | `vehiclePipe.cpp:3902` `chromeShiny = refl.chromeThreshold > 0 && (hasEnv1\|\|hasEnv2) && rawShininess >= threshold`; used `:3988` (`chromePromoted`) | MatFX env shininess ≥ `vehChromeEnvThreshold` (default **0 = off**) | `thr=1.807` logged (default `vehChromeEnvThreshold` comes from the preset layer); `promo=0` on every receipt — not firing in this run |
| **D. `vehNameIsHardware`** | `src/extras/veh_shaders.cpp:531-545` (`trim, chrome, arch, molding, moulding, pillar`) | only vetoes the glass path, never promotes | `VehShaders_IsGlassTexture` `:574` |
| **E. Hardcoded mirrors in older pipes** | `vehiclePipe.cpp` PS2/Xbox/leeds/mobile cbs consume `envmap` flags only (no chrome class) | env-map driven | not chrome-specific |

**ABSENT:** there is no per-material chrome classifier, no attribute (`#` texture suffix) parsing, and no way for a material to be chrome *because of its own texture/class* independent of its parent frame name.

### 6.2 Defect root cause — "chrome parts randomly reflective / baked textures ignored"

1. **Detector B is a side-channel used as a material branch** (the same defect class as `upstream-rootcause-veflect-yellow.md` §3): an *ordination* keyword on a frame (or any of its 16 ancestors — vehicle clumps commonly name a parent `wing`, `spoiler`, `bumper`, `trim`) promotes **every material** of that atomic to `SURFACE_CAR_CHROME`, regardless of what the material is. `markAtomicMaterialsChrome()` even makes it sticky by mutating the geometry's `surfaceProps.specular` bit 3. Result: paint-marked panels, cabin, glass/lens, livery decals in such atomics get the chrome mirror row (metallicness 1, `chromeF0` 0.56, `chromeGloss` 0.90, env `× chromeEnvBoost`, neutral `specTint = 0`).
2. **Chrome is a flat mirror that ignores the texture.** Even for `chrome`-named textures (grille meshes, `chromepipe2_32hv`, textured bumpers with baked bolts/lettering):
   - CPU: `vehDedupePBR(..., specularTint * (1 − metallicness), metallicness)` → `specTint = 0` → shader `F0 = grey(specularF0)` (no texel colour), `reflTint = white` (`tintStrength = 0.35·(1−metallicness)·…` = 0) → a colourless mirror;
   - HLSL `kr = max(kr, metallicness * 0.65)` → **flat 65 % mirror coverage at every angle regardless of the texel**, `envCap = 1.25`; `EnvComposite(layer1, envCol, kr)` replaces ~65 %+ of the body → the diffuse texture is barely a tint behind a uniform mirror. Baked detail cannot read: "turned randomly reflective" (any chrome-class pixel is mirror; any non-chrome pixel in a promoted atomic is mirror too).
3. **Threshold detector C** keys on `rawShininess` alone, again not on material class (off by default; left opt-in and documented).

### 6.3 Metal + texture-detail design (SM3.0, no new register)

Chrome becomes a **first-class material class** (`VEH_MAT_CHROME`) whose metal response consumes the diffuse texture as its own data:

**CPU (resolver + `vehiclePipe.cpp`)**
- `Veh_MaterialClass()` decides CHROME from the name table / `Veh_ChromeName`, and `Veh_ChromeAllowed()` is the **only** gate the frame-name walk must pass (§6.4). No new chrome is created by `Veh_ChromeAllowed`; it only *removes* false chrome.
- A chrome material keeps the metal row: `metallicness = refl.chromeMetallic` (1.0), `specular = refl.chromeF0` (0.56), `glossiness = refl.chromeGloss` (0.90) shaped by `vp.chromeRoughMult`.
- `c43 = { chromeTextureDetail (vp.chromeTexDetail), chromeFlag (surfType == SURFACE_CAR_CHROME), rimGain, shaderAlpha }` (`vehiclePipe.cpp:4705`). One `SetPixelShaderConstant(43)` as before.

**GPU (`shaders/ps/VehiclePBR_Modern.hlsl main()`)**
```hlsl
float metalDetail = saturate(vehAlphaParams.x) * saturate(vehAlphaParams.y); // detail × chrome class
float metalW      = metalDetail * saturate(metallicness);                    // 0 for every non-chrome draw
float3 texelRGB   = saturate(diff.rgb);
float diffLuma    = Luma(texelRGB);
// 1) metal F0 = metal colour × texel        (albedo -> specular, GGX sun/light/cluster lobes)
F0 = lerp(F0, F0 * texelRGB, metalW);
// 2) metal reflection hue = texel colour    (a dark bolt/grille texel reflects dark, not white)
reflTint = lerp(reflTint, texelRGB, metalW);
// 3) reflection COVERAGE from the texel     (dark baked detail = less mirror, bright polished = full)
kr = max(kr, metallicness * 0.65 * lerp(1.0, lerp(0.30, 1.0, saturate(diffLuma * 1.25)), metalW));
// 4) roughness from the texel               (dark detail rougher -> blurrier envLod + softer lobe)
glossiness = lerp(glossiness, glossiness * (0.60 + 0.40 * saturate(diffLuma * 1.35)), metalW);
```
- `metalW == 0` for paint, wheel alloy, trim, cabin, glass (chrome flag 0 or metallicness 0) → every `lerp` is the identity → non-chrome draws byte-identical.
- SM3.0 only: `lerp/mul/saturate/Luma`; no metalness texture, no SM4 PBR workflow, no new register (`c43.xyz` were unused; only `.w` was read before).
- Texture role: the diffuse texel is now the metal's **specular colour** and its **detail signal** (coverage/roughness) — the texture is neither ignored (flat mirror) nor painted over the metal as diffuse gloss; it modulates the metal response. This is the "marriage" of texture data + unified material library: the BRDF row supplies the metal base (`chromeF0`/`chromeGloss`/metallic 1) and the texture supplies the per-texel variation.
- `chromeTextureDetail = 0` (`vehChromeTexDetail < 0` or the ps2/vc/sa_classic presets) → old flat mirror chrome exactly.

### 6.4 Chrome promotion gate — `Veh_ChromeAllowed()` (`vehicle_system.cpp`)

```
allowed = !cabin && !paintMarker && !vehNameIsPaintTexture(texName)
          && ( Veh_ChromeName(texName)                       // "chrome" in the name: always
               || surfType == SURFACE_CAR_CHROME             // name table
               || (surfType == SURFACE_CAR_BODY && unpaintedBodyTrim) )  // white, non-modulate trim
denied  = SURFACE_CAR_GLASS, HEADLIGHT, TAILLIGHT, TIRE, DIRT, RUST, LEATHER,
          FABRIC, CARBON, WHEEL, MATTE, PLASTIC, RUBBER, any painted body
```
Call site: `vehiclePipe.cpp:3954-3966` (`frameChrome = VehShaders_FrameNameIsChrome(atomic) && Veh_ChromeAllowed(...)`). The legitimate live-fire case (`vehiclegeneric256`, flags 0x37, white, no paint marker → `unpaintedBodyTrim == true`) still passes — unchanged look. Promoted paint/cabin/glass/decal in `bumper/wing/trim` atomics no longer turn mirror.

### 6.5 Chrome sliders + receipts

- Sliders: existing `chromeF0`, `chromeGloss`, `chromeMetallic`, `chromeEnvBoost`, `chromeClearcoat`, `vehChromeEnvThreshold`, `vehAutoChrome`; new `vehChromeTexDetail` (0..1, neg = flat mirror) and `vehChromeRoughness` (0..2). Per-title chrome: ps2/vc/sa_classic = flat mirror (`detail 0`), xbox = half detail, modern = full detail. Folded in the `vehicleStyle` presets — no separate `chromeStyle` key needed (documented; a `chromeStyle` alias can be added in the deferred parser if wanted).
- Receipts to expect after the fix:
  - `[Veh] style=modern … route=opaque class=chrome tex='chromepipe2_32hv' mat=chrome chrome=1 metal=1 … chrome=(detail=1.00 rough=1.00)` on every chrome-named texture;
  - `[Veh] … class=paint … chrome=0 metal=0` on a paint-bodied `bumper/wing/trim` atomic (pre-fix these printed `[CopPaint] … frameChrome=1 … surf=161(chrome)`);
  - `[CopPaint] … surf=161(chrome) frameChrome=1` **only** for unpainted white trim;
  - zero `[Veh] … class=glass/cabin … chrome=1`.

## 7. Legacy proof

- `vehLegacyFaithful()` is checked at the head of `CCustomCarEnvMapPipeline__CustomPipeRenderCB_EnvPBR` (`vehiclePipe.cpp:2492`) and of the switch dispatch (`:5151`): under `legacyFaithful` every vehicle draw runs the game's own PC callback — EnvPBR (hence the resolver, the `[Veh]` receipt, the chrome gate and the HLSL metal terms) **never executes**. The HLSL metal terms are `metalW == 0` whenever the shader is reached without the resolver (chrome flag `c43.y` defaults 0), so even a direct shader bind is unchanged.
- `Veh_ResolveParams` sets `legacy=true` and skips all slider overrides; with `vehicleStyle` zero-initialised and the config zero-init, the modern row is `x * 1.0f` identities at every substitution site (rows 3-16 of §1); rows 9/18 are branch-guarded.
- Legacy PS2 / Spec / Xbox / leeds / Mobile callbacks (`vehiclePipe.cpp:550-2097`) are untouched; their reflection scalars still come from `vehResolveLegacyReflScalars()`.
- `presets_vanilla.cpp` (vanilla baseline) sets `vehiclePipe = CAR_PS2` → `auto` resolves `ps2`; nothing in the vanilla preset changes.
- Intentional behavior deltas vs. pre-lane code (both non-legacy, both the point of this lane): (1) chrome promotion is class-gated; (2) `modern` chrome = texel-detailed metal (`metalW = 1` on chrome draws). Both are inert under `legacyFaithful`.
- No shader resource/entry/register-layout change (only `main()` body reads `c43.xyz`, previously documented free) → `--check-shaders` surface unchanged (113/0, verified).

## 8. Performance tiers (look ⇄ cost)

| Tier | style | What is compiled/executed per pixel | FPS-relevant switches |
|---|---|---|---|
| 0 | ps2 | `c46.x = 0x27`: base + env + spec + sky only. The shader's `lB3` (rim), `lB4` (IBL sample/`SkySample`), `lB6` (clearcoat lobe + RAGE wide second lobe), `lB7` (normal buf) are 0 → those terms fold out in the branch/lerp; no IBL texture bound (c46.y still set but `lB4=0`), no clearcoat `pow()` lobes, no wet response (`wetGain=0`) | `envGain 0.75` (less mirror coverage), `specGain 0.5` (fewer GGX lobes non-zero via `c44.y` multiply — still computed), `clearcoat 0`, `rim 0`, `wet 0` |
| 1 | xbox | `0x7F`: + rim + IBL + clearcoat; normal buffer still off | `specGain 1.25`, `wet 0.6` |
| 2 | vc | `0x27` as ps2 but heavy env (`envGain 1.25`, glass 0.85) | `clearcoat 0`, `rim 0` |
| 3 | sa_classic | `0x67`: + clearcoat, no rim/IBL | `wet 0.5` |
| 4 | modern | `config->vehPBRLayers` (0xFF): everything (PBR + IBL + clearcoat + rim + normal-buffer path) | `vehPBRLayers` itself is the per-layer master switch (`bit0..bit7`); `envMapSize`/`envMapUseLODs`/`envMapFarClipMult` cut the env capture; `depthPrepassEnable`/`ssaoEnable`/`smaaEnable` add post passes |
| — | all | `vehWheelClipAlpha`, `vehRimLight`, `vehPaintClearcoat` etc. are scalar multiplies — **no extra cost**; `vehChromeTexDetail` costs 3 `lerp` + 1 `Luma` in `main()` (metal-only effect) | the only real fps levers are `vehicleStyle` (layer mask), `vehPBRLayers`, and env capture keys |

`[Veh]` prints `tier=` and `layers=` on every change so a log can be correlated with fps.

## 9. Deferred patches (owned by other lanes / uncommitted hunks)

### 9.1 `src/core/main_config.cpp` (uncommitted hunks from the clouds lane — not edited)

`readIni`, after `c->vehEnvGlint` (line 2303):
```cpp
	// ---- UNIFIED VEHICLE SYSTEM (docs/reports/vehicle-unification.md) ----
	// 0 = inherit the style preset / auto style. All builder/read defaults 0.
	{
		std::string vs = cfg.get("SkyGfx", "vehicleStyle", "");
		int sv = readint(vs, 0);
		if(!vs.empty()){
			if(vs=="ps2"||vs=="PS2") sv = 1;
			else if(vs=="xbox"||vs=="Xbox") sv = 2;
			else if(vs=="vc"||vs=="VC"||vs=="vcs") sv = 3;
			else if(vs=="sa_classic"||vs=="sa"||vs=="SA") sv = 4;
			else if(vs=="modern"||vs=="Modern") sv = 5;
			else if(vs=="auto"||vs=="Auto") sv = 0;
		}
		c->vehicleStyle     = clampInt(sv, 0, 5);
		c->vehGlassOpacity  = readfloat(cfg.get("SkyGfx", "vehGlassOpacity", ""), 0.0f);
		c->vehGlassFresnel  = readfloat(cfg.get("SkyGfx", "vehGlassFresnel", ""), 0.0f);
		c->vehCabinLight    = readfloat(cfg.get("SkyGfx", "vehCabinLight", ""), 0.0f);
		c->vehMatteThreshold= readfloat(cfg.get("SkyGfx", "vehMatteThreshold", ""), 0.0f);
		c->vehWheelClipAlpha= readfloat(cfg.get("SkyGfx", "vehWheelClipAlpha", ""), 0.0f);
		c->vehRimLight      = readfloat(cfg.get("SkyGfx", "vehRimLight", ""), 0.0f);
		c->vehPaintClearcoat= readfloat(cfg.get("SkyGfx", "vehPaintClearcoat", ""), 0.0f);
		c->vehChromeTexDetail = readfloat(cfg.get("SkyGfx", "vehChromeTexDetail", ""), 0.0f);
		c->vehChromeRoughness = readfloat(cfg.get("SkyGfx", "vehChromeRoughness", ""), 0.0f);
	}
```
`saveConfigTo`, after `cfg.set("SkyGfx", "vehEnvGlint", ...)` (line 3920):
```cpp
	static const char *vehStyleNames[] = { "auto", "ps2", "xbox", "vc", "sa_classic", "modern" };
	cfg.set("SkyGfx", "vehicleStyle", vehStyleNames[(c->vehicleStyle >= 0 && c->vehicleStyle <= 5) ? c->vehicleStyle : 0]);
	cfg.set("SkyGfx", "vehGlassOpacity", std::to_string(c->vehGlassOpacity));
	cfg.set("SkyGfx", "vehGlassFresnel", std::to_string(c->vehGlassFresnel));
	cfg.set("SkyGfx", "vehCabinLight", std::to_string(c->vehCabinLight));
	cfg.set("SkyGfx", "vehMatteThreshold", std::to_string(c->vehMatteThreshold));
	cfg.set("SkyGfx", "vehWheelClipAlpha", std::to_string(c->vehWheelClipAlpha));
	cfg.set("SkyGfx", "vehRimLight", std::to_string(c->vehRimLight));
	cfg.set("SkyGfx", "vehPaintClearcoat", std::to_string(c->vehPaintClearcoat));
	cfg.set("SkyGfx", "vehChromeTexDetail", std::to_string(c->vehChromeTexDetail));
	cfg.set("SkyGfx", "vehChromeRoughness", std::to_string(c->vehChromeRoughness));
```
(until then all ten fields are 0 = "inherit the preset", which is the documented default → the resolver works today without the parser.)

### 9.2 `src/core/menu_settings.cpp` / `menu_core.cpp` (menu lane)

Rows of §5 + the 10 keys in the `menu_core.cpp` known-key table and the vehicle category branch.

### 9.3 `src/core/presets_vanilla.cpp` (optional)

`ApplyVanillaBaseline`: `c->vehicleStyle = 1;` (explicit ps2) — not required: `vehiclePipe = CAR_PS2` → `auto` → ps2 already.

### 9.4 docs (docs-correlation lane)

`docs/reports/receipt-catalog.md`: add `[Veh]` row; `docs/ini_map.md`: add the 10 keys; `docs/Performance Tuning.md`: cost tier table §8.

## 10. Validation

| Check | Command | Result |
|---|---|---|
| `cl /Zs` `src/render/vehicle_system.cpp` | `%TEMP%\opencode\zs_veh_unify.bat` (VS2022 x86 `vcvars32`, same include set as `zs_atmos_unify.bat`) | **VEHSYSTEM_EXIT=0** (only pre-existing `C4005 _CRT_SECURE_NO_WARNINGS` in skygfx.h:2) |
| `cl /Zs` `src/render/vehiclePipe.cpp` | same | **VEHPIPE_EXIT=0** (no errors) |
| `--check-shaders` | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (2.54 s) incl. `VehiclePBR_Modern.hlsl [main]`, `[main_rubber]`, `[main_building]` |
| build / deploy / game run | **not performed** (lane rule: no build/taskkill; logs read-only) | runtime capture pending |

Coordination re-check (`git status --porcelain` before edits): `vehiclePipe.cpp` / `vehicle_glass.cpp` / `skygfx.h` carry the cabin-dark lane's uncommitted hunks — edited additively in distinct regions (SSAO block at end of Config untouched; appended after it). `main_config.cpp` (clouds lane hunks), `menu_settings.cpp`, `menu_core.cpp` → patch proposals only. `postfx_atmos.cpp`/`weather*` (atmosphere lane), `buildingPipe.cpp` (yellow-drab lane) not touched. `vehicle_system.h/.cpp` are new files (`premake5.lua:60 files { "src/render/*.*" }` globs them in automatically).

## 11. Files

New: `src/render/vehicle_system.h`, `src/render/vehicle_system.cpp`, this report.
Edited: `src/render/vehiclePipe.cpp` (20 substitution sites + 3 `[Veh]` receipt calls + include), `src/skygfx.h` (Config append: 10 fields + comment block), `shaders/ps/VehiclePBR_Modern.hlsl` (`main()`: metal albedo detail, metal roughness, metal F0, metal reflTint, metal kr floor, rimGain).

---

**Fix type:** refactor+feature (unified vehicle system + chrome metal) | **Duration:** ~1h05m | **Files:** `src/render/vehicle_system.h` (new), `src/render/vehicle_system.cpp` (new), `src/render/vehiclePipe.cpp`, `src/skygfx.h`, `shaders/ps/VehiclePBR_Modern.hlsl`, `docs/reports/vehicle-unification.md` (new) | **Validated:** `cl /Zs` 2/2 exit 0 (pre-existing warnings only); `--check-shaders` 113/0
