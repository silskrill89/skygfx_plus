# Yellow-flash (all meshes) + teal distant trees — recon

Read-only lane. No source/HLSL/INI/E:\games writes; game may be running (log read live);
no build. Inputs: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (sessions 2026-12-27
22:08 pid 9296 → rolled → 23:27 pid 6436, read live), `E:\games\gtasa_skygfx_plus\skygfx.asi`
(mtime **2026-12-27 04:58:52**), source mtimes `shaders/vs/buildingPBRVS.hlsl` **21:38:36**,
`src/render/buildingPipe.cpp` **21:39:58**, `resources/cso/buildingPBRVS.cso` **Dec 24 11:16**,
`docs/reports/fixB-yellow-dayclip.md`, `docs/reports/upstream-rootcause-veflect-yellow.md`,
`docs/reports/color-residue-fix.md`, `docs/reports/mission-marker-yellow-analysis.md`,
`shaders/vs/*.hlsl`, `shaders/ps/TreeAlpha.hlsl`, `src/render/{buildingPipe,treeWind,postfx_atmos,postfx_colourfilter_modern,pipeline_ambient,weather}.cpp`.

---

## 0. Answer first

**0.1 Build-status fact that frames everything below:** the running ASI (04:58:52) and the
on-disk CSO (Dec 24) both **predate fix B** (source edited 21:38–21:39 today; the edited HLSL
is not even compiled — CSO is 3 days stale). Every yellow the user sees right now is expected
to persist until `fast_build.py` rebuilds CSO+ASI and redeploys. The live log proves the
pre-fix-B clip is active **on every mesh class the user named**:

```
current session (23:27+): 70 of 75 [BldBlack] vsLum receipts read max=1.0000
  snapshot by pipe: pipe=pbr 32 | pipe=interior 6 | pipe=sphere 20
  textures at 1.0000 span ALL classes:
    buildings/walls  wall1 wall2b wall3 wall4b wall5b wallpapkb1 sjmhoodlawn41
    lamp posts       lampost_16clr trafficlight_64 lamppost
    vegetation       planta256 vegaspalm01_128 newtreeleaves128 kb_ivy2_256
    interior props   lw_seat2 curtain_sinkb stove_1 sink1 kit_windo_12 CJ_Bbq mp_diner_woodwall
    roads/decals     la_carp3 board64_law crossing_law sanpedock1
  dn on those lines: 43× dn=(1.00,0.00) full day, 9× dn=(0.00,1.00) (all pipe=sphere),
    plus partial dn=(0.91,0.09) (0.75,0.25) (0.52,0.48) (0.40,0.60) (0.23,0.77) (0.16,0.84)
```

**0.2 The "random transient on ALL meshes" reframing does NOT dethrone root cause B — it is
its documented signature.** The clip term is `Σ l·directCol·N·L` (upstream report
`upstream-rootcause-veflect-yellow.md` §2.1 lines 168-172: *"Why it flashes on and off
randomly: the clipping term … only exceeds the headroom for faces turned toward the sun. As
the camera/player turns or the timecycle sun moves … a given mesh crosses in and out of the
clamped state"*). The flash is per-**face** and per-**frame**, not per-mesh-class: every
building-pipe mesh shares one VS law, so all classes flash as their sun-facing faces cross the
threshold. The class list in the user's quote (vegetation, buildings, lamp posts, interior
props, decals) is exactly the vsLum=1.0000 texture list above.

**0.3 But the flash's *visibility* (yellow vs white) and *synchrony* (several meshes at once)
have three genuine transient co-factors** ranked in §2 — warm colour-filter grade phase,
timecycle ambient chroma excursions, exposure steps — plus one amplifier unique to the
running build (no day-cap on non-whitelisted classes). Fix B removes the source; the
co-factors only decide whether a clipped surface would read yellow *if* it still clipped.

