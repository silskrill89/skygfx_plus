# Final Fixes — Approval Report (2027-01-01)

> Consolidated execution plan for today's final round. One build ships everything.

## 0. Cleanups completed (this session)

- Stale build debris deleted: `wp_build2.log`, `bld_fixer2.log`, `build_envmap_retry.log`, `build/wp_build2.log`, `build/zs_*.log` (4), `.cache/fast_build_mirror_lane.log` — all untracked, dates 12-22..12-31.
- `*.log` already gitignored (`.gitignore:23,50`) — no change needed.
- **ACEScc clamp blocker RESOLVED in tree**: `src/core/main_config.cpp:2869` → `clampInt(c->tonemapOperator, 0, 6)` (was 0..5 at :2714 → operator 6 reset to GT7 on restart). `skygfx.h:926` comment updated. Was the reconciliation BLOCKER; now fixed, ships with this build.
- Held back (deliberately): `build/shader_fc/*.log` (9 files, 12-20) — possible bisect artifacts, confirm before purge.

## 1. Deployed baseline

- `E:\games\gtasa_skygfx_plus\skygfx.asi` **2,873,856 B @ 2027-01-01 11:22** (game CLOSED at 12:55 — build window OPEN).
- INI: 6,245 B MIRROR_OK, `tonemapOperator = 2` (ACES 2.0), `gamePreset = -1` CUSTOM.
- Build gates: `tasklist | grep -i gta_sa` empty → `python tools/fast_build.py --check-shaders` 113/0 → `python tools/fast_build.py --fastest` (≤5 transient retries, never delete ASI/INI) → verify ASI newer than 11:22.

## 2. What the build ships (unbuilt work in tree)

### A. Already validated by lanes (cl /Zs + 113/0 green)
| Fix | Files | Receipts |
|---|---|---|
| Fix A: paint-as-glass veto + model index + wheel alpha clip | `veh_shaders.cpp`, `vehicle_glass.cpp`, `VehiclePBR_Modern.hlsl` | `[VehGlassRoute] reason=paint-alpha`, `[VehRefl] envWeight=1.00` on all `#emap*`, wheel holes punch through, `model=400..611` |
| Fix B: day-vertex headroom blend + all-mesh day-cap | `buildingPBRVS.hlsl:104-146`, `buildingPipe.cpp:4574-4621,4713-4720` | `[BldBlack] vsLum < 1.0000`, no lime flash |
| ACES chain: brightness contract + gamma pin | `postfx_colourfilter_modern.cpp`, `postfx_luminance.cpp` | `[Tonemap]` identity-at-mid (256→0.520), `[EyeAdapt]` dark-only, asym slew 8/0.5 |
| ACES 2.0 official alignment + ACEScc + settings rows | `TonemapLUT.hlsl`, `Tonemap.hlsli`, `menu_settings.cpp` | `[SkyCheck]` (16-hop model), modes table |
| Water foam soft knee + caustics halve | `Water_Parallax.hlsl` | dawn foam textured, night byte-unchanged (113/0) |
| Lens GGX specular (broken lights dark/rough) | `Glass_Vehicle.hlsl:140-211`, `vehiclePipe.cpp:3129-3284` | `[VehPBRConst] path=light c22=(...,0.180/0.450)` |
| Broken-light guard | `vehiclePipe.cpp:3144-3157` (`tint*=0.18`, `lightBoost<=0.25`) | no white blobs |
| Damaged-yellow diagnostic | `vehicle_glass.cpp:804-838` | `[VehMissingTex] hasRaster=` flips |
| Seam viewport guard | `postfx_atmos.cpp:779-85`, `postfx_fx_passes.cpp:356-362` | no half-res band (⚠ verify — ColourFilter_Modern may need same guard, orchestrator snippet in `screen-seam-line.md`) |
| Colorcycle evening quadratic ease | `postfx_colorcycle.cpp:113-129` | deep-night reached by 23:00, endpoints exact |
| ImGui audit: bottom Save bar + 26 rows + `[IniWatch]` | `menu_sections.cpp`, `menu_core.cpp`, `main_config.cpp` | `[CfgSave]`, `[IniWatch] reloaded` |
| ACEScc clamp 0..6 | `main_config.cpp:2869` | operator 6 persists across restart |

