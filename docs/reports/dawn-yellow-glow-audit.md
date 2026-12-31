# Dawn yellow-glow audit (read-only)

## Scope / evidence

- Read-only root-cause audit. No source/shader/INI edits, no build, no game writes.
- User-reported target/mood: 2026-12-26 dawn screenshot batch `21:55:27-21:55:43 UTC` (ShareX `2026-12`): `gta_sa_jHlm8Vbi22.png` (05:09), `IMqolADH3q`, `qf9mm21DKB`, `GdPQXtuw4F`, `f7JBrrUDGd`, `7BjxmbzZxN`, `In7WpWZ01V` (05:16 city, neon yellow skyline), `rU2giomk4W`, `MaFUjU1ebh` (05:22 neon yellow building), `fgF0SZLpdo`, `uVGoxOPm67` (05:24 yellow walls/roofs, yellow-green wires), `Wc0SKd5eAN` (05:25).
- User-reported symptom: at in-game 05:16-05:25 (wx=3/0 blend 0.28->0.45, dawn) distant buildings/roofs, power lines, palm trunks and street poles glow solid saturated neon yellow (pixels ~`[180,176,22]`, B~22) and sidewalks/horizon turn yellow-green; while 05:09-05:14 (wx=3/0@0.08-0.26) look normal moody dark teal/blue with warm lamps.
- Accepted reference: 21:53:28-21:54:08 night batch (03:11-03:50, `gta_sa_lLmb2Bukgk.png` etc).
- Log evidence (stale process, OLD 21:45 build, pid 16608, INI 21:35:18; log window 21:55:21-48, no new session): `[SysDump]` clk 05:04:54->05:30:22, wx=3/0@0.08->0.51, tcAmb=(.10,.10,.10)->(.09,.09,.09), tcSkyTop=(18,29,34)->(48,112,137), tcSkyBot=(27,25,25)->(105,90,62), dir=(1,1,1), pAmb alternates (.10,.10,.10)<->(0,0,0), pDir (1,1,1)<->(0,0,0), pAmbF=0x1. `[PipeLights]` n=~40k dir0=(-0.923,0.384,-0.0x) col0=(1,1,1) alternating with (.63,.63,.63)/(.21,.21,.21)/(.35,.35,.35). `[SunBasis]` sun0=(0.923,-0.385,~0.0->0.03). `[PBR-Ambient]` oscillated final .997->.516->.511->.304->.892. ColourFilter_Modern grading 21:55:21 r=.885 g=.982 b=1.026 luma .290; 21:55:31 r=.910 g=.981 b=.968 luma .293; 21:55:41 r=.948 g=.991 b=.932 luma .356. ENTER rgba1/rgba2: 21:55:21 (66,95,133,63)/(51,65,47,64); 21:55:31 (65,81,103,63)/(65,81,53,63); 21:55:41 (77,88,102,63)/(95,107,61,63). `[Tonemap] VAL` 21:55:13 exp=.352 toe=.550 bl=.0200 ct=1.15 br=0 lift=.031 curve=.38. `[PostFX] Radiosity: ff=1 vcs=1 doRad=1 mode=1 ...`. `[GodRaysOut] mode=skip reason=sun offscreen(margin) sun=(-0.481,0.330)`. `[BUILDING] cb camRas=... 256x256 != screen 1920x1080 ...`; `[BldBlackSum] pipe=sphere n=85 unknown=85`, `pipe=interior n=9`, `pipe=pbr n=32 black-tex=32`. `[SkyRT] sphere.entry/exit`.
- Code inspected (read-only): `src/render/buildingPipe.cpp`, `src/render/bld_variants.cpp`, `src/render/bld_receipts.cpp`, `src/render/pipelinecommon.cpp` (`pipeUploadPBR` @ `:60`), `src/render/postfx_colourfilter_modern.cpp`, `src/render/postfx_colourfilter_switch.cpp`, `src/render/postfx_colourfilter.cpp`, `src/render/postfx_ivgrade_draw.cpp`, `src/render/envmap.cpp`, `shaders/vs/buildingPBRVS.hlsl`, `shaders/vs/sphereBuildingVS.hlsl`, `shaders/ps/VehiclePBR_Modern.hlsl` (`main_building` @ `:1048`), `shaders/ps/simpleFogPS.hlsl`, `shaders/include/Tonemap.hlsli` (present; not the hue source).

## What the yellow surfaces are (classification)