**0.4 Teal distant trees are a separate, distance-dependent defect not covered by fix B.**
Primary hypothesis: **mip-averaged alpha on TAC_FADED blend foliage** — distant leaf cards
blend at ~40–60 % opacity against the blue sky/cyan fog, near cards are opaque. Secondary:
**HeightFog's cyan-derived fog colour** (built from daytime `skyBot`, documented "bright cyan")
veils distant geometry; green + cyan haze reads turquoise. No far-tree shader exists in this
tree (§5). Fix proposals in §5.2.

---

## 1. Build/evidence status (do not re-litigate)

| Artifact | mtime | Contains fix B? |
|---|---|---|
| `E:\games\gtasa_skygfx_plus\skygfx.asi` | 2026-12-27 04:58:52 | **NO** (source edited 21:38+) |
| `resources/cso/buildingPBRVS.cso` | 2026-12-24 11:16 | **NO** (stale; edited HLSL never compiled) |
| `shaders/vs/buildingPBRVS.hlsl` (source) | 2026-12-27 21:38:36 | YES (headroom blend `:104-146`) |
| `src/render/buildingPipe.cpp` (source) | 2026-12-27 21:39:58 | YES (all-mesh day-cap `:4574-4621`) |

Log corroborates the old behaviour is what runs: `[BldPrelight] foliageDim` (the **old**
whitelist gate — current ASI) fires only on `alleydoor9b, cunte_roadwideside, kb_ivy2_256,
kbtree3_test, newtreeleaves128, planta256, trunk5, veg_bevtreebase, vegaspalm01_128`
(33 lines current session) and **never** on `lampost_16clr / trafficlight_64 / wall1 /
lw_seat2` — those keep the full additive sum → `vsLum=…1.0000`. This is upstream §2.1's
"too narrow" whitelist, live.

---

## 2. Random yellow flash — transient hypotheses, ranked

### H1 — buildingPBRVS hard-sum clip, dynamic N·L (ROOT CAUSE B, still running) — **rank: CONFIRMED, primary**

*Mechanism:* `shaders/vs/buildingPBRVS.hlsl` pre-fix-B body (quoted in upstream report
`:136-142`): `OUT.Color = saturate(prelight*surfDiff + ambient*surfAmb + Σ l·directCol·surfLightScale)*matCol`.
For world materials (`surfA=surfD=1`, logged) `prelight(≤0.65) + ambient(0.52–0.93) + warm
sun(≥0.3)` clips to exactly 1.0. The **sun term is per-face** (`N·L`) and **per-frame**
(live light set — `[PipeLights] n=… col0=…` shows the light count/colour varying, including
`col0=(0.000,0.000,0.000)` windows), so faces cross the threshold as camera/sun/timecycle
move → the documented random flash on *every* class sharing the VS.

*Why ALL classes:* the VS is one shared shader for the whole building Switch
(`buildingPipe.cpp:5143-5155` dispatches PS2/GTAIV/Xbox/PBR callbacks; all world geometry,
interior props, road decals, lamp posts, vegetation on `bp=3` take `buildingPBRVS`).
`[BldBlack]` vsLum=1.0000 texture list (§0.1) is the proof, and `dn` partials show the clip
also fires during dawn/dusk transitions (balance ramp), not only full day.

*Transient synchrony:* the additive ambient (`c4`) and sun colour are **global per-frame**
uploads — when the timecycle/weather blend pushes them up, every sun-facing face crosses at
once → "everything flashes yellow together", then it fades as the blend settles.

*Fix:* **already written — fix B** (headroom blend `buildingPBRVS.hlsl:104-146` cannot clip;
all-mesh day-cap `buildingPipe.cpp:4574-4621` shrinks the additive terms to `ambScale 0.15 /
lightScale 0.00` at full day for every mesh, no class gate). **Action: build + deploy**;
no further source change needed for H1. Post-deploy receipt: `[BldBlack] … vsLum=<max < 1.0000>`
on `pipe=pbr` (fixB report §4).

### H2 — warm ColourFilter_Modern grade phase (decides yellow vs white) — **rank: CONFIRMED amplifier, not source**