### B. Merge order for the 3 hot files (conflict map, from reconciliation)
1. **`vehiclePipe.cpp`**: material classification → chrome promotion → const upload (fixA → lens).
2. **`VehiclePBR_Modern.hlsl`**: fixA wheel clip + envkeep → specEnvScale hoist → **rebuild stale `resources/cso/VehiclePBR_Modern.cso`**.
3. **`Glass_Vehicle.hlsl`**: light-branch early-return + `glassBase + refl*(reflW*nightDim)`.
4. **`postfx_colourfilter_modern.cpp`**: exposure report is source-of-truth (`kGtaTunedBaseExposure=0.52`, garageDampen gates, peak-hold 250 ms raw band, asym slew 8/0.5) — **do NOT restore 3000 ms / luma latch**.
5. **`Tonemap.hlsli`**: keep hue-preserving PostGrade + sceneLuma comment.
6. **`buildingPipe.cpp`**: keep fixB `!legacy` gate.

## 3. Pending lanes (must land BEFORE build)

| Lane | Report | Status |
|---|---|---|
| Exposure 5am contrast/sat invariance | `exposure-timecycle-align.md` | **done** — gradeLuma daylight gate, cl/Zs 0 + 113/0 |
| Universal specular parity | `universal-specular.md` | **done** — phases 1+2 in tree, 113/0, R1 byte-identity; phase 3 snippet §3a (Glass swap after lens lane) |
| Building/vehicle split | `universal-specular.md` §7 | **done** — 7/7 SHA-256 identical, 113/0, RC untouched; follow-up: `shader_variants.cpp:126` label |
| Fog + native clouds | `fog-cloud-blend.md` | **done** — family split skyCap 0.40 + geo swallow-to-1.0 + skyBot colour + outline pin, 113/0 + cl/Zs 0; watch ridge pines at DoD (F-SkyA fallback if still punching) |
| Vegetation plan | delivered ✅ (`F-Y1/F-Y2/F-G1` execution-ready, `F-SkyA/F-G2` hand-off to fog lane) | **done** — see §3b |
| Vegetation cleanup plan | chat-output (yellow foliage, far pines, grey trees) | running |
| Rear lights + night glass plan | delivered ✅ | **done** — findings below |
| Damaged-yellow raster root plan | delivered ✅ (`§3c`) | **done** — Phase 0 discriminator → Phase 1A/C after receipts |
| **Crash forensics 19:20** | chat-output (faulting module: third-party vs skygfx) | running |
| Program backlog map | delivered ✅ (deduped 12-row table) | done |

### 3a. Rear-lights + night-glass plan (delivered 2027-01-01)
- **Deployed ASI (11:22) predates ALL fixes** — `Glass_Vehicle.cso` = 12-28, log receipts show `c22.w`=material-opacity + `c23.z=0.000` → guard/lens/nightDim absent at runtime. One build closes rows 1/9/10.
- **Night glass (22–05) verified holds**: nightDim=0.090, refl ≤ 0.070/ch additive, ~10× reduction, interior never replaced. **Blow-out windows remain: dusk 19–21 / dawn 05–07** (nightDim 0.27–0.81) and bright-sky nights (luma≥0.556 → nightDim=1).
- **Cap (approved item, `Glass_Vehicle.hlsl:265`, glass branch only, light branch untouched):**
  ```hlsl
  float3 reflAdd = refl * (reflW * nightDim);
  reflAdd = min(reflAdd, lerp(0.12, 1.05, saturate((nightDim - 0.5) * 2.0)));
  float3 color = glassBase + reflAdd;
  ```
  Night cap 0.12, dusk 0.36 (was 0.47), day 1.05 = byte-identical.