| Observation | Classification | Evidence |
|---|---|---|
| `pipe=sphere n=85 unknown=85` in log | **Not the main-scene culprit**. Sphere pipe is env-capture only. | `buildingPipe.cpp:4837-4839` calls `CCustomBuildingDNPipeline__CustomPipeRenderCB_Sphere` only when `gRenderingSpheremap && !bldLegacyFaithful()`; normal dispatch is PS2/Xbox/PBR switch (`:4840-4852`). `envmap.cpp` sets/clears `gRenderingSpheremap` around reflection capture (`:712-780`, `:1233+`). Sphere render uses `spheremapfog` (`buildingPipe.cpp:2827`) set from env capture clear color (`envmap.cpp:919,1224`). |
| Distant buildings/roofs, poles, palm trunks, wires in main view | **Main-scene building PBR path** (or building fallback inside PBR CB) / vertex-prelit geometry, not sphere pipe. | `[BldBlackSum] pipe=pbr n=32` shows PBR drew. PBR CB renders via `CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR` (`buildingPipe.cpp:4850-4852`). |
| Yellow-green horizon/sidewalks | **Timecycle/IBL sky-horizon warmth multiplied by PBR multiplicative sky tint** (scene-level), plus mild postfx tint. | tcSkyBot rises to (105,90,62) by 05:30:22 (warm yellow-green). Sky sampled by elevation (`VehiclePBR_Modern.hlsl:195-197`, `SkyElevation` uses Z-up `N.z`). Building PS applies multiplicative sky tint: `ibl = SkyHemisphereTint(SkyElevationSample(N)); color = baseColor * ibl;` (`VehiclePBR_Modern.hlsl:1177-1183`). SkyHemisphereTint is a hue ratio vs ambient (`:246-279`) scaled by `iblAmbient.x * 0.15` (`:279`); default `pbrIblAmbientWeight=0.5` (`main_config.cpp:2237`) => 7.5% blend. |
| Solid neon yellow on night-prelit objects (lamps/poles/palm trunks/wires/sign-like props/roof edges) | **Vanilla GTA SA baked night vertex prelight still active at dawn, amplified by PBR lighting model + rising dawn brightness, worsened on OLD build by ambient alternation to 0**. | RC1/RC2 below. |

## Root causes (ranked)

### RC1 (primary) - Baked night vertex prelight still dominates at dawn; building PBR has no direct sun diffuse to counter it

**Mechanism (code):**
- Building PBR VS blends prelight: `prelight = IN.DayColor * dayparam + IN.NightColor * nightparam;` (`buildingPBRVS.hlsl:111-112`).
- `OUT.Color = prelight * surfDiff; OUT.Color.xyz += ambient * surfAmb;` then adds 7 dynamic lights scaled by `surfLightScale`, then `saturate(OUT.Color) * matCol` (`:112-121`).
- `dayparam/nightparam` come from DN balance (`buildingPipe.cpp:670-705`): `dayparam=1-balance`, `nightparam=balance`, clamped 0..1; for `noExtraColors` atoms (`atomic->pipeline->pluginData == RSPIPE_PC_CustomBuilding_PipeID`) it forces full night (`nightparam=1, dayparam=0`, `:694-703`).
- Building PBR PS: `baseColor = diff.rgb * IN.color.rgb` (`VehiclePBR_Modern.hlsl:1051-1052`); comment states ambient already baked in VS and must not be added again (`:1115-1122`).
- It computes Burley diffuse but **never applies it**: `float diffuse = BurleyDiffuse(NdotL, NdotV, VdotH, roughness);` (`:1128`) has no subsequent use. Only specular is accumulated (`:1133-1161`) and composited as `color = baseColor * ibl; color += specTotal; color += clusterDiffuse;` (`:1177-1183`).
- Therefore there is no `kD * baseColor/PI * diffuse * NdotL * sunContrib` term. Sun only contributes GGX specular. Fill is ambient+prelight (+IBL tint) only.

**Why this matches the symptom:** GTA SA night prelights are authored warm yellow/orange (street lamps, poles, palm trunks, windows/building night colors). At 05:16-05:25 DN balance is mid-transition (night prelights still partially active). That yields high R/G, low B vertex light. As dawn brightens (tcSkyBot 27,25,25 -> 105,90,62; grading luma .290 -> .356; weather blend 0.08 -> 0.45; sun Z rises 0.0 -> 0.03), those yellow prelights are amplified by texture*prelight and tonemapped, while no sun diffuse adds neutral/white fill. Result: solid saturated yellow (e.g. ~[180,176,22], B~22) on objects whose night prelight dominates.

