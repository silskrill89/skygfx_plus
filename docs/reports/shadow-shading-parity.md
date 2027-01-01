# Shadow + shading vanilla parity — delta table, pinned defaults, receipts

Lane: **shadows + shading VANILLA PARITY**. Project `C:\Dev\shaisse_hub\skygfx_plus`
(GTA SA v1.0 US ASI, RW 3.6, D3D9, SM3.0). Date 2026-12-31.

**Write scope used:** `src/render/buildingPipe.cpp`, `src/render/sunShadow.cpp`,
`src/render/shadow_system.h` (new field + decl), `src/render/shadow_system.cpp`,
`src/render/shadows.cpp` (one receipt call), this report.
**Not touched:** `main_config.cpp` (dirty + forbidden), `menu_*.cpp`, `weather*.cpp/h`
(dirty), `pipeline_ambient.cpp` / `pipeline_lights.cpp` / `main_lights.cpp` (dirty),
`postfx_colourfilter_modern.cpp` / tonemap (chroma lane), `postfx_atmos` / `HeightFog`
(fog lane), foliage/tree shaders, `presets_vanilla.cpp`, `vehicle_system.*`,
`shadowContract.cpp` (respected as-is), any HLSL, any INI, no build/deploy/taskkill.

Evidence tags: **[V]** verified in source · **[N]** numeric proof from on-disk data ·
**[INF]** inference · **[OPEN]** needs a runtime probe.