- **Residual edits (approved item):** TOD night boost uniform (`vehicle_glass.cpp:224-234`, `nightK = 1 - saturate(Luma(skyTop)*1.8)`, tail ×1.35 / head ×1.25 at night, day byte-identical); uniform tail tint (`veh_shaders.cpp:443-459`, drop era split: force g=0.16 b=0.10); `lenscrack`-rear misclass = capture-first (add bounded `side=` field to a new `[VehLightTod]` line, don't change `[VehLight]` format).
- Lamp coronas = separate path (`CCoronas`, `coronaShield*` only repairs state) — not this fix.

## 3b. Vegetation cleanup plan (delivered 2027-01-01)
- **Premise correction:** fix B IS in the deployed build (VS headroom live); CPU day-cap is a deliberate no-op (`buildingPipe.cpp:944-945` = 0/0, vanilla-parity pin) → VS headroom is the only guard.
- **P1 execution-ready:** F-Y1 prelight ceiling 0.90 (`buildingPBRVS.hlsl:131` + `sphereBuildingVS.hlsl:76` + receipt plumbing `bld_receipts.cpp:911,1273`) — fixes flat white-prelight LOD/bush plates; F-Y2 harmonic headroom on PS composite (`BuildingPBRPS.hlsl:251-337`, mirrors VS law) — fixes unbounded spec+cluster+env yellow clip/flicker. Do NOT re-arm `kBldDayCap*` cuts.
- **P2:** F-G1 TreeAlpha mip-ramped opacity floor + hue restore (`TreeAlpha.hlsl:461-471`, `mipLod>0` gate, near byte-identical) — kills grey/turquoise 30% sky bleed (row 6).
- **Hand-offs to fog lane:** F-SkyA depth-aware sky mask in `HeightFog.hlsl` + `postfx_atmos.cpp` (root cause of far pines punching sky: elevation fade `kSkyFalloff=8` gives +5.7° only 43% fog); F-G2 fog-colour ↔ rendered-sky parity (`postfx_atmos.cpp:589-640`).
- **P3:** F-G3 `[Tree]` dist/mip diagnostic tag before any bind-gate widen.
- Explicitly not done: day-cap re-arm, `postfx_colourfilter_modern.cpp`, TreeAlpha Console path (profile 0).

## 3c. Damaged yellow/purple root plan (delivered 2027-01-01)
- **Evidence:** `[VehSamp] '@hite'` 26× in 50 min (white fallback live-bound, per-MATERIAL not per-TXD — siblings textured same frame); `[VehMissingTex]` 0 = receipt unbuilt; `[TexDbMiss]` cap hides building-side frequency.
- **Root:** NO in-tree free/destroy site (verified) → game-side raw swaps (`SetEditableMaterialsCB` `material->texture = ms_pRemapTexture` w/o refcount) + TXD streaming eviction (`envmap.cpp:478-496` chain) UAF → zeroed reuse = yellow, wrong-object reuse = purple, heap churn = frame flip.
- **Purple P1:** magenta sentinel `(255,0,255)` classified OTHER → kept raw on opaque path (`vehicle_specular.cpp:806-848`) — glass path already fixed this class (`Glass_Vehicle.hlsl:224`).
- **Execution:** Phase 0 = build `[VehMissingTex]` + add flip counter + exempt `no_texture/no_raster` from 32-key cap (`buildingPipe.cpp:406-454`); Phase 1 after receipts: **A** retain-on-bind in `vehDedupeTexture` (`vehicle_state.cpp:626-632`, bounded set, release at shutdown mirroring `texdb_lookup.cpp:456-469`) / **C** sentinel→white (`vehicle_specular.cpp:801-848`, `!legacyFaithful` gate). Do NOT touch `RemapDirt` (SilentPatch), do NOT change keep-carcols for `texture==NULL`, do NOT change white fallback.

## 4. Signed-off decisions
- ACEScc clamp in scope → **already fixed** (§0).
- Sky fixes A/B pending user sign-off: **A)** elevation-fade `fogFracFar` for sky rays (`postfx_atmos.cpp`), **B)** chroma-gate `TINT_STRENGTH *= 0.5` when sky blue (CF tint −35% chroma = biggest desat hop). Both measurable via `[SkyCheck]`.
- Brightness slider must be at **MID 256** for noon identity (user action at runtime).

