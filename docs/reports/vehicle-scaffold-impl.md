# Vehicle title scaffold implementation (MCLA / GTA IV / GTA V / GTA VI)

Date: 2026-12-31 (UTC) · Lane: vehicle scaffold fill-in (extends `docs/reports/vehicle-presets-mcla.md` §4/§6, `vehicle-unification.md` §4) · Status: code complete, `cl /Zs` **2/2 exit 0** (pre-existing `skygfx.h` C4005 only), `python tools/fast_build.py --check-shaders` **113 passed / 0 failed** (no HLSL touched). Runtime capture not performed.

Scope / ownership (honoured): edited ONLY `src/render/vehicle_system.cpp`, `src/render/vehicle_system.h`, this report. No other src files, no shaders, no build/deploy, no `E:\games`, no git commit. `main_config.cpp` / `menu_settings.cpp` / `skygfx.h` / `vehiclePipe.cpp` left untouched (dirty/owned by other lanes).

## 1. What changed

- Replaced the compile-safe no-op `Veh_Scaffold_*` bodies with fact-backed, slider-respecting refinements that are expressible through existing `VehParams` fields (the EnvPBR/VS contract vehiclePipe already consumes).
- Added `VehParams::scaffoldFlags` (bitmask) so `[Veh]` can prove which scaffold ran; `[Veh]` receipt now emits `sc=0x%X` and includes it in the change-gate (format preserved, field appended).
- Updated `vehicle_system.h` scaffold docs to match the filled-in contract.
- Dispatcher/gate unchanged: `Veh_TitleScaffold()` runs only for `mcla/gtaiv/gtav/gta6` and only when `!out.legacy` (`Veh_ResolveParams`, after preset row + user sliders). `auto/legacyFaithful/ps2/xbox/vc/sa_classic/modern` => no scaffold body executes.

## 2. Implemented per title (fact → mechanism → VehParams field)

