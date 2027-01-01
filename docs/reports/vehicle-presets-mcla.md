# Vehicle title presets — MCLA / GTA IV / GTA V / GTA VI + implementation scaffolding

Date: 2026-12-31 (UTC) · Lane: vehicle presets (extends `docs/reports/vehicle-unification.md` §4/§5/§9) · Status: code complete, `cl /Zs` **2/2 exit 0** (pre-existing `C4005` only), `--check-shaders` **all valid** (no HLSL touched), runtime capture pending.

User request (verbatim @308@):
> *"in veh presets create one for mcla as well as one fgor gta iv and gta v and gta vi for paiorty and our modern again inherits best of all those and then create scafforld to rpeoprly impleenmtn those form all the source doces oun our drive and githubs that ahve leads mainly the mcla intergration part plan we gave you other day and porperly finish of tha tvehicle system that way and roudn it out whtn kyou"*

## 0. TL;DR

1. **4 new preset rows** — `vehicleStyle` extended with `mcla`(6), `gtaiv`(7), `gtav`(8), `gta6`(9) in `vehicle_system.h:49-57`; each is one `kPresets[]` row (layer mask + slider defaults) in `vehicle_system.cpp:71,79,84,89`. Existing values `auto|ps2|xbox|vc|sa_classic|modern` untouched; `auto` still never resolves to a title row (its contract = "keep the active pipe's shipped look"), so **no existing INI changes look**.
2. **modern inherits the best of all four** — the `modern` row stays the identity superset (all gains 1.0 = every title trait available, dialable by the existing sliders + the title rows as documented deltas on top of it). Inheritance table §3.
3. **Scaffolding** — per-title structured scaffold in `vehicle_system.cpp:407-551` (sourced facts file:line → params wired today → compile-safe no-op TODO stubs), dispatched from `Veh_ResolveParams` (`:211-216`, skipped under `legacyFaithful`). MCLA section follows the structure of its primary spec `docs/plans/mcla-sa-definitive-edition-plan.md` (§4).
4. **Receipt** — `[Veh]` already prints the chosen preset + mask on change (`style=%s(%s) … layers=0x%X`, change-gate `q[0]=vp.style, q[1]=vp.layers` at `vehicle_system.cpp:360-361`) → a preset switch prints e.g. `style=mcla(modern) tier=4 layers=0xFF`.
5. **Deferred** (files dirty / other-lane owned): `main_config.cpp` read/save names for 6..9, `menu_settings.cpp` combo row, `skygfx.h` comment — exact old/new snippets §7 (same discipline as vehicle-unification §9).

## 1. Preset profiles (title × params × source)

Source of truth: `kPresets[]` `src/render/vehicle_system.cpp:33-92`. Layer bits: `base=1 env=2 spec=4 rim=8 IBL=16 sky=32 clearcoat=64 normalbuf=128`. Gains multiply the resolved reflection profile; `chromeRoughMult >1 = rougher chrome, <1 = glossier` (`vehiclePipe.cpp:4033-4034`: `glossiness = 1-(1-glossiness)*mult`).