The clip yields *white* vertex colour; the yellow hue is manufactured downstream by the warm
grade. Live `[PostFX] ColourFilter_Modern grading` receipts swing across the session:

```
cool phase: r=0.824 g=0.962 b=1.161   (r−b = −0.34 → surfaces read blue-cool)
warm phase: r=1.041 g=0.946 b=0.837   (r−b = +0.20 → bright green/albedo reads olive-yellow)
```

Grade inputs are the timecycle CF colours with `TINT_STRENGTH = 0.35 − 0.20·gate`
(`postfx_colourfilter_modern.cpp:350-372`; A4 gate logged `0.50…0.96` → strength
`0.158…0.250`, plus `brightness = 0.90 + luma·0.20` `:377`). So the same clipped face reads
**yellow during warm grade phases and white/blue during cool phases** — the flash "starts and
stops" even while the clip is constant. colour-residue-fix.md §1.5 names this chain
(`FilmicGrading` mid-tone saturation ×1.3 + warm tint turns bright green olive-yellow).

*Fix:* none required once H1 removes the clip (grade only re-colours what exists). If a
residual warm-phase tint is still objectionable post-fix-B, clamp the grade spread at
`postfx_colourfilter_modern.cpp:370-372` (e.g. limit `r/b` ratio to ≤1.15) — **do not touch
before fix B is deployed**, or the A/B is confounded.

### H3 — timecycle ambient chroma excursions (yellow `c4`) — **rank: STRONG SUSPECT, needs flash-correlated capture**

`[BldEntity]`/`[BldBlack]` `c4=` (the VS ambient, `bldUploadAmbient`) logged values include
clearly warm-yellow windows:

```
c4=(0.8432,0.8170,0.5232)   B/R = 0.62   ← yellow-shifted ambient
c4=(0.8773,0.8495,0.5782)   B/R = 0.66
c4=(0.8790,0.8549,0.6321)   B/R = 0.72
vs neutral windows: c4=(0.5216,0.5216,0.5216), c4=(0.8235,0.7490,0.6863)
```

While a warm-`c4` window lasts, `ambient*surfAmb` warms **every** mesh simultaneously — the
synchronised all-mesh flash. Sources: timecycle colourSet interpolation during weather
changes (`[WxHour] w=2->3 ×6, w=2->0 ×3, w=3->2 …` in the same session), A1 sky-lift
(`weather.cpp:99-230`, prints `tcSkyTop=(90,166,255)`), A2 ambient cap
(`pipeline_ambient.cpp:201-253`, gate off in samples: `gate=-4.88`).

*Fix if confirmed at a flash timestamp:* chroma guard or slew on the ambient upload —
clamp per-channel spread in `bldUploadAmbient` (`pipeline_ambient.cpp`, the helper the
receipts already name) e.g. `B ≥ 0.75·max(R,G,B)` at day, or slew-limit `c4` deltas to
≤0.05/frame. Two-constant change; **capture first** (§4 receipts), do not pre-apply.

### H4 — exposure/eye-adapt steps — **rank: MODERATE amplifier**

`[EyeAdapt]` in-session: `exp=0.645 → 0.653 → 0.355`, `sceneExp 1.008 → 0.556`,
`settled=0` mid-transition; `[Tonemap] VAL exp` ranges `0.167…0.392`. An exposure step moves
the whole frame through the warm-graded bright zone at once → coordinated yellow bloom on
bright surfaces. Receipts: `[EyeAdapt] exp= settled=`, `[Tonemap] VAL exp=`. Fix if it proves
correlated: slew the EyeAdapt step (postfx_luminance / EyeAdapt site) — **not proposed yet,
capture first**.

### H5 — LOD/atomic swap changing cap coverage mid-motion — **rank: MODERATE, eliminated by fix B's gate change**