| Title | Sourced fact (file:line) | Mechanism (code) | VehParams field(s) | User-slider guard |
|---|---|---|---|---|
| **MCLA** | `docs/plans/mcla-sa-definitive-edition-plan.md` (primary spec: dense chrome / night-city / wet streets; clean-room §4, BYO assets §7). `docs/reports/mcla-drive-assets-inventory.md:52,61` (ISO `xarchive_cache.rpf` shaders dir 423 entries incl. night-road context; `tune/vehicle/*`). `docs/reports/rusty-mcla-scaffold-analysis.md:41` (dedicated **night road** shader = night-city look is first-class MCLA surface; GPL-3.0-only, facts only). | Enforce polished-chrome floor: keep texel-driven metal detail high and roughness tight. Scalar night-reflection proxy (no envmap): raise env/spec/gloss response. Strengthen glass night reflection. Keep wet response full for wet streets. | `chromeTexDetail` >= 0.90 (VEH_SCF_MCLA_CHROME); `chromeRoughMult` <= 0.85 (CHROME); `envGain` >= 1.40 (ENV); `specGain` >= 1.35 (ENV); `glossGain` >= 1.10 (ENV); `glassFresnel` >= 1.25 (GLASS); `wetGain` >= 1.0 (WET) | `vehChromeTexDetail!=0` (explicit, incl. <0 flat-mirror) respected; `vehChromeRoughness>0` respected; `vehGlassFresnel>0` respected. env/spec/gloss/wet gains have no direct per-gain slider (existing `vehEnvIntensity`/`envSpecularityMult`/`vehWetEnv` still apply downstream in vehiclePipe). |
| **GTA IV** | `E:\SDKs\GTAIV.EFLC.FusionShaders\win32_30_nv8\gta_vehicle_paint1..3, gta_vehicle_chrome, gta_vehicle_rubber, gta_vehicle_interior*` (IV material vocabulary). `vehiclePipe.cpp:1758-1776,1781-1825` frozen IV branch (`out=2*diff*lit*matCol`, matCol halved) (cited; not edited). `docs/reports/vehicle-reflections-iv-fix.md`. `docs/plans/2026-09-10-libertyrecomp-postfx-port.md:6` (LibertyRecomp postfx ref only). | Grimy/utilitarian chrome: lower texel detail, raise roughness floor. Muted reflection/spec: cap env/fresnel/spec/gloss. Restrained clearcoat/rim (layers already 0x67, no rim/IBL/normalbuf). Duller matte/trim floor. Restrained glass fresnel + wet response. | `chromeTexDetail` <= 0.40 (IV_GRIME); `chromeRoughMult` >= 1.35 (IV_GRIME); `envGain` <= 0.70 (IV_MUTED); `fresnelGain` <= 0.65 (IV_MUTED); `specGain` <= 0.60 (IV_MUTED); `glossGain` <= 0.75 (IV_MUTED); `clearcoatGain` <= 0.28 (IV_COAT); `rimGain` <= 0.25 (IV_COAT); `matteThreshold` <= 216 (IV_TRIM); `glassFresnel` <= 0.45 (IV_GRIME); `wetGain` <= 0.25 (IV_WET) | `vehChromeTexDetail!=0`, `vehChromeRoughness>0`, `vehPaintClearcoat>0`, `vehRimLight>0`, `vehMatteThreshold>0`, `vehGlassFresnel>0` respected. Gains without direct sliders are scaffold-owned for the gtaiv style (user can still scale via existing `envSpecularityMult`/`vehEnvIntensity`/`vehWetEnv` in vehiclePipe). |
| **GTA V** | `E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\game\shader_source\Vehicles\` (57 files). Verified [V-V] anchors (`docs/reports/rage-source-vehicles.md`): `reflectivePower` default 0.45 (`vehicle_common.fxh:939-947`, moderate env), spec defaults `specularIntensityMult 0.15 / falloff 180` (`vehicle_common.fxh:815-835`), second broad spec lobe `spec2Factor 15.0 / spec2Intensity 0.75` (`:3826-3869`) = RAGE clearcoat, `F0=0.03` (`common.fxh:2452`), dirt/wetness layer (`:3276-3310`). | Balanced/moderate band only (RAGE-anchored): cap env/fresnel/spec/gloss to moderate. Anchor clearcoat to spec2 intensity 0.75 when no user override. Keep rim moderate. Keep wet response moderate (dirt/wetness exists but only scalar here). Keep chrome clean/detail-on when no user override. | `envGain` <= 1.10 (V_BALANCED); `fresnelGain` <= 1.00 (V_BALANCED); `specGain` <= 1.10 (V_BALANCED); `glossGain` <= 1.05 (V_BALANCED); `clearcoatGain` anchored to 0.75 if outside [0.65,0.85] (V_CLEARCOAT); `rimGain` <= 0.90 (V_CLEARCOAT); `wetGain` clamped to 0.80 if outside [0.60,0.85] (V_WET); `chromeTexDetail` >= 0.90 (V_BALANCED); `chromeRoughMult` <= 1.10 (V_BALANCED) | `vehPaintClearcoat>0`, `vehRimLight>0`, `vehChromeTexDetail!=0`, `vehChromeRoughness>0` respected. Only RAGE-anchored/balanced adjustments applied. |
| **GTA VI** | NONE - [INF] extrapolation only. `docs/plans/rockstar-parity-master-prompt.md:72` (gap P4-1: "Honest boundary" / no GTA VI source/look study). Flavour reference only (UI palette): `docs/plans/gta6-look-menu-rearrangement-plan.md`. | **Intentional no-op stub (kept).** No parameter mutation; preset row carries the best-effort extrapolation. Scaffold remains the documented hook for a future evidence-backed pass. | (none) | n/a |

## 3. Receipt / observability

- `[Veh]` format preserved; appended `sc=0x%X` (scaffoldFlags). Change-gate extended to include `scaffoldFlags` (13th quantized field) so a scaffold-driven change emits a receipt.
- Example (mcla, scaffold active): `[Veh] style=mcla(modern) tier=4 layers=0xFF ... envGain=1.40 ... chrome=(detail=1.00 rough=0.80) legacy=0 sc=0xF n=.../96` (`0xF = MCLA_CHROME|ENV|GLASS|WET`).
- Legacy tokens unchanged (`[VehRefl]`, `[VehGlassRoute]`, `[VehInterior]`, `[VehPaint]`, `[CopPaint]`, `[VehGlass2]`, `[CopTrim]`, `[VehBlack]`).

## 4. Legacy / default identity

- `Veh_TitleScaffold` dispatches only for `mcla/gtaiv/gtav/gta6`; `auto/ps2/xbox/vc/sa_classic/modern` fall through to `default: break` (no body). 
- `Veh_ResolveParams` gates the call on `!out.legacy` (`vehLegacyFaithful()`), so legacyFaithful stays exact.
- `modern` row and `Veh_StyleForPipe` mapping untouched; `auto` still resolves per existing pipe (never to title rows) => existing INIs keep look.
- No vehiclePipe/HLSL/config/menu/skygfx.h edits => PS2/Spec/Xbox/leeds/Mobile callbacks and EnvPBR constant sites byte-identical.

## 5. Not implementable inside vehicle_system.* alone (deferred) — §9 snippets

These are required for full title parity but need files outside this lane's write scope. No hacks applied.

### §9.1 MCLA night-city reflection weighting (needs `src/render/envmap.cpp`, maybe vehiclePipe)

Fact: `rusty-mcla-scaffold-analysis.md:41` MCLA has a dedicated night road shader; plan demands night-city reflections (`mcla-sa-definitive-edition-plan.md`).

Required (conceptual) addition: a night/reflection-weight input in the env capture path (not a VehParams scalar). Option A (envmap.cpp only, no VehParams change): weight env capture mip/brightness by time-of-day night factor when active style is MCLA. Option B (needs vehiclePipe + VehParams): add an explicit night-reflection scalar:

```cpp
// vehicle_system.h (VehParams) - NEW field (needs vehiclePipe consumer)
float nightEnvGain;   // multiplier for env reflection at night (1.0 = identity)