## 5. Ship sequence (execution order after lanes land)
1. Confirm all lanes delivered; reconcile §2B merge order; apply seam ColourFilter_Modern viewport guard snippet if needed.
2. Preflight: `git status --short` dirty-tree audit (expect ~110 entries; any surprise → stop).
3. `tasklist | grep -i gta_sa` empty → `fast_build.py --check-shaders` **113/0** → per-TU `cl /Zs`: vehiclePipe, vehicle_glass, veh_shaders, postfx_colourfilter_modern, postfx_luminance, postfx_atmos, postfx_fx_passes, buildingPipe, envmap, menu_settings, main_config, postfx_colorcycle, Water_Parallax (n/a), Glass_Vehicle (n/a HLSL).
4. `python tools/fast_build.py --fastest` (≤5 retries) → ASI newer than **2,873,856 B @ 11:22**.
5. Receipts on relaunch: `[VehRefl] envWeight=1.00` ALL #emap, `[VehGlassRoute] reason=paint-alpha`, `[VehPBRConst] path=light`, `[VehMissingTex] hasRaster=`, `[BldBlack] vsLum <1.0`, `[Tonemap]` ACES2.0 identity-at-mid, `[SkyCheck] tint=/delta=`, `[EyeAdapt] dark-only + rates`, `[Contrast]` no 0↔1 flap, `[CfgSave]`, `[IniWatch]`, `[RadComp] fails=0`, wheel holes show scene, no half-res band.
6. DoD clock-sweep vs `docs/reports/tod-evidence-map.md` (00-05 anchor, 05-07 dawn never darker, 12-13 noon peak+blue, 19-24 evening ease, tunnels-only adapt) → ship verdict.
7. Remind user: `Renewed120.asi` still installed (update v0.81→v1.0.1, Nexus mods/3203); `z_SADestruction.asi` already removed ✅.

## 5a. Crash 19:20 verdict (forensics delivered)
- **Unattributed silent termination — NOT a proven skygfx crash.** No SEH/dump/WER/crash-handler fire; last frame 70047 healthy; deployed 11:22 build predates today's dirty-tree edits.
- **Next-occurrence hardening (queued, small):** raise/rotate 16 MB log cap (`diagnostics.cpp:236-275` blinded final 29 min) + recommend WER LocalDumps for `gta_sa.exe`.
- Side-find: Earshot logged 20 NULL-AVs @11:38, same EIP `0x5FBCD41D` (one buggy third-party module) — map module owner later; not the terminal event.
- No skygfx code change indicated from evidence.

## 5b. Crash-proofing plan (user directive @510@: "crash never happens for us ever again — unacceptable, find proper way, add to plan")
Goal: (1) prevent what we can, (2) any future fault is fully attributed within seconds, never again blind.
| # | Item | Mechanism | Owner file |
|---|---|---|---|
| C1 | **Ring log, no hard cap** | replace the 16 MB latch (`diagnostics.cpp:236-275`) with size-triggered rotation (e.g. `skygfx_dbg.log` → `.log.1`) — telemetry never goes silent mid-session | `src/core/diagnostics.cpp` |
| C2 | **Module inventory at session start** | `[Modules]` receipt: every loaded ASI/DLL base+size+timestamp (one line each, throttled) — recurring EIPs like `0x5FBCD41D` map to a module instantly, even when only a third-party logger catches the AV | `src/core/diagnostics.cpp` / crashhandler |
| C3 | **Crash-handler hardening** | audit VEH+UEF+hang-watchdog (`crashhandler.cpp`) against fastfail/`abort`/`TerminateProcess` paths; handler must survive heap corruption (direct `CreateFileA/WriteFile` already — verify); add process-exit hook that writes a final `[EXIT]` line so silent termination always leaves a marker | `src/core/crashhandler.cpp` |
| C4 | **WER LocalDumps for gta_sa.exe** | one-time registry (`HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\gta_sa.exe` → dump folder + `DumpType=2`) — captures TerminateProcess/fastfail our VEH can't see; delivered as a `.reg`/script to the user | deliverable (user machine) |
| C5 | **Third-party attribution** | `Renewed120.asi` → v1.0.1 (Nexus mods/3203, already advised); Earshot 20× NULL-AV module owner identified via C2 on next run; `z_SADestruction.asi` already removed ✅ | user action + C2 |
| C6 | **Watchdog dump on hang** | existing 15 s/20 s hang watchdog (`crashhandler.cpp:731-735`) — verify it produces `skygfx_hang_*.dmp` under the new rotation; keep | verify only |