In the running ASI the day-cap is the **old model-flag whitelist** (`TreeWind_IsTreeAtomic`
= `m_flags & 0x1800`, motion_fx.cpp:73-84): the same visual object alternates between a
TREE-flagged atomic (capped, normal) and a non-flagged LOD/modded variant (uncapped → clips
→ yellow) as it streams in/out while the player moves → per-object flashing. Fix B's gate
(`buildingPipe.cpp:4596` `if(!bldLegacyFaithful())`, no class test) makes cap coverage
atomic-independent → swap no longer changes the lighting law. Covered by fix B; listed so the
post-deploy A/B watches for it specifically.

### H6 — 04:10 "yellow PAINT caps" — **rank: RULED OUT for world meshes (checked per scope)**

Grep result, `src/` "yellow" inventory and what each does:

| Site | Condition | Fires on | Can yellow world meshes? |
|---|---|---|---|
| `shaders/ps/VehiclePBR_Modern.hlsl:640` `darkPaint = saturate((0.12−paintLuma)/0.08)·(1−saturate(metallic·4))` + `darkLift=min(0.18·darkPaint,liftCap)` (color-residue-fix §2) | paint luma ≤ 0.12, low metallic | **vehicle paint only** | No — different pipe, PS-only, lifts dark paint toward grey |
| `buildingPipe.cpp:670-811` `bldYellowDayVerdict` yellow detector | authored yellow day prelight | scans | **Dead**: `yellow=0` on every scan (2132+ scans, log), `yellowDay` receipt lines = 0 — detector never fires, injects nothing (documented structural miss, color-residue-fix §1.3) |
| `buildingPipe.cpp:4574-4621` day vertex-light cap (the "yellow cap") | `!legacy && fb<1` | whitelisted atomics (running ASI) | **Dim only** (`ambScale 0.15`); its *absence* on non-listed classes is H1, not an injection |
| `bld_variants.cpp:104,284` splat yellow-tint guards | foliage class | splat selector | Prevents yellow (blocks detail splat on leaves); no injection |
| `main_lights.cpp:133,193,308,393` corona yellow-cone fixes | corona draws | coronas | Separate sprite path, fix-side |

No hard-coded yellow constant exists in `src/render/*.cpp`. **Interaction with the flash:**
none of these *cause* it; the running build's yellow = H1 (no cap on unlisted classes) × H2
(warm grade). The darkPaint cap is vehicle-side and its receipt tag does not appear in the
log (grep `darkPaint` = 0 lines) — no misfire evidence.

### H7/H8/H9 — checked, low/none

* **Radiosity** (`doRad=1` in `[PostFX]`): `radiosityPS.hlsl` has no yellow constant (grep
  only uv comments) — bounce can spread existing yellow but does not originate it. Low.
* **Cloud shadow**: building probes show `psC4=(0,0,0,0)` (off); cloud-shadow uploads exist
  only in `vehiclePipe.cpp:3567-3580` (vehicles). None for world meshes. Ruled out.
* **Sphere pipe on screen**: `pipe=sphere` runs only under `gRenderingSpheremap`
  (`buildingPipe.cpp:5141`) — it draws the **reflection RT**, not the visible view. Its
  `vsLum=1.0000` lines (20 in session, incl. `dn=(0.00,1.00)` night) mean overbright content
  *in reflections* — see coverage table §3 gap G2.

---

## 3. Surface-class → pipe → VS → covered by fix B? (decals/props scope)