// vehicle_system.cpp (Veh_Scaffold_MCLA) - set when !legacy
if(p.nightEnvGain < 1.20f){ p.nightEnvGain = 1.20f; f |= VEH_SCF_MCLA_ENV; }

// vehiclePipe.cpp EnvPBR (near envEff calc ~:4196) - CONSUMER CHANGE (other lane)
float nightK = 1.0f; // derive from timecycle/night factor
float envEff = refl.EnvIntensity() * vp.envGain * lerp(1.0f, vp.nightEnvGain, nightK);
```

### §9.2 MCLA wet-road clearcoat interplay (needs `shaders/ps/VehiclePBR_Modern.hlsl`)

Fact: MCLA wet streets widen spec lobe / stronger clearcoat-on-wet. Today `wetGain` only scales `c20.z` (vehiclePipe.cpp:4386) and shader uses wetRoadsVeh for darken+gloss only.

Required shader-side snippet (conceptual):

```hlsl
// VehiclePBR_Modern.hlsl main(), near wetRoadsVeh block
float wetRoadsVeh = saturate(iblAmbient.z);
if(wetRoadsVeh > 0.01){
    baseColor *= lerp(1.0, 0.85, wetRoadsVeh);
    glossiness  = lerp(glossiness, 0.95, wetRoadsVeh); // was 0.9; stronger wet clearcoat
    // optional: widen clearcoat response on wet
    // clearcoatBoost = lerp(1.0, 1.25, wetRoadsVeh);
}
```

### §9.3 MCLA vinyl/livery-aware chrome coverage (needs `src/render/vehiclePipe.cpp` / `Veh_ChromeAllowed`)

Fact: MCLA `tune/vehicle/vinyl_shapes.list` / `OpponentVinylList.list` (inventory :61) implies livery regions that must not turn chrome-mirror. Current code already denies `VEH_MAT_DECAL` in classification, but frame-name chrome promotion can still be over-broad for mod-livery parts.

Required (other lane) gate tightening in vehiclePipe.cpp around frame-chrome promotion:

```cpp
// vehiclePipe.cpp (frame-chrome promotion site) - CONSUMER CHANGE
const bool frameNameChrome = VehShaders_FrameNameIsChrome(atomic);
const bool liveryTex = texName && (strstri(texName, "livery") || strstri(texName, "vinyl") || strstri(texName, "decal"));
const bool frameChrome = frameNameChrome && !liveryTex &&
    Veh_ChromeAllowed(surfType, texName, bodyPaintMarker, cabinMesh,
                      unpaintedBodyTrim,
                      (flags & rpGEOMETRYMODULATEMATERIALCOLOR) != 0);