**noExtraColors amplification:** objects without extra day/night colors are forced to full night prelight (`buildingPipe.cpp:694-703`), so simple props/poles/wires can stay "night lamp yellow" through dawn.

**Classification:** mostly **vanilla data + PBR-model mismatch** (not a bad constant). The missing diffuse is a real shader gap/dead computation (`diffuse` computed, never used) that makes prelight dominate.

### RC2 (amplifier, OLD build specific) - Ambient alternation to 0 makes prelight-only frames pure yellow

- Evidence (provided): `[PBR-Ambient]` oscillated final .997->.516->.511->.304->.892; `pAmb alternates (0.10,.10,.10)<->(0,0,0), pAmbF=0x1`.
- Building VS adds `ambient * surfAmb` (`buildingPBRVS.hlsl:113`) but no diffuse; when ambient is 0 on alternating frames, surviving color is mostly `prelight*surfDiff` (yellow night prelight) plus spec/IBL. This creates harsh yellow frames/flicker and removes blue/grey fill.
- **Status on 21:57 build:** likely **already fixed/changed** (context: "ambient floor (GameAmbientRaiseToObjectAmbient -> stable ~obj .81,.76,.68)"). No 21:57 log exists, so not visually confirmed. Stable warm ambient should remove 0-ambient flicker and add fill, but will not remove yellow prelight hue or the DN-balance issue.

### RC3 (scene-wide warm/yellow-green wash) - Dawn sky-bottom warmth multiplied by SkyHemisphereTint and warm color filter

- tcSkyBot goes (27,25,25)->(105,90,62) (warm yellow-green) as sun rises. IBL elevation sample at horizon uses this sky (`VehiclePBR_Modern.hlsl:195-197`, Z-up). `SkyHemisphereTint` multiplies base color by a hue ratio derived from sky/ambient (`:246-279`) at strength `iblAmbient.x*0.15` (`:279`); applied in building PS (`:1179-1183`). Multiplicative => preserves shadows but pushes midtones toward horizon hue. Explains "sidewalks/horizon turn yellow-green" and contributes to yellow roofs.
- ColourFilter_Modern computes a timecycle tint from rgba1/rgba2 (`postfx_colourfilter_modern.cpp:141-206`). At 21:55:41 rgba2 is (95,107,61,63) (warm green-yellow) combined with rgba1 (77,88,102,63), producing final grading r=.948 g=.991 b=.932 (log) - mild warm-green bias, **not** neon by itself. But it reduces blue further.
- Tonemap is Hable/operator 0, exp=.352 toe=.550 bl=.02 ct=1.15 br=0 lift=.031 curve=.38 (log). `ct=1.15`/`curve=.38`/lift increase punch; not hue-creating, but can make saturated prelight look harsher.

**Classification:** partly vanilla timecycle (warm dawn sky/filter) + mod amplification (multiplicative IBL tint, contrast/curve). Not NaN/overflow.

### RC4 (not the cause of this screenshot class) - Sphere pipe / spheremap fog

Sphere pipe (`CCustomBuildingDNPipeline__CustomPipeRenderCB_Sphere`, `buildingPipe.cpp:2797+`) uses `simpleFogPS` (`shaders/ps/simpleFogPS.hlsl`) with c0=`spheremapfog`, c1=campos, c2=fogdist (`buildingPipe.cpp:2827,2849-2870,2891-2895`). `spheremapfog` is set from env capture clear color (`envmap.cpp:919,1224`). It runs only under `gRenderingSpheremap` (`buildingPipe.cpp:4837-4839`). It can color env capture/reflection, but not the main-scene buildings in these screenshots.

### RC5 (low confidence contributor) - VCS trails/radiosity additive in dawn transition

Radiosity active (`Radiosity: ff=1 vcs=1 doRad=1 mode=1`). VCS trails blend is controlled in postfx (`postfx_radiosity_vcs`/`postfx_radiosity_body.cpp`, not fully traced here) and can add warm persistence. The reported artifact is spatially stable on object surfaces (neon yellow buildings/wires), which fits material/prelight lighting more than trails; trails would smear/motion-persist. **Low confidence as primary cause**; can worsen perceived glow.

## What the NEW 21:57 build likely changes (no new run log)