| # | Surface class | Pipe / callback | VS (+ file:line of day-colour math) | Covered by fix B? | Evidence / proposed fix location |
|---|---|---|---|---|---|
| 1 | Buildings, walls, roofs, map geometry | building Switch → `CustomPipeRenderCB_PBR` (`buildingPipe.cpp:5143-5155`) | `buildingPBRVS.hlsl` (pre-fix-B `:108-118` hard sum; fixed `:104-146`) | **YES** | `wall1…wall5b` vsLum=1.0000 ×13; deploy fix B |
| 2 | **Road / splatter decal meshes** (alpha-cutout decals on floors/roads) | same Switch — *"in EVERY building pipe (PS2/GTAIV/Xbox/PBR all route through the Switch)"* `buildingPipe.cpp:1693-1699`, zwrite pair `:4522` | `buildingPBRVS.hlsl` | **YES** | `la_carp3, board64_law, crossing_law, sanpedock1` at vsLum=1.0000; deploy fix B |
| 3 | **Interior props/racks** (CObject-class interior geometry) | same Switch, interior probe `bldInteriorReceipt` (`bld_receipts.cpp:1355-1400`, called `buildingPipe.cpp:5162`) | `buildingPBRVS` (1 interior line logged `vs=0E847190`=buildingPBRVS) | **YES** | `lw_seat2 ×15, curtain_sinkb, stove_1, sink1, kit_windo_12, CJ_Bbq` at vsLum=1.0000 |
| 4 | Lamp posts, poles, traffic lights | same Switch | `buildingPBRVS.hlsl` | **YES** | `lampost_16clr ×16, trafficlight_64, lamppost` at vsLum=1.0000 |
| 5 | Vegetation / trees (building-pipe atomics) | Switch + TreeAlpha PS bind (`buildingPipe.cpp:4572-4574`, `bldMeshTreeBind :3872`) | VS = `buildingPBRVS` (TreeAlpha PS is alpha-only; auto mode passes `vcol` through, `TreeAlpha.hlsl:408-462`) | **YES** (VS law; PS untouched by fix B and needs no change for yellow) | `planta256, newtreeleaves128, vegaspalm01_128` at vsLum=1.0000 |
| 6 | **Rp2dEffect 2D decals** (blood pools / splat effects that are *not* geometry) | game default — **no skygfx hook exists** (grep `Rp2dEffect\|2dEffectRender` in `src/` → only `src/rw/gta.h:63-64` struct fields) | game FFP/default path, not buildingPBRVS | **NO — gap G1** | Unknown emitter; needs a probe (see §4): if it clips, fix = hook the effect render or accept vanilla FFP look. Do **not** assume fix B covers it |
| 7 | Skidmarks | `CSkidmarks__Render` hook (`main.cpp:681`, `main_scene.cpp:329-373`) — alpha-test state fix only; geometry drawn by game | game default | **NO — gap G1** (same default-path family) | Skidmark decals are dark; low yellow risk, listed for completeness |
| 8 | **Pickups, markers, loose default-pipe props** | `myDefaultCallback` (`main_ped.cpp:330-365`: *"props, pickups, marker objects"* with `pipeline==NULL` → RW default pipe + `simplePS` via `gpCurrentPixelShaderForDefaultCallbacks`, `main_config.cpp:728`) | RW default (FFP vertex lighting saturates at 1.0 the same way) | **NO — gap G3** | Precedent: `mission-marker-yellow-analysis.md` (class-H marker yellow, FFP stale-state lane). If post-fix-B yellow persists on pickups/markers, this is the lane |
| 9 | **Sphere pipe (spheremap RT / reflections)** | `CCustomBuildingDNPipeline__CustomPipeRenderCB_Sphere` under `gRenderingSpheremap` (`buildingPipe.cpp:3028-3124`, gate `:5141`) | **`sphereBuildingVS.hlsl:52-54` — NO saturate at all**: `OUT.Color = Day*dayparam + Night*nightparam; += ambient*surfAmb; *= matCol` | **NO — gap G2** | 20 vsLum=1.0000 sphere lines (incl. night `dn=(0.00,1.00)`); overbright clamps in the 8-bit RT → yellow-tinted *reflections*. Same headroom-clip treatment proposed at `sphereBuildingVS.hlsl:52-54` if reflections show yellow |
| 10 | Grass / plants (CPlantMgr) | `grassRenderCallback` (`main_grass.cpp:73-361`) + `grassPS` | own path (not buildingPBRVS) | **NO — but already has its own yellow fix** | `PC_GrassRenderer.cpp:833-843` W8-1 centred intensity jitter (old additive-only form "pushed saturated greens toward lime/yellow") |
| 11 | Vehicles | vehicle pipe | `vehicleVS.hlsl:43` `OUT.Color = saturate(OUT.Color)*matCol` — **same hard-sum defect shape**; also `vehiclePipeVS.hlsl:49,96,415`, `GTAIVBuilding_vs.hlsl:95`, `mobileVehicleVS.hlsl:67`, `envCarVS.hlsl:57` | **NO — gap G4** (fix A lane was the glass classifier, not the VS sum) | Not user-reported for cars; if yellow ever appears on vehicles, port the headroom blend to `vehicleVS.hlsl:43` |
| 12 | PS2 / Xbox / IV building pipes (inactive; `bp=3` in log) | Switch rows | `ps2BuildingVS.hlsl:35-40` and `xboxBuildingVS.hlsl:44-45` have **no saturate** (rasterizer clamps >1); `GTAIVBuilding_vs.hlsl:95` saturates | N/A now; same latent gap if user switches pipes | Port headroom blend if those pipes are ever re-enabled |