```

### §9.4 GTA IV frame-chrome suppression for grime (needs `vehiclePipe.cpp` / `Veh_ChromeAllowed`)

Fact: IV grime/utilitarian look (FusionShaders chrome vocabulary; frozen IV branch darker). Frame-name chrome promotion can still force mirror on grimey trim.

Required (other lane) style-aware gate:

```cpp
// vehiclePipe.cpp, after frameChrome computed
if(frameChrome && vp.style == VEH_STYLE_GTAIV){
    // IV grime: suppress frame-name chrome promotion unless texture name is explicitly chrome.
    if(!Veh_ChromeName(texName)) frameChrome = false;
}
```

Note: this requires `vp` to be in scope (it is) but is a vehiclePipe behavior change; left for owning lane.

### §9.5 GTA V gloss->env mip blur / wide 2nd spec lobe / dirt layer (needs HLSL + envmap)

Fact-backed RAGE anchors: `rage-source-vehicles.md` adoptions #1/#3/#7, `vehicle_common.fxh:3826-3869` (spec2 lobe), `:3276-3310` (dirt/wetness), `common.fxh:2516-2550` (mip by spec exponent).

Required (other lanes):
- envmap mip chain + `tex2Dlod` in VehiclePBR_Modern.hlsl (adoption #1).
- second broad lobe in VehiclePBR_Modern.hlsl (`exp~15,int~0.75`, RAGE spec2) (adoption #7).
- dirt overlay/sampler + dirtLevel register in vehiclePipe + HLSL (adoption #3).

No VehParams change strictly required for #1/#7 beyond existing gloss/clearcoat gains.

### §9.6 GTA VI look study (needs source material)

Fact: none in-tree (P4-1). Do not derive numeric gains from speculation. Required: real VI vehicle look study, then re-derive preset + scaffold.

## 6. Validation

| Check | Command | Result |
|---|---|---|
| `cl /Zs` vehicle_system.cpp | `%TEMP%\opencode\zs_veh_scaffold2.bat` (VS2022 Enterprise x86 vcvars32, project include set) | **VEHSYSTEM_CPP_EXIT=0** (1 warning: pre-existing `skygfx.h(2)` C4005) |
| `cl /Zs` vehicle_system.h (as TU) | same bat (`_veh_h_tu.cpp` includes header) | **VEHSYSTEM_H_EXIT=0** (pre-existing C4005 only) |
| Shader check | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** (`All shaders valid`) |

## 7. Files

- `src/render/vehicle_system.cpp` — filled scaffold bodies, scaffold flags, receipt `sc=` field.
- `src/render/vehicle_system.h` — `VehParams.scaffoldFlags`, scaffold contract docs.
- `docs/reports/vehicle-scaffold-impl.md` — this report.

Fix type: vehicle scaffold implementation | Duration: ~1.5h | Files: src/render/vehicle_system.cpp, src/render/vehicle_system.h, docs/reports/vehicle-scaffold-impl.md