Validation: `cl /Zs` on edited TUs; forced-fault self-test (debug-only throw) proves `[CRASH]`+dump path; log-rotation test writes past 16 MB and confirms rotation receipt; receipts on next session: `[Modules]` line count, `[EXIT]` on clean quit.

## 5c. Yellow bug — zero tolerance, never again (user directive @510@/@514@)
"The yellow shit bug is unacceptable — find the proper way to fix it. We should never run into that crap; we're not doing that much computation."
**Principle: NO caps to hit.** The yellow class = any additive colour accumulation clipping past 1.0. Caps/gates are the wrong tool (day-cap is a deliberate vanilla-parity no-op at `buildingPipe.cpp:944-945`, so it will never save us — by design). The proper fix is a **structural invariant**: every colour-accumulation path passes through the harmonic headroom law, so clipping is *impossible* rather than *capped*.

| # | Item | Where | Status |
|---|---|---|---|
| Y-A | VS headroom blend (harmonic) | `buildingPBRVS.hlsl:130-146` | ✅ in build (fix B) |
| Y-B | **PS composite headroom** (spec+cluster+env+ibl adds) | `BuildingPBRPS.hlsl:251-337` (F-Y2) | planned P1 — kills the flicker on bark/bush/LOD veg |
| Y-C | **Prelight ceiling 0.90** (degenerate `pre=1.0` → flat plate) | `buildingPBRVS.hlsl:131` + `sphereBuildingVS.hlsl:76` (F-Y1) | planned P1 |
| Y-D | **Shared headroom helper** in `PBRSharedPS.hlsl`/`SpecCommon.hlsl` so ANY future path (new effects, vehicle twin `VehiclePBR_Modern.hlsl:824-829`, glass additions) inherits the law automatically — no bridge, no per-path re-derivation | common includes | planned with Y-B — this is the "never again" mechanism |
| Y-E | Receipt proof: throttled `[VegClip]` fires if `any(add > head)` post-fix should read 0 hits; `[BldBlack] vsLum < 1.0000`; visual = no `R≈G, B<0.4·G` cluster at ANY hour (noon/dusk/night/dawn) | receipts | validation gate |
| Y-F | Day-cap stays OFF (0/0) — never re-arm `kBldDayCap*` (fixB §5.4 crushed-ambient side effect); yellow is prevented upstream, not compensated downstream | `buildingPipe.cpp:944-945` | invariant |

**Definition of done:** yellow impossible by construction (headroom is a property of the shared helper, not a tuned threshold), zero `[VegClip]` hits across the DoD clock-sweep, night/legacyFaithful byte-identical (all new binds gated `pre>0.90` / non-clipped regime).

## 7. Componentization program (user directive @543@ — architecture design in flight, `ses_d2e74bebaffe0a4iPPMadNQRIS`)
- **Vegetation module:** proper `vegetation.cpp` owning all veg control; bend simulated from plant ROOT + leaf EDGE alpha-cutout geometry (no external bend-data dependency); sub-components: shared **bark shader** (better detail for all trees), leaf/cutout shader (TreeAlpha evolution), bend sim, LOD/distance.
- **Character componentization:** skin / body parts / hair / lips / eyes separated — each independently improvable in future.
- **Unified specular contract:** every sub-system talks to `SpecCommon.hlsl` (`SpecLobe`/`HeadroomAdd`) — no bridges, no duplicated lobe math (roads already good GGX with edge speculars inherited from vehicles).
- **PBR base pool expansion:** enumerate material groups (texture naming/TacClass/texdb), cull a PBR base pool per group, amend **group by group**, then individually tailor Rockstar-shipped broken/outlier assets.
- Constraints honored: SM3.0, verified register map, RW3.6 wrappers, night look, legacyFaithful byte-identical, frozen receipts, no SilentPatch territory.
- Deliverable: phased roadmap (per-phase scope/files/validation/risk, independently shippable) — lands in this report on completion.