**No double-fix warning:** rows 1–5 are the *only* classes fix B covers, and they are exactly
the classes in the user's yellow quote — the screenshots/log predate the build, so after
deploy rows 1–5 must be re-verified, not re-fixed. Rows 6–9 are genuine post-fix-B gaps to
watch, not to pre-emptively patch in this lane.

---

## 4. Receipts to capture the next time the user sees a flash

Ask for the **in-game clock + a screenshot timestamp**; then grep `skygfx_dbg.log` ±2 s
around it (tags are all live in the running build):

1. `grep "vsLum=.*1.0000"` → did a clip exist on that frame, on which `tex=`/`pipe=`/`dn=`
   (**H1 verdict**; post-fix-B this must be empty on `pipe=pbr`).
2. `grep "ColourFilter_Modern grading"` → `r=` vs `b=`, compute `r−b`; `>+0.10` = warm phase
   (**H2 verdict** — yellow needs this).
3. `grep "\[BldEntity\]\|\[BldBlack\]" | grep -o "c4=(...)"` → `B/R` ratio; `<0.75` = yellow
   ambient window (**H3 verdict** — the synchronised-flash suspect).
4. `grep "\[Overcast\]"` → A1 `gate=` / A4 `tint strength=` (which sky-tint plan is engaged).
5. `grep "\[EyeAdapt\]"` + `grep "\[Tonemap\] VAL"` → `exp=` step around the flash (**H4**).
6. `grep "\[WxHour\]"` → `w=x->y` transition within ±5 s (**H3 trigger**).
7. `grep "\[PipeLights\]"` → `col0=` / `n=` (sun-colour or light-count change, **H1 trigger**).
8. `grep "\[BldPrelight\] foliageDim"` → which tex the old cap fired on that frame (**H5**).
9. For teal trees (§5): `grep "\[TreeAlphaMip\]\|\[TreeAlphaBind\]"` (`on= boost= c1.w=`),
   `grep "\[HeightFog\]"` exterior lines (fog RGB when drawn, not `SKIP interior`),
   and one screenshot **with a distant tree against sky** at the moment it reads teal.

If a flash timestamp is available, the single most decisive pair is **#1 + #2**: clip present
& warm grade = H1×H2 (fix B answer); clip absent & `c4` yellow = H3 (ambient guard answer).

---

## 5. Teal / turquoise distant trees

### 5.1 What path do distant trees take? (scope question answered first)

**There is no separate far-tree path in this tree.** Evidence:

* `shaders/vs/` contains no tree- or LOD-specific VS (inventory: buildingPBRVS, sphere, PS2,
  Xbox, IV, grass, vehicle, ped, postfx, water — no `tree*VS`); `grep treeLOD|farTree|
  distanceTree|imposter` in `src/` = **0 matches**.
* Prior research confirms it: `veg-V5-lod.md:434` / `vegetation-parity-matrix.md:184` —
  *"Distant trees are LOD models or full models; no billboard/impostor path"*.