| 21:57 change (per context) | Expected effect on this artifact | Confidence |
|---|---|---|
| Ambient floor (`GameAmbientRaiseToObjectAmbient` -> stable ~obj .81,.76,.68) | Removes RC2 0-ambient alternation; adds fill so night prelights are less isolated. May reduce "neon" pop, but will not remove yellow prelight hue or DN-balance issue. | Medium (no 21:57 run). |
| GodRays soft margin | No effect (GodRays skipped: sun offscreen). | High. |
| CloudTileOK live probe | No effect. | High. |
| CE geometric-mean luma/eye-adapt auto off -> identical | No effect on this fixed-exposure window. | High. |

## Fix proposals (ranked, minimal/risk-aware)

**Constraints:** preserve accepted night/dusk look; don't regress day/dusk/interior/water; no GTA settings; keep preset override semantics; minimal change.

1. **Preferred, low risk, targeted - dawn prelight fade/cap in building PBR VS (parity-audit other building VS variants)**
   - Where: `shaders/vs/buildingPBRVS.hlsl:111-121` (audit `sphereBuildingVS.hlsl:58-63`, Xbox/PS2 building VS variants for parity if they show same issue).
   - Change: attenuate night-prelight contribution during dawn transition (when `nightparam` is partial and `dayparam` rising), e.g. scale `IN.NightColor * nightparam` by a dawn curve or cap its luminance/chroma while preserving hue; keep `nightparam==1` (full night) identical. Optionally gate by sun elevation/timecycle brightness via existing constants.
   - Risk: medium for night/dusk if over-broad; must keep accepted night/dusk look unchanged.
   - Why: fixes RC1 at source (yellow night prelight energy) without touching postfx.

2. **Correctness fix, medium/high visual risk - add missing direct sun diffuse in `main_building`**
   - Where: `shaders/ps/VehiclePBR_Modern.hlsl:1124-1183` (`diffuse` computed at 1128 but unused).
   - Change: add bounded sun diffuse term (e.g. `kD * baseColor/PI * diffuse * NdotL * sunContrib`, tuned for this codebase's prelight model) consistent with existing PBR conventions and `surfLightScale`.
   - Risk: **high** - brightens day/dusk buildings globally and can break accepted night/dusk look because prelight already contains baked lighting. Needs A/B captures.
   - Why: removes structural reason prelight dominates; makes dawn transition physically plausible.

3. **Scene-wide dawn warmth, low/medium risk - gate/soften `SkyHemisphereTint` at dawn**
   - Where: `shaders/ps/VehiclePBR_Modern.hlsl:246-279` and use at `:1179-1183`.
   - Change: reduce `iblAmbient.x*0.15` strength when horizon sample is extremely warm relative to ambient, or clamp ratio more tightly for low sun elevation; alternatively sample a slightly higher elevation for building tint.
   - Risk: medium (can flatten sky-color mood). Preserve night/dusk by gating on dawn/sun-elevation.
   - Why: addresses RC3 yellow-green wash on sidewalks/distant surfaces.

4. **Postfx-only mitigation, safest validation - dawn-specific grade guard**
   - Where: `src/render/postfx_colourfilter_modern.cpp:141-206` (tint/brightness) and tonemap config (ct/curve/lift) - config/INI only unless code requested.
   - Change: for dawn window only, reduce tint strength effect or raise blue floor / reduce contrast curve slightly via config preset; keep night values unchanged.
   - Risk: low if config-only and dawn-scoped; can wash intended warmth if overdone.
   - Why: quick validation; does not fix object prelight but can reduce neon saturation.

5. **No change / verify after 21:57 - ambient alternation**
   - Where: ambient floor path (new 21:57 build, not in stale log).
   - Action: capture a new dawn run on 21:57 build before code changes; RC2 may already be gone.

## Suggested next evidence (for follow-up, not performed)

- New 21:57-build dawn run with same clock range (05:05-05:30), capture `[PBR-Ambient]`, `[SysDump]`, `[PipeLights]`, `[Tonemap]`, `[BldBlackSum]`, and 05:16/05:22/05:25 frames.
- One debug frame logging building VS DN balance / `noExtraColors` count and sampled prelight RGB for a glowing pole/building.
- A/B with `pbrIblAmbientWeight=0` and with grade tint strength 0 to separate RC1 (prelight) from RC3 (sky tint/filter).

Fix type: analysis | Duration: read-only audit (this session) | Files: docs/reports/dawn-yellow-glow-audit.md