| style | tier | layers | env | fresnel | spec | gloss | clearcoat | rim | glass op/fres | matte | wet | chrome detail/rough | Look intent → source |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| **mcla** (6) | modern | 0xFF | 1.35 | 1.25 | 1.40 | 1.10 | 1.30 | 1.10 | 1.05 / 1.20 | 224 | 1.00 | 1.00 / **0.80** | dense chrome, high-gloss clearcoat, aggressive spec, night-city reflections — `docs/plans/mcla-sa-definitive-edition-plan.md` (primary spec) + `mcla-drive-assets-inventory.md:52,61` + `rusty-mcla-scaffold-analysis.md:41` (night-road shader) |
| **gtaiv** (7) | sa | 0x67 | 0.75 | 0.70 | 0.65 | 0.80 | 0.30 | 0.30 | 0.95 / 0.50 | **216** | 0.30 | 0.50 / **1.30** | muted/desaturated, low gloss, soft spec, grimy realism — `E:\SDKs\GTAIV.EFLC.FusionShaders\win32_30_nv8\gta_vehicle_paint1..3|chrome|rubber|interior*` (decompiled IV asm); our frozen IV branch `vehiclePipe.cpp:1758-1825`; `docs/GTA IV Mode.md` |
| **gtav** (8) | modern | 0xFF | 1.05 | 1.00 | 1.10 | 1.00 | **0.75** | 0.90 | 1.00 / 1.00 | 224 | 0.80 | 1.00 / 1.00 | balanced modern PBR, moderate clearcoat, clean reflections — `E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\game\shader_source\Vehicles\` (57 files) via `docs/reports/rage-source-vehicles.md` [V-V] |
| **gta6** (9) | modern | 0xFF | 1.25 | 1.20 | 1.20 | 1.10 | 1.30 | 1.15 | 1.05 / 1.25 | 224 | 1.00 | 1.00 / 0.90 | **SPECULATIVE best-effort extrapolation**: warm/vibrant, strong clearcoat+env, filmic sheen — **no GTA VI source/look study exists in the tree** (`docs/plans/rockstar-parity-master-prompt.md:72`, gap P4-1); flavour from the GTA VI-bundle menu Style Spec v1 (`docs/plans/gta6-look-menu-rearrangement-plan.md`, UI-only) |
| modern (5, unchanged) | modern | config (0xFF) | 1.00 | 1.00 | 1.00 | 1.00 | 1.00 | 1.00 | 1.00 / 1.00 | 224 | 1.00 | 1.00 / 1.00 | identity superset (§3) |

Cost tiers are reused, not extended: `mcla/gtav/gta6` share the modern cost class (0xFF), `gtaiv` shares the sa cost class (0x67) — `[Veh]` prints `style=gtaiv(sa) tier=3 layers=0x67` (the tier token is the *cost* class, the style token is the *look*).

## 2. Resolution behavior (unchanged mechanics, wider range)

```
style  = config->vehicleStyle (1..9 explicit) : Veh_StyleForPipe(vehiclePipe) (0=auto)
row    = kPresets[style];  MODERN keeps layers = config->vehPBRLayers
sliders: >0 overrides preset (0 = inherit); then Veh_TitleScaffold(style, p)  [no-op today]
legacyFaithful -> out.legacy=true, sliders + scaffold both skipped (resolver inert as before)
```

- `Veh_StylePreset()` clamps `>= VEH_STYLE_COUNT` → modern (`vehicle_system.cpp:60-65`) — a future/unknown value never reads past the (now larger) table.
- **`auto` deliberately does NOT map `CAR_GTAIV → gtaiv`**: vehicle-unification §4 locked `auto` = "keep the shipped look of the active pipe" (the IV/NEO/MODERN pipes resolve `modern` today). The IV look is an **explicit** `vehicleStyle=gtaiv` choice; flipping `auto` would silently change every existing IV-preset INI. (Decision recorded; reversible as one switch case if the user wants it.)
- Preset switch receipt: change-gate `q[0]=vp.style, q[1]=vp.layers` (`vehicle_system.cpp:360-361`) → switching prints the new style name + mask; throttled 2 s / capped 96 lines as before. No `[Veh]` format change needed.

## 3. Inheritance table — how `modern` inherits the best of all four

`modern` = identity row (every gain 1.0) = the **superset**: each title row is a documented delta *away from* modern, so modern carries every trait and the sliders can dial any title's look back in. Title → modern field:

| Trait (from title) | Title row expression | Where it lives in `modern` | How to get it in modern |
|---|---|---|---|
| MCLA dense polished chrome | `chromeTexDetail 1.0`, `chromeRoughMult 0.80` | `chromeTexDetail = 1.0` (texel-driven metal, unification §6.3) — already shipped | `vehChromeRoughness=0.8` for the MCLA glossier chrome; texel detail on by default |
| MCLA night-city reflections / wet streets | `envGain 1.35`, `fresnel 1.25`, `wet 1.0` | `envGain 1.0` (config `vehEnvIntensity` is the master) + `wetGain 1.0` (config `vehWetEnv`) | `vehEnvIntensity` ↑ / `vehWetEnv=1`; TODO(mcla-1..2) adds the non-scalar night/wet port |
| MCLA aggressive spec + clearcoat sheen | `spec 1.40`, `clearcoat 1.30` | `specGain 1.0` (`envSpecularityMult`), `clearcoatGain 1.0` (`vehPaintClearcoat`) | `vehPaintClearcoat` ↑; `envSpecularityMult` ↑ |
| GTA IV muted/grimy restraint | env 0.75 / spec 0.65 / gloss 0.80 / matte 216 / rough 1.30 | all at 1.0 = the neutral base the IV row dials *down* from | `vehChromeRoughness=1.3`, `vehChromeTexDetail=0.5`, lower `envSpecularityMult`; IV-only layer trim via `vehPBRLayers=0x67` |
| GTA IV no-rim/no-IBL trim | layers 0x67 | modern `vehPBRLayers` master (`0xFF` default) | `vehPBRLayers = 0x67` gives the gtaiv mask without leaving modern |
| GTA V balanced clearcoat + clean env | `clearcoat 0.75`, `env 1.05`, `wet 0.80` | `clearcoatGain 1.0`, `envGain 1.0` — the balance point itself | defaults ≈ gtav already; `vehPaintClearcoat=0.75` for exact gtav |
| GTA V spec2-wide-lobe intent | (partly = our clearcoat) | clearcoat lobe in `VehiclePBR_Modern main()` | TODO(v-2) wide second lobe benefits modern + gtav together |
| GTA VI strong clearcoat + filmic glass | `clearcoat 1.30`, `glass 1.05/1.25` | `clearcoatGain 1.0`, `glassOpacity/Fresnel 1.0` | `vehPaintClearcoat=1.3`, `vehGlassFresnel=1.25` |

So: **modern = all layers + all capabilities at gain 1.0 (the union); each title preset = one documented projection of that union**; the 10 slider keys (unification §3) re-project modern toward any title without leaving it.

## 4. MCLA plan conformance (primary spec = `docs/plans/mcla-sa-definitive-edition-plan.md`)

The plan is race/world-centric; its **structure and constraints** govern this lane's MCLA section:

| Plan element | How this lane conforms |
|---|---|
| Evidence labels `[V]/[D]/[R]/[O]/[INF]/[OPEN]` (plan header) | Reused verbatim in the MCLA scaffold (`vehicle_system.cpp:434-463`) and §5 below |
| §4 clean-room / licence boundary (LARecomp GPL-3.0-only, CodeX no-LICENSE = facts only) | **No code copied**; GitHub repos cited as prose leads only (`github.com/mzzvxm/LARecomp`, `github.com/Foxyyy/CodeX.Games.MCLA`) |
| §7 BYO-copy / never-redistribute | ISO/xarchive facts cited from our own inventory report only (`mcla-drive-assets-inventory.md`); no assets read or extracted by this lane |
| §2 pillar 4 **zero mod branding in drawn UI** | Internal INI value `mcla` is fine (not drawn); the **menu combo LABEL must not say "Midnight Club/MCLA"** — proposed neutral label "Night Street" in §7 (menu-lane decision) |
| §1.1 remaster-rendering workstream feeds | This lane is exactly that: a remaster-tier vehicle look row feeding the unified resolver |
| §8.1/§10 TU + manifest discipline | Scaffold TODOs are numbered `mcla-1..3` so a future W/R lane can claim them; no new TUs, no INI keys, no menu rows owned here |
| Pillar 3 "nothing destabilises the render stack" | Only `vehicle_system.h/.cpp` edited; `vehiclePipe.cpp`, HLSL, `main_config`, `skygfx`, menu untouched → legacy/PS2 paths byte-identical by construction |

## 5. Per-title scaffold (a) sourced facts (b) wired today (c) TODOs — `vehicle_system.cpp:407-551`

### MCLA (`Veh_Scaffold_MCLA` `:461`, note `:542`)
- **(a) SOURCED:** primary spec `docs/plans/mcla-sa-definitive-edition-plan.md` (§4 licence, §7 asset ladder, §8 TUs); `docs/reports/mcla-drive-assets-inventory.md:52` (MCLA ISO `xarchive_cache.rpf` → `shaders/` 423 named entries) `:61` (`tune/vehicle/*`: `wheel_models.list`, `vinyl_shapes.list`, `OpponentVinylList.list`; `resources/vehicle/vp_*|va_*` 107+ dirs) `:44-47` (RPF3/RSC5 facts, BYO-local); `docs/reports/rusty-mcla-scaffold-analysis.md:41` (MCLA ships a dedicated **night road** shader — night-city look is a first-class MCLA surface; repo GPL-3.0-only = facts only); GitHub leads `mzzvxm/LARecomp` [R §1.1], `Foxyyy/CodeX.Games.MCLA` (no LICENSE → facts only).
- **(b) WIRED TODAY:** the `mcla` row of §1 (env/fresnel/spec/gloss/clearcoat/rim/glass/wet/chrome all above identity, layers 0xFF).
- **(c) TODOs:** `mcla-1` night-city reflection weighting (env capture/cadence in `envmap.cpp` — not a scalar); `mcla-2` wet-road clearcoat interplay beyond `c20.z`; `mcla-3` vinyl/livery-aware chrome coverage (`vinyl_shapes.list` → decal chrome suppression; `Veh_ChromeAllowed` already denies `VEH_MAT_DECAL`).

### GTA IV (`Veh_Scaffold_GTAIV` `:488`, note `:543`)
- **(a) SOURCED:** `E:\SDKs\GTAIV.EFLC.FusionShaders\win32_30_nv8\gta_vehicle_paint1..3`, `gta_vehicle_chrome`, `gta_vehicle_rubber`, `gta_vehicle_interior*` (decompiled IV PS/VS asm, 206 shader dirs); our frozen IV material branch `vehiclePipe.cpp:1758-1776` (`out = 2*diff*lit*matCol`) + `:1781-1825` (matCol halved); `docs/reports/vehicle-reflections-iv-fix.md` (`CAR_GTAIV` → EnvPBR, `vehiclePipe.cpp:4830,4839,4843`); `E:\SDKs\LibertyRecomp-main` (IV recomp — postfx reference only, `docs/plans/2026-09-10-libertyrecomp-postfx-port.md:6`).
- **(b) WIRED TODAY:** the `gtaiv` row of §1 (all gains below identity, layers 0x67, matte floor 216, chrome half-detail + rougher).
- **(c) TODOs:** `iv-1` handling-dirt material response (per-part spec kill; RAGE counterpart `vehicle_common.fxh:3276-3310`); `iv-2` blur-era env softness (gloss→env-mip link, `rage-source-vehicles.md` adoption #1).

### GTA V (`Veh_Scaffold_GTAV` `:513`, note `:544`)
- **(a) SOURCED:** `E:\dev(dave)\releases\GTASource\rage\GTAV Source\src\dev_ng\game\shader_source\Vehicles\` (57 files, `vehicle_paint1..9`); verified anchors in `docs/reports/rage-source-vehicles.md` [V-V]: `reflectivePower` default 0.45 (`vehicle_common.fxh:939-947`, spot-checked on disk this lane), spec defaults 0.15/180 (`vehicle_common.fxh:815-835`), second broad spec lobe exp=15 int=0.75 (`:3826-3869`) = RAGE "clearcoat", F0=0.03 (`common.fxh:2452`), dirt/wetness (`:3276-3310`).
- **(b) WIRED TODAY:** the `gtav` row of §1 (moderate clearcoat 0.75, env 1.05, wet 0.80, full chrome detail, layers 0xFF).
- **(c) TODOs:** `v-1` gloss-driven env mip blur (adoption #1), `v-2` wide second specular lobe (adoption #7), `v-3` dirt layer with specular kill (adoption #3) — all three benefit **modern + gtav** (they are shared RAGE adoptions, ranked in `rage-source-vehicles.md` §3).

### GTA VI (`Veh_Scaffold_GTA6` `:535`, note `:545`)
- **(a) SOURCED:** none — `[INF]` extrapolation. "No GTA VI source, screenshot study or look plan exists in the tree" (`docs/plans/rockstar-parity-master-prompt.md:72`, gap P4-1); nearest flavour source = GTA VI-bundle menu Style Spec v1 (`docs/plans/gta6-look-menu-rearrangement-plan.md`, warm/sunset palette, UI only).
- **(b) WIRED TODAY:** the `gta6` row of §1 (strong clearcoat/env/spec, glass sheen, layers 0xFF) — explicitly labelled best-effort in code comment (`vehicle_system.cpp:86-88`) and here.
- **(c) TODOs:** `vi-1` author the real VI vehicle look study (gap P4-1) then re-derive every gain; `vi-2` warm/vibrant grade tie-in (lives in the colour-filter/PostFX chain, not `VehParams`).

## 6. Legacy proof (this lane)

- Edited files: `src/render/vehicle_system.h`, `src/render/vehicle_system.cpp`, this report. **`vehiclePipe.cpp`, `VehiclePBR_Modern.hlsl`, `main_config.cpp`, `menu_*.cpp`, `skygfx.h`, `presets_vanilla.cpp` not touched** → PS2/Spec/Xbox/leeds/Mobile callbacks and all 20 substitution sites byte-identical.
- `AUTO`, `PS2`, `XBOX`, `VC`, `SA_CLASSIC`, `MODERN` rows byte-identical (only comment + 4 appended rows) → default/`auto` resolution unchanged.
- `Veh_ResolveParams`: only addition is `if(!out.legacy) Veh_TitleScaffold(...)` (`:211-216`) whose four bodies are `(void)p;` no-ops → zero behavior delta; guard also future-proofs `legacyFaithful` if stub bodies land.
- `Veh_StyleForPipe` untouched → `auto` mapping table (unification §4) unchanged.

## 7. Deferred patches (dirty files / other-lane owned — `git status --porcelain` guard run before edits)

`src/core/main_config.cpp`, `src/core/menu_settings.cpp`, `src/skygfx.h` all carry other lanes' uncommitted hunks → **not edited**. Exact patches for the owning lane:

**7.1 `main_config.cpp` `readIni`** (unification §9.1 block, extended for 6..9) — replace the name-parse + clamp lines:
```cpp
		if(!vs.empty()){
			if(vs=="ps2"||vs=="PS2") sv = 1;
			else if(vs=="xbox"||vs=="Xbox") sv = 2;
			else if(vs=="vc"||vs=="VC"||vs=="vcs") sv = 3;
			else if(vs=="sa_classic"||vs=="sa"||vs=="SA") sv = 4;
			else if(vs=="modern"||vs=="Modern") sv = 5;
			else if(vs=="mcla"||vs=="MCLA") sv = 6;
			else if(vs=="gtaiv"||vs=="iv"||vs=="IV") sv = 7;
			else if(vs=="gtav"||vs=="gta5"||vs=="GTA5") sv = 8;
			else if(vs=="gta6"||vs=="gta_vi") sv = 9;
			else if(vs=="auto"||vs=="Auto") sv = 0;
		}
		c->vehicleStyle     = clampInt(sv, 0, 9);
```
(old: `clampInt(sv, 0, 5)` + the 6-name chain; new adds 4 names + `0, 9`.)

**7.2 `main_config.cpp` `saveConfigTo`** — replace:
```cpp
	static const char *vehStyleNames[] = { "auto", "ps2", "xbox", "vc", "sa_classic", "modern",
	                                       "mcla", "gtaiv", "gtav", "gta6" };
	cfg.set("SkyGfx", "vehicleStyle", vehStyleNames[(c->vehicleStyle >= 0 && c->vehicleStyle <= 9) ? c->vehicleStyle : 0]);
```
(old: 6 names + `<= 5`.)

**7.3 `menu_settings.cpp` vehicle section** (after the chrome rows ~line 1975) — row spec:
| Row label | key | widget | range/step |
|---|---|---|---|
| Vehicle style | `vehicleStyle` | combo: Auto, PS2, Xbox, Vice City, SA Classic, Modern, **Night Street**, GTA IV, GTA V, GTA VI | 0..9 |

> Label note: the MCLA plan §2 pillar 4 bans "MCLA / Midnight Club" in **drawn copy** → "Night Street" is a neutral proposal (menu lane may rename; INI value stays `mcla`). Known-key table + vehicle category classifier: same treatment as the 10 slider keys (unification §9.2).

**7.4 `src/skygfx.h:1143-1145`** comment update (INI-lane owned):
```cpp
	// vehicleStyle: 0=auto (follow vehiclePipe: PS2->ps2, PC/SPEC/ENV->
	// sa_classic, XBOX/MOBILE->xbox, VCS->vc, GTAIV/NEO/MODERN->modern),
	// 1=ps2, 2=xbox, 3=vc, 4=sa_classic, 5=modern, 6=mcla, 7=gtaiv,
	// 8=gtav, 9=gta6 (title looks, docs/reports/vehicle-presets-mcla.md).
	int   vehicleStyle;
```
(old: `// 1=ps2, 2=xbox, 3=vc, 4=sa_classic, 5=modern. INI key `vehicleStyle`.`)

## 8. Validation

| Check | Command | Result |
|---|---|---|
| `git status --porcelain` (ownership guard) | before edits | `skygfx.h`/`main_config.cpp`/`menu_settings.cpp`/`vehiclePipe.cpp` dirty (other lanes) → those untouched; `vehicle_system.h/.cpp` untracked = this system's files (free) |
| `cl /Zs src/render/vehicle_system.cpp` | `%TEMP%\opencode\zs_veh_presets.bat` (VS2022 x86 vcvars32, unification include set) | **VEHSYSTEM_EXIT=0** (0 errors; only pre-existing `C4005` `skygfx.h:2`) |
| `cl /Zs src/render/vehiclePipe.cpp` (header consumer) | same bat | **VEHPIPE_EXIT=0** (0 errors, pre-existing warning only) |
| `python tools/fast_build.py --check-shaders` | — | **All shaders valid** (no HLSL edited this lane) |
| build / deploy / game run | not performed (lane rule: no build/taskkill) | runtime capture pending |

## 9. Files

New: `docs/reports/vehicle-presets-mcla.md` (this file).
Edited: `src/render/vehicle_system.h` (enum 6..9 + scaffold decls), `src/render/vehicle_system.cpp` (4 preset rows, resolver scaffold dispatch, §6 scaffold block).
Untouched: `vehiclePipe.cpp`, `VehiclePBR_Modern.hlsl`, `skygfx.h`, `main_config.cpp`, `menu_*.cpp`, `presets_vanilla.cpp`, `vehicle-unification.md`.

---

**Fix type:** vehicle presets (MCLA/IV/V/VI) + scaffolding | **Duration:** ~0h50m | **Files:** `src/render/vehicle_system.h`, `src/render/vehicle_system.cpp`, `docs/reports/vehicle-presets-mcla.md` (new) | **Validated:** `cl /Zs` 2/2 exit 0 (pre-existing warnings only); `--check-shaders` all valid