* Runtime: distant trees are ordinary building-pipe atomics → same `buildingPBRVS` +
  (for TAC_FADED foliage, profile 0) the **TreeAlpha AUTO soft-cutout PS**
  (`treeWind.cpp:261-289` bind gate; log `[TreeAlphaBind] tex=planta256 tac=3 profile=0
  psBind=1`, `[TreeAlphaMip] on=1 boost=0.50/max4.00`).

So near and far trees use **identical VS/PS/ambient** — the divergence must come from
distance-varying inputs: **mip level (alpha)** and **fog**. (Fix B's day-cap is uniform over
distance; it cannot make far trees differ from near ones — ruled out as the teal cause.)

### 5.2 Root-cause hypotheses, ranked

**T1 — mip-averaged alpha on TAC_FADED *blend* foliage → sky/fog bleeds through the distant
canopy — rank: PRIMARY (mechanism fully in code, matches "near correct / far teal").**

* Code chain:
  * `texalpha.h:27` — `TAC_FADED = 3 // real intermediate alpha → blend with texture alpha`
    (receipts decode it as `"blend"`, `bld_receipts.cpp:848`); these draws run
    `src=5 dst=6` with **partial vertex/texture alpha**, not a binary cut.
  * `TreeAlpha.hlsl:341` — `aOut = tex.a * IN.color.a * colorScale`; at mip 0 leaf texels
    have `a≈1` → opaque → near trees correct.
  * As the camera minifies a leaf card the **mip-averaged alpha collapses** — the file says
    so itself: `TreeAlpha.hlsl:65-76` (Q28 header): *"the fixed FFP ref … sits above the leaf
    textures' mean alpha (planta256 0.278, kb_ivy2_256 0.490), so as the camera minifies a
    leaf card the mip-averaged alpha falls under the ref and whole clusters erode"*.
  * The AUTO branch (`TreeAlpha.hlsl:370-396`) fixes the **cut** (coverage dither
    `cov = saturate(a/effRef)` `:378-395`) and lifts survivors just over the FFP test
    (`aOut = max(aOut, ref/mul + 2/255)` `:389-394` ≈ **0.40**) — but **0.40 is also the
    blend opacity**: a distant canopy pixel renders as ~40 % leaf + ~60 % background.
    Q28's mipBoost (`:326-331`, `kMipBoost 0.5`, `kMipBoostMax 4.0` `:85-86`) only raises
    *coverage* (which texels survive), **not output opacity** — the log confirms it is on
    (`[TreeAlphaMip] on=1 boost=0.50/max4.00`) and trees still read teal.
  * The background behind a distant canopy is **blue sky** (`[Overcast] A1 →
    tcSkyTop=(90,166,255)`) or **cyan HeightFog haze** (T2) → 0.4·green + 0.6·blue-cyan =
    **turquoise**. Near trees: `a≈1`, background invisible → correct green. Exactly the
    reported asymmetry.

* *Fix proposal (one place):* opacity compensation in the AUTO branch of
  `shaders/ps/TreeAlpha.hlsl` after the cut (`:396`, before `:410`): scale the blend alpha
  with the same mip factor that preserves coverage, e.g.
  `aOut = max(aOut, saturate(a * mipBoost))` (or `saturate(a + kErode*mipLod)` with
  `kErode ≈ 0.15/mip`), so distant cards trend opaque instead of 40 %. SM3.0-safe
  (mul/max/saturate), no new registers (`treeAlpha.w` already carries the texel scale).
  Alternative/complement: raise `kMipBoostMax` (`:86`) — affects coverage only, weaker.
  Receipt after fix: distant tree pixel alpha (or a `[TreeAlphaMip]` extension printing the
  effective `aOut` floor) ≥ 0.85 at high `mipLod`.

**T2 — HeightFog cyan haze veil on distant geometry — rank: SECONDARY (co-factor; explains
the blue direction of the bleed background and a mild veil even on opaque distant leaves).**