### 7a. Design delivered (2027-01-01, planner-mimo-pro)
- **Vegetation module (`src/render/vegetation.{h,cpp}`):** single veg owner (wind/bend, role classification {BARK, LEAF_CUTOUT, CARD, BILLBOARD_LOD, GRASS/PROC}, TreeAlpha bind, day-cap decision as pure `Veg_DayLightScale`, receipts); `buildingPipe` delegates; `treeWind` folds in. Bark = existing BuildingPBRPS + SpecCommon with a bark material preset (no new PS entry needed).
- **Bend sim (no data files):** root pivot = object-base z==0 (existing) or atomic AABB min-Z; leaf-edge flutter via **CPU-baked edge weight from diffuse-alpha contour** (UV→nearest alpha≤ref texel distance) written into a split vertex channel; fallback = existing RAGE/CE prelight channel decode. VS keeps `VegMainBendLengthPreserving` (trunk) + `VegCeDetailBend` (edge).
- **Characters:** `chars_material.{h,cpp}` classifier from material texture names (`head/face/hand/skin`→SKIN, `hair`→HAIR, `eye/iris`→EYES, `lip/mouth`→LIPS) + body-part slot fallback; per-class policy via existing contract/texture/ambient execution; SkinPBR revival (`IDR_SKINPBR`, currently commented loader) behind a gate in P7 — wrap diffuse + low-F0 dielectric + `SpecLobe`; hair anisotropic-ish, eyes cornea lobe, lips wet gloss, cloth matte — ALL through SpecCommon.
- **Material-group PBR expansion:** `PbrMatParams` group table keyed (domain × class × surfaceType/TAC) → resolver feeds `pipeUploadPBR` + SpecMaterial; rollout G1 buildings → G2 vehicles → G3 veg → G4 peds → G5 decals/outliers. **Outlier registry** = append-only texdb material record (`pbrOverrideId`) preferred, INI `[PbrMatOverride]` fallback; applied after group default, before upload; `[MatResolve]` receipt.
- **Roadmap P0–P8:** P0 spec baseline (no-op) → P1 veg extraction (identity move, receipt-frozen) → P2 bark/leaf role split → P3 root+edge bend → P4 material resolver + overrides → P5 vehicle resolver alignment (+glass/rubber SpecCommon migration, coords phase-3) → P6 char classifier/routing → P7 SkinPBR/hair/eye/lip entries → P8 outlier registry + group rollout. Veg chain P0-P3 parallel with P6 after P0; all phases SM3.0/no new regs/legacyFaithful byte-identical/frozen receipts/`pipeUploadPBR` only.
- **Conflicts registered:** don't re-merge building/vehicle split; don't touch Glass_Vehicle before phase-3 coordination; preserve landed yellow-P1 formulas (HeadroomAdd, 0.90 ceil, 0/0 day-cap, bld_receipts mirror); avoid postfx/tonemap/water in-flight scopes; `pipeline_veg.h` c23 stays unallocated; receipt names frozen.

## 6. Queued backlog (AFTER ship — registered, not lost)

- Distance trees: `TreeAlpha.hlsl:396` opacity-floor (exact patch in `yellow-decals-teals-recon.md` §5.1) — separate A/B from fixB build.
- Native cloud white-outlines: new sub-item (`cloud-system.md` doesn't cover it).
- Cutscene-dark evidence capture lane (genuine orphan).
- D4 mass-field removal (65 Config fields) → joint menu-lane commit only.
- gap-closure A/B/C, vehicle-scaffold §9, decal stage-0 + BulletWorks, radiosity 4→2 (user decision), Renewed120 delivery.
- Docs hygiene: register Jan-1 reports in MASTER-TODO §1 + INDEX router; retire or refresh `docs/plans/next-lanes.md` (stale 12-26); commit debt (127 dirty, last commit 870acce).

---
*Fix type: final-fixes approval report | Duration: session | Files: docs/reports/final-fixes-approval.md*