Vanilla reference source used: `E:\dev(dave)\releases\GTASource\gta-reversed-master\source\`
(`game_sa/Shadows.cpp`, `game_sa/StencilShadows.cpp`, `game_sa/TimeCycle.cpp`,
`game_sa/Renderer.cpp`, `game_sa/Entity/Entity.cpp`, `app/app_light.cpp`,
`game_sa/Collision/ColourSet.cpp`).
> The brief named `gtasa_src-main`; that tree is a 43-file partial RE dump with **no**
> `Shadows.cpp` / `Renderer.cpp` / `TimeCycle.cpp` (verified by `find`,43 entries). The
> full SA reverse tree one directory up (`gta-reversed-master`) is the canonical source
> and is what `docs/reports/light-fmult-pin.md` already cites — used throughout below.

---

## 1. Default profile under test

Read from the live INI `E:\games\gtasa_skygfx_plus\skygfx.ini` (read-only) + code defaults:

| Key | Value | Line | Source |
|---|---|---|---|
| `shadowMode` | **2 (Contract)** | ini:58 | `main_config.cpp:2897` `readint2(...,1)` |
| `shadowDarkness` | 50 | ini:55 | `main_config.cpp:2917` default 50 |
| `shadowBiasModel` | 0 | ini:52 | `main_config.cpp:2934` default 0 |
| `shadowBiasLift` / `Slope` | 1.0 / 1.0 | ini:51/53 | `main_config.cpp:2936/2939` |
| `sunShadowEnable` | 0 | ini:288 | `main_config.cpp:2674` default 0 |
| `shadowContractEnable` | 0 (key purged → baked OFF) | ini:253 | `main_config.cpp:2672` |
| `fixShadows` | 0 | ini:145 | `main_config.cpp:1865` default 0 |
| `fixShadowDecalBias` / `NearPlane` | -1 / -1 (follow `fixShadows`) | ini:143/144 | `main_config.cpp:1871/1875` baked |
| `shadowStencilVolumes` | 1 | ini:61 | `main_config.cpp:2919` default 1 |
| `shadowPed` / `shadowVehicle` | 1 / 1 | ini:59/62 | defaults -1 → INI explicit |
| **`shadowStyle`** | **not parsed → 0 (auto)** | — | no `main_config.cpp` hit (deferred §7.1) |
| `ambientFloor` | **0.092** | ini:32,72 | read default **0.10** `main_config.cpp:2565` |
| `pbrAmbientFloor` | **0.135** | ini:218 | read default **0.0** `main_config.cpp:2294` |
| `ambientClampEnable` | 1 | ini:31,71 | read default 0 `main_config.cpp:2567` |
| `ambientNightClamp` | 1 | ini:74 | read default 1 `main_config.cpp:2300` |
| `ambientMult` | 1.0 / 0.965 | ini:33/73 | **no consumer in this tree** (`skygfx.h:825` backported stub) |
| `tonemapAutoExposure` | 0 | ini:299 | kills R1-A (§4.5) |

---

## 2. SHADOW parity — vanilla vs ours (file:line)

| # | Property | Vanilla (gta-reversed) | Ours | Verdict |
|---|---|---|---|---|
| **S1** | **Composite / stencil shadow alpha** | `CRGBA{0,0,0,(uint8)(50u * m_nShadowStrength / 256)}` `game_sa/StencilShadows.cpp:191`; exe `0x711642-0x71165B` `movzx edx,[esp+3]` (seed `0x32` at `0x71162B`) `imul ecx,ds:[0xB7C4E8]` `sar ecx,8` | `Shadows_AlphaForDraw` = `(crgba * *(u32*)0xB7C4E8) >> 8` `shadows.cpp:671-687`; contract path reads the **already-scaled** byte and only ever LOWERS it: `shadowContract.cpp:1194-1212` (`if(applied < pushedAlpha)`) | **MATCH [V]+[N]** |
| **S1b** | …is the contract darkness clamp engaged at default? | — | clamp floor = `1 - shadowDarkness/100` → max byte `(50*255)/100 = 127` (`shadows.cpp:573,629`) | **NEVER [N]**: `awk` over shipped `data/timecyc.dat` → `Shdw` column spans **50..236**, so exe alpha = `(50*s)>>8` spans **9..46** ≪ 127 → `applied == pushedAlpha` on every frame → byte-identical |
| **S2** | **Decal z-offset / bias** | `posn.z + 0.06f` per vertex, `game_sa/Shadows.cpp:607`; exe `fadd dword ptr [0x859934]` (13 sites) | `g_shadowZOffset = 0.06f` `shadows.cpp:1308`; the 13-site patch is only installed when `biasModelOn \|\| shadowDecalMode != 0` (`shadows.cpp:1387`), and `fixShadows=0` + `shadowBiasModel=0` make that **false** → operand never redirected | **MATCH (byte-identical) [V]** |
| **S3** | Slope bias (`shadowBiasModel=1`) | none — fixed `0.06` | `lift = 0.06 * slope * prec * biasLift`, `slope∈[0.5,4]`, `prec = 1` (D24) or **256** (D16) `shadows.cpp:1230,1194-1216` | **DELTA, default OFF** (ini:52=0). Modern style rows force it ON → `shadow_system.cpp` style≥2 → `shadows.cpp:818` `config->shadowBiasModel = 1`. **[OPEN] D16 hazard**: on a D16 depth buffer lift = `0.06×slope×256` ≈ 1.5–15 m (§6 risk) |
| **S4** | Blend / filter / z-test | `SRCALPHA / INVSRCALPHA`, `rwFILTERLINEAR`, `ZWRITE off, ZTEST on`, `ALPHATESTREF 0` `game_sa/Shadows.cpp:564-566,229-230` | game code untouched (no hook on `RenderStaticShadows` / `RenderStoredShadows`) | **MATCH [V]** |
| **S5** | **Time-of-day shadow darkness** | `m_nShadowStrength` in the alpha (S1) **and** `AffectColourWithLighting` DN multiplier `min(0.4+0.6(1-DN), 0.3+0.7·lerp(dniDay/30,dniNight/30,DN))` `game_sa/Shadows.cpp:322-346`; fog `a = intensity*(1-Foggyness*0.5)` `:607` | decal path mirrors S1 exactly. **Sun-map composite was a FIXED constant** `kCompositeStrength = 0.85f` with no `m_nShadowStrength`/DN term, and quality tier 2 raised it to **0.95** (12 % darker) | **DELTA when `sunShadowEnable=1`** (ini:288=0 → default-off) → **FIXED, §3.2** |
| **S6** | Soft edge | shadow texture + `rwFILTERLINEAR` (`:565`) | 4-tap hash-rotated Poisson, radius 1.5 texels (`sunShadow.cpp:72`), tier 2 → 2.5 texels | **modern add-on, default off**; softness (not darkness) is now the only thing a style row may change |
| **S7** | Receiver range / fade | `CalculateShadowStrength(currDist, maxDist, strength)` — full strength to `maxDist/2`, linear fade to 0 (`game_sa/Shadows.cpp:348-357`) | V-model `Shadows_DecalDistanceFade` over `[0.5·range, range]` (`shadows.cpp:590-603`) — same shape, but driven by `shadowDistance` not the game's `maxDist` | **equivalent shape**; consumed only by the contract composite with `distance=0` → fade = 1 → **inert** (`shadowContract.cpp:1200`) |
| **S8** | Ped / vehicle / building coverage | `CShadows` static (`:557`), stored (`:757`), pole (`:1195`), player/vehicle (`:541`), stencil volumes (`StencilShadows.cpp`) | engine path untouched; `useStencilVolume = 1` in **every** style row (`shadow_system.cpp:153`); sun-map casters = buildings + vehicles only, peds open (D6) | **MATCH at default** (map off) |
| **S9** | **The new fold at defaults** | — | `shadowStyle` is never read by `main_config.cpp` (grep = 0 hits; parse is the deferred §7.1 snippet) → `Config` zero-init → `ShadowSys_Resolve` gives `explicitStyle = 0` → the fold guard `st.explicitStyle && !st.legacy && st.style >= SHADOW_STYLE_MODERN` (`shadows.cpp:814`) is **false**, and the legacy branch needs `shadowStyle == 1` (`:822`) → **no write to `config->shadowMode` / `sunShadowEnable` / `shadowBiasModel`** | **VERIFIED INERT [V]** — `shadowMode` stays the INI value (2), nothing mutates to 3, the INI save cannot drift |

**Net: the default shadow path is vanilla-equivalent.** S1/S1b/S2/S4/S8 are proven
matching; S3/S5/S6 are modern add-ons that are default-off (and S5's style-row darkness
change is now pinned, §3.2).

---

## 3. SHADING parity — vanilla vs ours (file:line)

### 3.1 Ambient / direct balance (the `CalcColourForPoint` chain)

| # | Property | Vanilla | Ours | Verdict |
|---|---|---|---|---|
| **H1** | **`pDirect` colour, map objects** | `CEntity::SetupLighting` → `fLight = GenerateLightsAffectingObject(...) * 0.5` → `SetLightColoursForPedsCarsAndObjects(fLight)` → `DirectionalLightColour = fMult * DirectionalLightColourForFrame` (`Entity/Entity.cpp:678-688`, `app/app_light.cpp:343-347`) | gameplay pin `pDirect := 0.5 × DirectionalLightColourForFrame` (`main_lights.cpp:942-980`, `weather_dir.cpp:62-66`) | **MATCH [V]** — reproduces the `0.498` modal class (`light-fmult-pin.md §1`) |
| **H2** | **`DirectionalLightColourForFrame` itself** | **grayscale** `m_fIllumination × 0.99609375 × LightsMult` (`app/app_light.cpp:151`), `m_fIllumination = m_nDirectionalMult[time][weather]/100` (`Collision/ColourSet.cpp:78`) | default `WX_SUNLIGHT_SOURCE = WX_SUNLIGHT_SOURCE_DIR_COLUMN` (`weather_internal.h:58`) → timecyc **Dir RGB column /255**, interpolated (`weather_dir.cpp:127-144`), **no `LightsMult`** | **PARTIAL DELTA [V]+[N]** — the vanilla path exists and is implemented (`Weather_ApplyRockstarSunScalar`, `weather_sun.cpp:97-133`) but is not the default. On the shipped `timecyc.dat` the Dir column is `255 255 255` for **all 184 rows** and `Illumination` is `1.00` for 180/184, so the *colour cast* is ~0; the real residual is **`LightsMult`** (vanilla ∈ [0.6,1.0], `Coronas.cpp:158`, `RegisteredCorona.cpp:37`) → our direct is up to **1.67× vanilla** while our *ambient* does multiply by it (`pipeline_ambient.cpp:1046`) → direct/ambient ratio skewed high when LightsMult dips. Plus 4 rows with `Illumination = 0.00` where vanilla has no sun and we do. **DEFERRED §5.1** (all `weather_*` dirty) |
| **H3** | **Building/world ambient** | `SetAmbientColours()` → `AmbientLightColourForFrame = GetAmbient* × LightsMult` (`app_light.cpp:128-147`); roads render **ambient only** (`Renderer.cpp:326-327` `DeActivateDirectional()` + `SetAmbientColours()`) | `GetTimecycleAmbient()` = `tc × LightsMult × 0.85` (`pipeline_ambient.cpp:1053-1055`) → ZeroGuard → NightCeiling → BaseFloor → **VanillaGuard raise-only** (`:1112`) → `GetTimecycleAmbientPBR` stage 5 → A2 (`:1163-1173`) | **≈MATCH in steady state [V]**: `0.85` has no Rockstar counterpart but stage 4b re-raises to `GameAmbientThisFrame()` (`:300-303`), which is the frame-frozen max of game-owned `pAmbient` = exactly `AmbientLightColourForFrame` → final = vanilla. Slew (`kAmbSlewTauSec = 0.35 s`, `:438`) only lags transitions. **Zero change (already matching)** |
| **H3b** | …object class | `SetLightColoursForPedsCarsAndObjects(0.5)` also rewrites **`pAmbient = 0.5 × AmbientLightColourForFrame_PedsCarsAndObjects + m_BrightnessAddedToAmbient*`** (`app_light.cpp:348-354`) — and `CEntity::SetupLighting` early-returns for anything without `m_bLightObject` (`Entity/Entity.cpp:679`), which is set only on `CObject`/cutscene/hand objects (`Object.cpp:112,818`, `CutsceneObject.cpp:30`) — **not** on `CBuilding` | one world-ambient value for every building-pipe mesh (`buildingPipe.cpp:574`) | **INF delta, not fixed**: vanilla has a *second* ambient class (`0.5 × Ambient_Obj`, and `Amb_Obj` in the shipped data is 5–20× `Amb`, e.g. `Amb=22 / Amb_Obj=220` at EXTRASUNNY_LA midnight) for lit map objects. Routing that class needs an owner decision (which draws are `CObject` vs `CBuilding`) → §5.2 |
| **H4** | **Day-cap ambient / direct ratios (fix B)** | none — RW keeps `surfaceProps.ambient` / `.diffuse` as material constants and evaluates `saturate(prelight*surfDiff + ambient*surfAmb + Σ l·directCol·surfDiff)` | `ambScale = 1 − 0.85·dayW → 0.15`, `lightScale = 1 − 1.00·dayW → 0.00` at full day on **every** building-pipe mesh (was `buildingPipe.cpp:4822-4823`) | **ROOT-CAUSED DELTA, default-active → FIXED §3.3**. Effective ambient term at full day = `ambient(≥0.135 from `pbrAmbientFloor`) × 0.15 ≈ 0.02` vs vanilla `ambient × 1.0` (0.04–0.55 on the shipped timecyc) → **crushed surfaces in shade**; 7-light sum (sun included) = **0** → **no direct term in sun** |
| **H5** | `ambientFloor` (stage 4) | no counterpart | `LiftAmbientToFloor(out, config->ambientFloor)` exterior only (`pipeline_ambient.cpp:1104-1105`), read default **0.10** (`main_config.cpp:2565`), INI **0.092** | **above-vanilla by design** (raise-only). Only fires when vanilla luma < 0.092. **DEFERRED §5.3** (INI + `main_config` both out of scope) |
| **H6** | `pbrAmbientFloor` (stage 5) | no counterpart | `GetTimecycleAmbientPBR` `:1163-1169`: `ClampAmbientToSky → ApplyVanillaGuard → LiftAmbientToFloor(pbrAmbientFloor)` — the floor runs **after** the never-below-vanilla guard, so it is the one stage that can leave ambient **above** vanilla; read default 0.0, INI **0.135** | **above-vanilla by design**. Note it also multiplies into H4 (`0.135 × 0.15`). **DEFERRED §5.3** |
| **H7** | Night ceiling (stage 3) | none (vanilla has no `ambient ≤ sky` law) | `ClampAmbientToSky` `:154-198`, on by default (`ambientNightClamp=1`) | **not a delta**: stage 4b runs *after* it and re-raises (`:1112`) → net vanilla. Zero change |
| **H8** | **A2 overcast ambient cap** | none | `CapAmbientToOvercastSky` `:228-254`, `kOvercastAmbCap = 1.25 × pre-lift skyL` (`:226`), runs **last** (`:1173`) — i.e. **after** VanillaGuard → the one stage that can leave ambient **below** vanilla (up to `1.25×skyL` in overcast day, gate `g_bldSkyGate` from `weather.cpp`) | **DELTA (below-vanilla), default-active when the A1 gate is hot → DEFERRED §5.4** (weather lane owns the gate; `pipeline_ambient.cpp` dirty) |
| **H9** | `ambientMult` | — | `skygfx.h:825` "1.0 = vanilla-equivalent"; **no consumer** in this tree (grep: only config/menu/presets) | dead key, INI 0.965 is inert → **no delta** |

### 3.2 Sun-map shadow alpha (the style-row constant)

`SunShadow_SetQuality(2)` used to set `kCompositeStrength = 0.95f` **and**
`kPcfRadiusTexels = 2.5f` (`sunShadow.cpp` pre-edit): a *darkness* change hidden inside a
*quality* tier, so the `gtav` style row would have shipped a 12 % darker shadow than every
other row, with none of the vanilla `m_nShadowStrength` time-of-day law (S5).

### 3.3 Fix — defaults pinned

| File:line | Was | Now |
|---|---|---|
| `src/render/buildingPipe.cpp:944-945` (new) | — | `static const float kBldDayCapAmbCut = 0.0f;` `static const float kBldDayCapLightCut = 0.0f;` — **vanilla-equivalent defaults** (was hard-coded `0.85f` / `1.00f`); re-arm fix B with `0.85f`/`1.00f` in one place |
| `src/render/buildingPipe.cpp:907-937` | comment claimed `ambient ×0.15, lights ×0.0` as the law | documents the pin: the VS headroom blend (`buildingPBRVS.hlsl:104-146`) is the ground anti-clip guarantee (bit-identical fit regime + strict `< 1.0` bound, `fixB-yellow-dayclip.md §2.1`), the CPU shrink has no Rockstar counterpart, and day now runs the **same law as the already-accepted night frame** (`balance==1` skips the cap) |
| `src/render/buildingPipe.cpp:4845-4846` | `1.0f - 0.85f*dayW` / `1.0f - 1.00f*dayW` | `1.0f - kBldDayCapAmbCut*dayW` / `1.0f - kBldDayCapLightCut*dayW` → **1.0 / 1.0 at every `dayW`** → `c20 = {baseA, baseD, baseZ}` = the raw material props = vanilla |
| `src/render/sunShadow.cpp:64-72` | "SetQuality retunes them" (both) | radius only; **`kCompositeStrength` documented as pinned** at the shipped M1 value for every tier |
| `src/render/sunShadow.cpp:180-203` | tier 2 → `strength 0.95, radius 2.5` | tier 2 → **radius 2.5 only**; `kCompositeStrength` never written → `0.85` for all tiers. Softness stays a style axis, darkness does not |
| `src/render/shadow_system.h:61-68` | — | `float alphaScale;` — the pinned darkness scale, 1.000 = vanilla law, visible in the stack instead of an unwritten assumption |
| `src/render/shadow_system.cpp:93,165-170` | `memset` left it 0 | **every** row (auto/legacy/modern/mcla/gtaiv/gtav, and the no-Config early return) resolves `alphaScale = 1.0f` |
| `src/render/shadows.cpp:831-837` | fold called only `ShadowSys_Receipt` | also calls `ShadowSys_ParityReceipt(&st, "ini")` — runs for **every** style including auto, so the default profile is provable without a style key |

**No other delta was changed** — H1/H3/H7/S1/S1b/S2/S4/S8 were measured matching and are
byte-identical before and after. `legacyFaithful` is untouched: the day-cap block is still
behind `!bldLegacyFaithful()` (`buildingPipe.cpp:4837`), the fold is still gated on
`!st.legacy` (`shadows.cpp:814`), and `SunShadow_SetQuality` is a pure constant write.

---

## 4. Ruled out / already matching (zero change)

| Item | Why |
|---|---|
| **R1-A levels stretch** | auto-exposure path only; live INI `tonemapAutoExposure = 0` (ini:299) → static exposure, `aces20-official-alignment.md` R1-A row "RULED OUT". Not a shading delta at default |
| **Zone eye-adapt bounds** | lives in `postfx_colourfilter_modern.cpp` (`cfZoneEase`, `zone-eye-adapt-garage-fix.md §A`) → **chroma lane, forbidden** → §5.5 |
| **Contract composite alpha** | §S1b numeric proof: clamp never engages → byte-identical |
| **Decal z-offset** | §S2: patch gate false → the exe's own `0.06` operand stays |
| **`pDirect` 0.5× pin** | §H1: exactly the vanilla map-object class |
| **Ambient 0.85 attenuation** | §H3: neutralised in steady state by the raise-only VanillaGuard → final = vanilla |
| **Night ceiling / ZeroGuard / BaseFloor** | all run **before** stage 4b → re-raised to vanilla; only raise-only or guarded |
| **`shadowContract.cpp`** | respected as-is; its mask/ref clamp only fires when `STENCILMASK ⊄ STENCILWRITEMASK` (D3D9 default `0xFFFFFFFF` → no change) **[INF]** |

---

## 5. Deferred snippets (orchestrator reconciliation)

### 5.1 `src/core/weather_internal.h` — **DEFER (file dirty, weather lane)**

The vanilla sun scalar is implemented but not the default. One-line switch (report §H2):

```cpp
// weather_internal.h:58  (was: static const int WX_SUNLIGHT_SOURCE = WX_SUNLIGHT_SOURCE_DIR_COLUMN;)
// Vanilla-parity default: app_light.cpp:151 = m_fIllumination * 0.99609375 * LightsMult.
// The Dir RGB column is never used by the executable for the directional light.
static const int WX_SUNLIGHT_SOURCE = WX_SUNLIGHT_SOURCE_ILLUMINATION;
```

Effect: `DirectionalLightColourForFrame` becomes grayscale `illum × 255/256 × LightsMult`
(`weather_sun.cpp:97-113`) and `weather_dir.cpp:108-112` routes to
`Weather_ApplyRockstarSunScalar()` — ambient and direct then share the same `LightsMult`,
restoring the vanilla direct/ambient ratio. **Requires an in-game A/B** (the `Illumination`
column is `1.00` on 180/184 rows, so the visible change is mainly LightsMult dips + the
4 zero rows).

### 5.2 Object-class ambient (`0.5 × Ambient_Obj`) — **DEFER (needs an owner decision)**

`app_light.cpp:348-354` + `Entity/Entity.cpp:679` show vanilla has a second ambient class
for `m_bLightObject` map objects. Implementing it means the building pipe must know which
atomics are `CObject` vs `CBuilding` (the pipe sees `RpAtomic`, not the entity). Route to
the building/ambient lane; do **not** fold into `GetTimecycleAmbient()` — it is the shared
choke point for vehicles and peds too (`pipeline_ambient.cpp:123-126`).

### 5.3 `ambientFloor` / `pbrAmbientFloor` — **DEFER (INI write forbidden + `main_config.cpp` dirty)**

Read defaults are already vanilla-unlike (`0.10` / `0.0`); the shipped INI pins `0.092` /
`0.135` (ini:32,72,218). Vanilla-equivalent = `0.0` / `0.0`. Snippets for the INI lane:

```ini
ambientFloor = 0.0
pbrAmbientFloor = 0.0
```
```cpp
// main_config.cpp:2565  c->ambientFloor = readfloat2(cfg, "Ped", "ambientFloor", 0.0f);   // was 0.10f
// main_config.cpp:2294  already reads 0.0f - keep; just drop the INI override
```
Note the coupling: H4's fix removes the `×0.15` that was cancelling `pbrAmbientFloor`, so
turning `pbrAmbientFloor` down later will *darken* shade further — do it as one decision,
not two lanes.

### 5.4 A2 overcast cap (`CapAmbientToOvercastSky`) — **DEFER (weather gate + dirty TU)**

The only stage that can leave ambient **below** vanilla (§H8). Vanilla-parity default =
cap off, keep it available:

```cpp
// pipeline_ambient.cpp:226  (was: static const float kOvercastAmbCap = 1.25f;)
// Vanilla-parity default: INACTIVE (0 disables). Vanilla has no "ambient <= sky"
// law - the shipped timecyc really does run Amb_Obj=186 against skyTop=80.
// Re-arm plan A2 (building-sky-code-fix.md) with 1.25f when the art law is wanted.
static const float kOvercastAmbCap = 0.0f;
```
(and early-return in `CapAmbientToOvercastSky` when `kOvercastAmbCap <= 0`). `weather.cpp`
stays untouched — the gate `g_bldSkyGate` keeps working, it just has nothing to scale.

### 5.5 Zone eye-adapt bounds — **DEFER (chroma lane, forbidden)**

`postfx_colourfilter_modern.cpp` `cfZoneEase` / `interiorBlend` / `shelterBlend`
(`zone-eye-adapt-garage-fix.md §A`). Out of this lane's write scope.

### 5.6 `main_config.cpp` — `shadowStyle` / `clusterShadowTier` parse — **DEFER (dirty + forbidden)**

Still the `shadow-system-mcla-rage.md §7.1-7.4` snippets. Until they land the whole style
row system is inert (§S9), which is why the fold is provably vanilla at defaults today.

---

## 6. Receipts

### 6.1 New — `[ShadowParity]` (throttled 2 s, change-gated, cap 8/session)

`src/render/shadow_system.cpp:224-286`, emitted from `shadows.cpp:837`.

```
[ShadowParity] style=auto(0)(auto) alpha=1.000 pcf=1 crgba50=39 strength=0x00C8 darkness=50 clamp=0 bias=0 lift=1.000 slope=1.000 zoff=0.060 pin=2 legacy=0 route=ini
```

| field | meaning / pass criterion |
|---|---|
| `alpha` | **pinned shadow darkness scale** — must be `1.000` for every style row |
| `pcf` | softness tier (0/1 shipped, 2 wide) — the only style axis left |
| `crgba50` | the **executable's** composite alpha for the vanilla seed `0x32` at live `m_nShadowStrength`; shipped data gives 9..46 |
| `strength` | raw `*(u32*)0xB7C4E8` (timecycle `m_nShadowStrength`) |
| `darkness` | `shadowDarkness` (INI 50) |
| `clamp` | **must be 0** — 1 would mean the contract clamp lowered the exe byte (vanilla break) |
| `bias/lift/slope/zoff` | placement state; `bias=0` + `zoff=0.060` = byte-identical vanilla (`shadows.cpp:1387` gate false) |
| `pin` | `Lights_DirPinMode()`: 0 none / 1 cutscene / **2 gameplay `pDirect = 0.5 × Dir`** (vanilla map-object class) |
| `legacy` | 1 under `legacyFaithful` |

### 6.2 New — `[ShadeParity]` (throttled 2 s, tag `ShadeParity`)

`src/render/buildingPipe.cpp:4866-4904`, emitted for every non-legacy building-pipe draw.

```
[ShadeParity] ambCut=0.00 lightCut=0.00 dayW=1.000 ambScale=1.000 lightScale=1.000 amb=(0.135,0.135,0.135) van=(0.135,0.135,0.135) ratio=1.000 pin=2
```

| field | meaning / pass criterion |
|---|---|
| `ambCut` / `lightCut` | the pinned day-cap cuts — **`0.00 / 0.00` = vanilla** (was `0.85 / 1.00`) |
| `dayW` | DN day weight (1 = full day, 0 = night) |
| `ambScale` / `lightScale` | ratios actually uploaded to `c20.x/.y` — **`1.000 / 1.000` = material props untouched** |
| `amb` | the ambient base this draw uses (`buildingAmbient`, = `GetTimecycleAmbientPBR()`) |
| `van` | the frame-frozen **game** ambient (`PipelineAmbientFrozenGameAmbient()`) — the vanilla reference |
| `ratio` | `luma(amb)/luma(van)`; **1.000 = vanilla-equivalent ambient**. `<1` = stage A2/ceiling cutting (§H8); `>1` = a floor stage lifting (§H5/H6) |
| `pin` | `Lights_DirPinMode()` — the direct-light half of the balance, same enum as `[ShadowParity]` |

Existing tokens kept (greps keep matching): `[ShadowSys]`, `[Shadow] mode …`, `[ShadowAlpha]`,
`[DecalOpacity]`, `[ShadowBias]`, `[BldPrelight]`, `[BldBlack]`, `[PipeLights] … pin=`,
`[AmbChain]`, `[PBR-Ambient]`, `[SunShadow] …`.

### 6.3 Validation

| Check | Command | Result |
|---|---|---|
| `buildingPipe.cpp` | `cl /Zs` (VS2022 x86, vcxproj include set, `%TEMP%\opencode\zs_shadow_shade_parity.bat`) | **exit 0** |
| `sunShadow.cpp` | same | **exit 0** |
| `shadow_system.cpp` | same | **exit 0** (after `clampInt` → local `ssClamp`) |
| `shadows.cpp` | same | **exit 0** |
| **OVERALL** | | **OVERALL_FAIL=0** (only the pre-existing benign `C4005` macro-redefinition from the bat's `DEFS`) |
| HLSL | — | **not touched** → `--check-shaders` not required (113/0 n/a) |
| Build / deploy / taskkill / INI | — | **not run** (brief) |

---

## 7. Risks

1. **H4 is the load-bearing change.** Removing the CPU day-cap makes the day path identical
   to the already-shipped night path (`balance==1` skips the cap → "byte-identical accepted
   night frame"), and the anti-clip guarantee now rests entirely on the VS headroom blend.
   That blend is bit-identical for non-clipping faces and hard-bounds `< 1.0` for clipping
   ones (`fixB-yellow-dayclip.md §2.1`), so the flat neon plate cannot return — but the
   narrow band where `add ≈ head` now lands at ~0.98–1.00 (vanilla `saturate` also gives
   1.0 there). **If olive-yellow reappears, re-arm `kBldDayCapAmbCut/LightCut` to
   `0.85f/1.00f` (`buildingPipe.cpp:944-945`) — one line, no other edit.**
2. **`pbrAmbientFloor` coupling:** the cap used to cancel ~85 % of the 0.135 floor for
   buildings. With the cap at vanilla ratios the floor now reaches the shader uncancelled →
   shade can read *brighter* than the pre-fix build. §5.3 turns the floor off; treat 3.3 and
   5.3 as one decision.
3. **D16 hazard (S3):** `shadowBiasModel=1` computes `lift = 0.06 × slope × prec × lift`
   with `prec = 256` on a D16 depth buffer (`shadows.cpp:1199-1216,1230`). Not fixed here
   (default OFF, and the bias model is not a default-profile delta) — flagged so the bias
   lane caps `prec` or refuses D16.
4. **`alphaScale` is a pin, not a consumer yet:** `sunShadow.cpp` still reads the
   `kCompositeStrength` constant directly (`:71`, used at `:867`). The field exists so a
   future row cannot silently change darkness; wiring `kCompositeStrength × s->alphaScale`
   needs a `SunShadow_SetAlphaScale` setter (deliberately not added — would be a no-op
   `×1.0` and another call site for no behavioural gain).
5. **`shadowStyle` still unparsed** (§5.6) — until `main_config.cpp` lands the parse, the
   style rows, the fold and `alphaScale` are inert at runtime. §S9 is the proof that this is
   currently *safe*, not that the feature works.
6. **Runtime verification not run** (no build/run in this lane): `[ShadowParity]` /
   `[ShadeParity]` are read-only receipts and are the first thing to check on the next
   launch — `clamp=0`, `alpha=1.000`, `ambCut=0.00`, `ratio≈1.000`, `pin=2`.

---

objective | prove shadows + shading read like vanilla at the default profile, pin the vanilla-equivalent constants, keep modern enhancements available but defaulted to vanilla | findings: default shadow path is vanilla-equivalent (composite alpha byte-identical — clamp provably never engages on shipped timecyc Shdw 50..236; z-offset patch gate false → exe 0.06 intact; fold provably inert because shadowStyle is unparsed); one default-active shading delta root-caused — fix B's CPU day-cap left ambient at 15 % and the whole 7-light sum at 0 % of the material value at full day; plus a style-row darkness change (gtav PCF tier raised strength 0.85→0.95) and a below-vanilla A2 overcast cap | file:line evidence: `buildingPipe.cpp:944-945,4845-4846`, `sunShadow.cpp:64-72,180-203`, `shadow_system.h:61-68`, `shadow_system.cpp:93,165-170,224-286`, `shadows.cpp:814,837`, vanilla `app_light.cpp:128-151,343-354`, `Entity/Entity.cpp:678-688`, `Renderer.cpp:326`, `StencilShadows.cpp:191`, `Shadows.cpp:322-346,607`, `Collision/ColourSet.cpp:78` | status: cl /Zs 4/4 PASS (OVERALL_FAIL=0), no HLSL touched, no build/deploy/INI writes

Fix type: shadow+shading vanilla parity | Duration: ~1 h 50 m | Files: src/render/buildingPipe.cpp (day-cap cuts pinned to vanilla @944-945, ratios @4845-4846, [ShadeParity] receipt @4866-4904, comment block @907-937), src/render/sunShadow.cpp (composite strength pinned across quality tiers @64-72,180-203), src/render/shadow_system.h (alphaScale field @61-68, ShadowSys_ParityReceipt decl @83-88), src/render/shadow_system.cpp (alphaScale pin @93,165-170; [ShadowParity] receipt @224-286; extern Lights_DirPinMode @21-24), src/render/shadows.cpp (parity receipt call @831-837), docs/reports/shadow-shading-parity.md