* `postfx_atmos.cpp:229-256` builds the fog colour from the timecycle sky: comment `:230`
  *"Raw skyBot is a bright cyan at daytime"*; only 25 % desaturation + 15 % darkening
  (`:249-252`), no hue rotation toward neutral. `HeightFog.hlsl:110`
  `result = lerp(scene, saturate(fogColor.rgb), totalFog)` with `maxFog 15 %`
  (`HeightFog.hlsl:24-25` calibration: 0.6 % @30 m, 4 % @200 m, 15 % from farClip).
* Effect is distance-graded → distant trees take up to 15 % cyan while near trees take
  ~0.6 % → additional teal push. It also veils distant *buildings*, but green→teal is a far
  larger perceived hue shift than grey→grey-cyan, which is why the user names trees.
* *Fix if T1's fix is insufficient:* desaturate the fog colour harder at
  `postfx_atmos.cpp:249-252` (raise the `0.25` luma-pull toward `0.5`, or lerp 50 % toward
  `fogLuma`), or lower `maxFog`. Capture the exterior `[HeightFog]` RGB first (§4 #9) —
  current session only logged `SKIP interior=1`.

**T3 — A1 sky-lift interaction — rank: CO-FACTOR of T1/T2 (changes the bleed colour, not a
standalone cause).** `weather.cpp:99-230` A1 lifts `tcSkyTop` to `(90,166,255)` (logged) —
a *saturated blue* sky makes both the T1 background and the T2 fog colour bluer while the
gate is engaged (`[Overcast] A1 gate` logged `-4.88…` off / positive on, weather-dependent).
Ambient itself is not distance-varying (A2 gate off in samples: `pipeline_ambient.cpp:231`
`if(!(g_bldSkyGate > 0.0f)) return`) → A1 cannot by itself explain near-vs-far asymmetry.

**T4 — LOD tree models with bluer baked prelight — rank: WEAK / mostly ruled out.**
`[BldPrelight]` tree scans log `day=(52..171,52..167,49..171)` `dchr=0..3` — day slots are
luminance-only (R≈G≈B), i.e. **no authored blue in the vertex colours** (color-residue-fix
§1.3). A separate LOD prelight hue is not evidenced; if T1+T2 fixes under-perform, dump day
slots of a far-LOD tree atomic vs its near twin as the follow-up.

**T5 — separate tree LOD shader without headroom blend — rank: RULED OUT** (§5.1: no such
shader exists; far and near share `buildingPBRVS` + TreeAlpha PS).

### 5.3 Teal-tree fix summary

| Step | Location | Change |
|---|---|---|
| 1 (primary) | `shaders/ps/TreeAlpha.hlsl` AUTO branch after `:396` | mip-scaled opacity floor on `aOut` so distant blend cards trend opaque |
| 2 (if needed) | `src/render/postfx_atmos.cpp:249-252` | stronger desaturation of HeightFog colour toward neutral luma |
| 3 (verify) | capture per §4 #9 | distant-vs-near `aOut`/fog RGB at the teal frame |

Fix B interaction: **none** — the day-cap/headroom blend changes brightness uniformly with
distance; it neither creates nor fixes the teal. Do not couple the two fixes in one build if
an A/B is wanted.

---

## 6. What fix B already covers (no double-fix)

From §3 rows 1–5: **walls/buildings, road & floor decal meshes, interior props, lamp posts,
poles, vegetation/trees** — i.e. every class in the user's yellow quote — all draw through
`buildingPBRVS` and receive both fix B mechanisms (headroom blend `buildingPBRVS.hlsl:104-146`,
all-mesh day-cap `buildingPipe.cpp:4574-4621`). The screenshots and the entire live log
predate that build (§1). **Post-deploy action = re-verify via §4 receipts, not re-patch.**
Remaining watch-list after deploy: G1 (Rp2dEffect/skidmark default path), G2
(`sphereBuildingVS.hlsl:52-54` reflections), G3 (default-pipe pickups/markers),
G4 (`vehicleVS.hlsl:43`), plus H3/H4 only if flash-correlated captures point at them.

Fix type: recon (yellow coverage + teal trees) | Duration: ~45 min | Files: docs/reports/yellow-decals-teals-recon.md