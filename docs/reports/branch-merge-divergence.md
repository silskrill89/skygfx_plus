# Branch merge divergence report — `expIV-work` ↔ `upstream/experimental`

Date: 2027-01-01 · Merge base: `dcf34a2` ("slopppppppppppppppppppp", 287-file flat-tree checkpoint)
Ours: `expIV-work` @ `e44dd34` (123 commits since base = 93 shared-subject + 30 unique)
Theirs: `upstream/experimental` @ `25040bb` + `4d3fdc0` (94 commits = 93 shared-subject + 1 unique)
Merge branch: `merge-expIV-experimental` · Merge commit: `f18ea23`
Worktree: `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\merge_wt`

**Headline finding:** the two lineages share 93 same-subject commits *re-created as
different hashes* (parallel/cherry-picked history). At the checkpoint pair
(`18f5303`↔`25040bb`) the trees differ in only **16 files, all in the ours-superset
direction** (weather module, `hooks.h`, `diagnostics.h` delta, README, `external/injector/*`).
Theirs' only post-checkpoint commit `4d3fdc0` (8 files: 6 docs/reports + 2 test-build)
is **byte-identical** to ours' copies (cross-pollinated). Therefore the entire
content divergence = **our 30 unique commits** (Dec 25-28 remaster + 2027-01-01 wave)
plus **53 files our `870acce` wave deleted** that theirs still carries. The merge
restored all of the latter as files.

---

## §1 Side-by-side feature table

| Feature / subsystem | Ours (`expIV-work`) | Theirs (`upstream/experimental`) | Status |
|---|---|---|---|
| `src/race/` R01–R28 + `race_packs/` + `tools/race/` | present (11.5k LOC + packs) | absent | **OURS-ONLY** |
| `src/world/` MCLA W01–W13 + `asset_packs/` | present | absent | **OURS-ONLY** |
| Shader split `SpecCommon` / `PBRSharedPS` / `BuildingPBRPS` | 4/4/7 files reference | 0 | **OURS-ONLY** |
| `VignetteCommon` | 9 files | 0 | **OURS-ONLY** |
| ACES 2.0 alignment (`aces2`) | 6 files | 0 | **OURS-ONLY** |
| Darkening-kill work (`darkening` refs) | 28 files | 1 | **OURS-ONLY** (docs identical, code ours) |
| `external/injector/*`, `src/core/weather.*`, `src/core/hooks.h` | present since early chain | absent | **OURS-ONLY** (present at checkpoint pair) |
| postfx architecture | 41-file split (`postfx_*.cpp`) | 1× 4689-line `postfx.cpp` monolith | **DIVERGENT → ours chosen** (features present in split: SSAO overhaul, velocity, GodRays, HeightFog, temporal, SMAA) |
| Discovered: `docs/reports/*` (darkening, vignette, vehicle-lamp, tod-evidence, crash-145118, KNOWN-ISSUES) + `test-build/*` | present | present (`4d3fdc0`) | **SHARED, byte-identical** |
| `test-build/` (ASI + clean config) | present (`e44dd34`) | present (`4d3fdc0`) | **SHARED, identical key files** |
| Dismemberment / ragdoll (`dismember.*`, `ragdoll*.cpp/h`, `ragdoll_death.*`) | **deleted by our `870acce`** | present & wired (`Ragdoll_Init` in main.cpp) | **THEIRS-ONLY at HEAD → files restored by merge, UNWIRED (ours chosen for main.cpp)** |
| Standalone `src/render/SMAA.cpp/h` | deleted by `870acce` (ours uses `postfx_smaa*.cpp` split) | present, wired (`SMAATryInitRasters`) | **THEIRS-ONLY file → restored, dormant; ours' split is active SMAA** |
| Legacy mode files (`ps2_mode`, `xbox_mode`, `iv_mode`, `mobile`, `custom_mode`, `pc_patched_mode`), `menu_inject`, `skygfx_bridge`, `test.cpp` | deleted by `870acce` | present (menu_inject_init commented out even on theirs) | **THEIRS-ONLY files → restored, dormant** |
| `rw/normalmap_plugin.cpp` (SDK rwnormal variant), `rw/HLSL_hook.*` | deleted by `870acce` (ours keeps `rw/normalmap.cpp`) | present | **THEIRS-ONLY files → restored, dormant** |
| `depthhook` | present & wired | present | **SHARED** |
| Config-reader consolidation + INI fixes + deploy ritual | `c270294` | `7885a98` (same subject) | **SHARED** (both chains) |
| 33 RW-compliance fixes | `b78a72a` | `8729379` (same subject) | **SHARED** |
| Forward+ `CPointLights` extraction + debug toggle | `4f34628` (16 files ref) | `da06294` (1 file ref) | **SHARED** (both chains) |
| Velocity buffer / GodRays / HeightFog / SSAO overhaul | `d1f0761` + `postfx_ssao_overhaul.cpp` etc. | `fba0216` (same subject) | **SHARED** |
| sRGB linearization, CryEngine BRDF (`brdfLibrary.h`), CJ skin depth | `535cde7`/`f09e50a`/`e04c306` | `09970d8`/`1b090a1`/`57fe87d` (same subjects) | **SHARED** |
| Normalmap crash fixes (`enableNormalMaps` gate etc.) | `547de74`/`a2ca643` | `114d1d6`/`1b48604` (same subjects) | **SHARED** |
| Vehicle PBR/glass tuning wave (env gloss, clearcoat, shininess, view-vector fix) | 30-commit unique tuning wave | checkpoint state only | **OURS-ONLY evolution → ours chosen** |
| Tonemap: frame-adaptive CryEngine exposure | `191dbe7` etc. | checkpoint filmic state | **OURS-ONLY evolution → ours chosen** |
| Legacy shaders: `GTAIV_ps20`, `SSAO_ps20*`, ps2/xbox/mobile VS, `CarPaintNoise`, `PerlinNoise`, `SubsurfaceScattering`, `PBR_Lighting`, `EdgeTessellation` | deleted by `870acce` | present | **THEIRS-ONLY files → restored, dormant** |
| Legacy `envCar`/`GTAIVBuilding` shaders + cso | present (restored by our `24d911a`) | deleted by theirs | **OURS-ONLY at HEAD → ours kept (UD resolution)** |

Commit-count note: ours 123 / theirs 94 since base; 93 subjects shared (different hashes);
ours-unique 30 (PBR tuning → Dec 25-28 remaster `870acce` → 2027-01-01 `e44dd34`);
theirs-unique 1 (`4d3fdc0`).

---

## §2 WHAT WOULD BE CUT (naive take-one-side)

### A. Naive "keep ours only" (drop theirs) — 50 files + wiring would be deleted

1. **Dismemberment/ragdoll** (5): `src/extras/dismember.cpp`, `dismember.h`,
   `src/entities/ragdoll.cpp`, `src/entities/Ragdoll.h`, `src/extras/ragdoll_death.cpp/.h`
   (+ theirs' `Ragdoll_Init()` call at theirs' `main.cpp:2290`, not present in ours' main.cpp).
2. **Standalone SMAA** (2): `src/render/SMAA.cpp`, `SMAA.h` (+ `SMAATryInitRasters()`
   call theirs' `main.cpp:868`; ours wires SMAA through `postfx_smaa*.cpp` instead).
3. **Legacy mode/menu architecture** (10): `src/render/ps2_mode.cpp`, `xbox_mode.cpp`,
   `iv_mode.cpp`, `mobile.cpp`, `custom_mode.cpp`, `pc_patched_mode.cpp`,
   `src/core/menu_inject.cpp/.h`, `src/core/test.cpp`, `src/extras/skygfx_bridge.cpp`.
4. **RW/normalmap alternates** (4): `src/rw/normalmap_plugin.cpp`, `src/rw/HLSL_hook.cpp/.h`.
5. **Plants/grass system** (4): `src/render/PC_PlantsMgr.cpp/.h`,
   `PC_PlantsMgr_overlay.cpp`, `src/render/EdgeDetection.h`.
6. **Legacy shaders** (19): `shaders/ps/GTAIV_ps20.hlsl`, `SSAO_ps20.hlsl`,
   `SSAO_ps20_depthonly.hlsl`, `PBR_Lighting.hlsl`, `mobile/mobileVehiclePS.hlsl`,
   `shaders/vs/EdgeTessellationVS.hlsl`, `vs/mobile/mobileBuildingVS.hlsl`,
   `vs/mobile/mobileVehicleVS.hlsl`, `vs/ps2/neoVehiclePass1VS.hlsl`, `neoVehiclePass2VS.hlsl`,
   `ps2BuildingFxVS.hlsl`, `ps2BuildingSSSVS.hlsl`, `ps2BuildingVS.hlsl`, `ps2BuildingWindVS.hlsl`,
   `vs/xbox/xboxBuildingVS.hlsl`, `xboxBuildingWindVS.hlsl`,
   `shaders/include/CarPaintNoise.hlsl`, `PerlinNoise.hlsl`, `SubsurfaceScattering.hlsl`.
7. **Legacy cso binaries** (6): `resources/cso/EdgeTessellationVS.cso`, `GTAIV_ps20.cso`,
   `SSAO_ps20.cso`, `SSAO_ps20_depthonly.cso`, `SSAO_ps20_simple.cso`,
   `simpleStochasticPS.cso`.
8. **Theirs-only code deltas inside conflicted files** (ours chosen, theirs' bits lost):
   - `src/rw/gta.cpp`: 7 WRAPPER declarations (`CGeneral::GetATanOfXY`,
     `RpMaterialSetStreamRightsCallBack`, `DNInstance`,
     `CCustomCarEnvMapPipeline__CustomPipeAtomicSetup`, `gtaGetPipelineID`, `GTAfree`,
     `RpHAnimHierarchyGetNodeMatrix`/`RpHAnimFrameGetHierarchy`) + alternate EAXJMP
     address set (see §4.2) + theirs' `ambientColors` global + menu-manager addrs
     `0xBA67AC/0xBA6780` (ours `0xBA67A4/0xBA6784`).
   - `resources/Resource.rc` + `resource.h`: theirs' `IDR_GTAIVPS` row, `IDR_DEPTHPREPASSPS`
     define, PipeChain per-pass rows, `SSAO_ps20.cso` embedding (ours embeds fixed `SSAO.cso`).
   - `src/render/postfx.cpp`: theirs' 4689-line monolith (superseded by ours' 41-file split —
     features carried, but theirs' exact monolith text is not preserved).
   - `tools/fast_build.py`: ~31 theirs-only lines; `readme.md`: 1 theirs-only line;
     `.gitignore`: theirs lacked our 2026-12-31 hygiene entries (ours superset here).
   - `src/core/main.cpp` theirs-side: ragdoll/SMAA wiring + theirs' RenderScene structure
     (`5e4ca44`/`cb822d2` refactor lineage) — ours' structure chosen.

### B. Naive "keep theirs only" (drop ours) — ~1468 files / +347k lines would be deleted

- `docs/` **864 files** (all `docs/reports/*` forensics/artifacts, obsidian sweep, plans)
- `src/` **297 files**: entire `src/race/`, `src/world/`, the 41-file `postfx_*` split,
  ours' rewrites of `buildingPipe.cpp` (+5256 ours-only lines), `vehiclePipe.cpp` (+4637),
  `debugmenu_ui.cpp` (+1941), `envmap.cpp` (+1384), `diagnostics.cpp` (+2490),
  `main.cpp` (+530 ours-only), `pipelinecommon.cpp`, `waterPipe`, `neo*`, `chars`, `extras/*`
- `shaders/` **115 files**: ours' `VehiclePBR_Modern.hlsl` rewrite (+798 ours-only lines),
  `PBR_Common`, `buildingPBRVS`, SSAO/GodRays/HeightFog current versions, all CSO rebuilds
- `race_packs/` 57, `asset_packs/` 36, `resources/cso/` 48, `tools/` 25, `external/` 12
- Root/build: our `build/skygfx.vcxproj` (hand-maintained), premake decoy, `fast_build.py` (+239),
  verified `gta.cpp` addresses, ACES/Vignette/SpecCommon/PBRSharedPS/BuildingPBRPS,
  `src/core/weather.*`, `hooks.h`, `external/injector/`
- `test-build/` variant (ours' copy differs only where ours evolved; key files identical)

---

## §3 Merge result + conflict decisions

Merge ran clean except **171 conflicts**: 131 add/add (AA), 25 both-modified (UU),
9 deleted-by-us (DU), 5 deleted-by-them (UD), 1 both-deleted (DD). 213 files auto-merged.
Policy applied per dispatch: prefer **ours (tested 2027-01-01 wave)** for genuine
either/or, **preserve theirs where semantically possible** (DU kept, theirs' unique
files auto-merged in), record every cut.

### Resolution summary

| Class | Count | Chosen | Lost (theirs' side) | Restore path |
|---|---|---|---|---|
| AA/UU content conflicts → ours | 161 | ours | per-file theirs' deltas listed in §2.A.8 + category rows below | `git show upstream/experimental:<path>` or `git checkout <theirs-sha> -- <path>` |
| DU (we deleted, they modified) → theirs kept | 9 | **theirs** (files preserved, dormant) | nothing cut — files restored | n/a (already kept) |
| UD (they deleted, we kept) → ours | 5 | ours (legacy `envCar`/`GTAIVBuilding` set) | theirs' cleanup of these 5 files | `git rm` if cleanup wanted |
| DD both deleted → stays deleted | 1 | deleted | — | `git checkout dcf34a2 -- src/PC_GrassRenderer.h` |
| Marker-corrupt blobs → ours' clean copy | 2 | ours | theirs' variant (corrupt anyway) | see §4.7 |

**DU files kept from theirs:** `resources/cso/simpleStochasticPS.cso`,
`shaders/ps/GTAIV_ps20.hlsl`, `shaders/ps/SSAO_ps20.hlsl`,
`src/render/EdgeDetection.h`, `src/render/PC_PlantsMgr.cpp/.h`,
`src/render/PC_PlantsMgr_overlay.cpp`, `src/rw/HLSL_hook.cpp/.h` — all unreferenced by
ours' `build/skygfx.vcxproj` (dead but restorable).

**UD files kept from ours:** `resources/cso/envCarPS.cso`, `envCarVS.cso`,
`shaders/ps/envCarPS.hlsl`, `shaders/vs/envCarVS.hlsl`, `shaders/vs/GTAIVBuilding_vs.hlsl`.

### Per-category decisions (all → ours unless noted)

| Group | Files | Ours had | Theirs had | Chosen | What theirs loses | Restore |
|---|---|---|---|---|---|---|
| Docs & root (`AGENTS.md`, `FUTURE_FEATURES.md`, `TODO.md`, `WORKFLOW_PLAN.md`, `readme.md`, `backup_original/src/PC_GrassRenderer.h`, 22 `docs/*.md`, `docs/compose/…`, `docs/plans/2026-08-01-remaining-roadmap.md`, `docs/superpowers/…smaa-crash-fix.md`) | 28 | current doc set (Dec-Jan sweep) | checkpoint doc set | ours | readme +1 line, checkpoint doc wording | `git show 25040bb:<path>` |
| Build & resources (`.gitignore`, `build/skygfx.vcxproj`, `premake5.lua`, `resources/Resource.rc`, `resource.h`, `tools/fast_build.py`, `fix_build.py`) | 7 | hand-maintained vcxproj; premake DECOY warning; `fast_build.py` 239-line evolution; rc embeds fixed `SSAO.cso` + frozen-prebuilt notes; gitignore 2026-12-31 hygiene | generated-era vcxproj; plain premake; `fast_build.py` −239 lines; rc rows `IDR_GTAIVPS`/`SSAO_ps20.cso`; fix_build −3 | ours (tested build path) | 31 fast_build lines, `IDR_GTAIVPS` row, `IDR_DEPTHPREPASSPS`, PipeChain per-pass rc rows | re-add rc rows + rebuild cso if GTAIV/ps20 paths re-enabled |
| CSO binaries (38 `resources/cso/*` + `shaders/vs/GTAIVBuilding_vs.cso`) | 39 | CSOs compiled from our current HLSL (Jan wave) | checkpoint CSOs | ours | checkpoint binary variants | re-run `fast_build --shaders` from theirs' HLSL |
| Shaders (51 `.hlsl/.hlsli`) — incl. `VehiclePBR_Modern`, `PBR_Common`, `SSAO*`, `GodRays`, `HeightFog`, `TonemapPass`, `buildingPBRVS`, `vehiclePipeVS`, `Glass_Vehicle`, `SMAA_*`, `envCar*`, `GTAIV_ps20` (DU→theirs) | 51 | Jan-wave rewrites (GGX/CryEngine BRDF, register layout per AGENTS) | checkpoint text (e.g. VehiclePBR −798/+353 vs ours) | ours (per-file) | theirs' checkpoint-era lines our rewrite dropped (353 in VehiclePBR_Modern, 114 in PBR_Common, 105 GodRays, 146 SSAO, …) | `git diff e44dd34 25040bb -- <path>` to audit dropped lines |
| Core (`main.cpp`, `debugmenu_ui.cpp`, `diagnostics.cpp`, `presets.cpp`) | 4 | Jan-wave wiring, debug menu evolution, watchdog/ring, presets | checkpoint + theirs' ragdoll/SMAA init calls | ours | ragdoll/SMAA wiring (§4.1) | port theirs' `main.cpp:865-868,2290` calls |
| Entities/extras (`chars.cpp/.h`, `brdfLibrary.h`, `texdb`, `veh_shaders`, `vehicles`, `wheels`) | 8 | CJ/SSS/material-depth evolutions | checkpoint | ours | checkpoint lines | `git show 25040bb:<path>` |
| Render (`buildingPipe`, `vehiclePipe`, `postfx`, `postfx.h`, `forwardplus`, `envmap`, `pipelinecommon`, `depthhook`, `neo*`, `waterPipe`, `GrassSystem`, `PC_GrassRenderer.*`) | 16 | refactors + tested wave (see §2.B deltas) | checkpoint monolith/text | ours | checkpoint-only lines (411 buildingPipe, 940 vehiclePipe, 4548 in postfx monolith — superseded by split, 388 forwardplus, 1384 envmap) | per-file `git diff e44dd34 25040bb -- <path>` |
| RW (`gta.cpp/.h`, `skygfx.h`, `MemoryMgr.h`, `defaultFuncs`, `extendedplg`, `normalmap`, `normmap_stubs`, `pipeplg`) | 9 | disasm-verified EAXJMP set, ST4/AN6 fixes, lock-safe throttle, superset `skygfx.h` (+1014/−100) | alternate addresses + 7 extra WRAPPERs | ours | §2.A.8 gta.cpp list | see §4.2 |
| PC_GrassRenderer.h (flat) | 1 | deleted (moved to `render/`) | deleted | deleted | — | `git checkout dcf34a2 -- src/PC_GrassRenderer.h` |

### Post-merge net effect

`git diff e44dd34..f18ea23` = **50 files, +11228 lines, 0 deletions** — i.e. the merge
tree is exactly ours' tested tree **plus** every file our `870acce` wave had deleted.
All of theirs' unique *content* that differs from ours' HEAD is restored; theirs'
`4d3fdc0` contributed 0 net lines (byte-identical copies already ours').

Marker scan after resolution: clean (`^<{7}` nowhere in index; ours' tree never had
markers; theirs' tree has exactly one corrupt file — §4.7).

---

## §4 Divergences the user must decide (numbered, with recommendation)

1. **Ragdoll/dismember restored but UNWIRED.** Files are back (from theirs) but ours'
   `main.cpp` (chosen) never calls `Ragdoll_Init()` and ours' `vcxproj` doesn't compile
   them; they also need the untracked `third_party/bullet/` dependency (gitignored on
   both sides). → **Recommendation: keep dormant for this merge** (the tested 2027-01-01
   wave ran without them); decide re-wiring as a separate task with a real build + game
   test. Restore path if wiring: port theirs' `main.cpp` call sites + add 4 files to
   `build/skygfx.vcxproj`.
2. **`src/rw/gta.cpp` EAXJMP address set is a genuine either/or** (both cannot coexist):
   `RpClumpStreamRead` ours `0x74B420` (SI5-disasm-verified comment) vs theirs `0x748A10`;
   `RpClumpDestroy` `0x748C50` vs `0x74A310`; `RpClumpForAllAtomics` `0x748E90` vs `0x749B70`;
   `_rxPipelineDestroy` `0x805820` vs `0x76534D`; `RpSkinGeometryGetSkin` `0x7C7550` vs
   `0x7C77A0`; `CMenuManager` `0xBA67A4/0xBA6784` vs `0xBA67AC/0xBA6780`. →
   **Recommendation: ours (documented disasm verification), chosen;** verify the 3
   `RpClump*` pairs by disassembly before shipping (same open item the earlier
   C-vs-E lane raised). Theirs' 7 extra WRAPPERs are absent — re-add only if §4.1
   (or another feature) needs them.
3. **Legacy mode files** (`ps2_mode`, `xbox_mode`, `iv_mode`, `mobile`, `custom_mode`,
   `pc_patched_mode`) + `menu_inject` + `skygfx_bridge` are back but dormant (not in
   vcxproj; even theirs had `menu_inject_init()` commented out). → **Recommendation:
   keep dormant;** audit whether the `PIPELINE_*` switch in ours' `main.cpp` should ever
   route to them; otherwise formally drop in a follow-up "prune dormant" commit so the
   question is settled, not silent (our `870acce` deleted them *silently* — commit
   message says only "fixes, ACES 2.0, AF, MCLA docs").
4. **Dual SMAA implementations.** Ours: active `postfx_smaa*.cpp` split with Jan-wave
   SEH guards (`0x7F9ECB` crash class). Theirs: standalone `SMAA.cpp/h` (restored,
   dormant) + `SMAATryInitRasters()` wiring. → **Recommendation: ours stays the
   implementation;** keep theirs' file dormant until a parity audit, then either port
   anything ours' split lacks or delete theirs' copy deliberately.
5. **Legacy shader set restored** (`GTAIV_ps20`, `SSAO_ps20*`, ps2/xbox/mobile VS,
   `CarPaintNoise`/`PerlinNoise`/`SubsurfaceScattering`/`PBR_Lighting`/`EdgeTessellation`)
   is now on disk but **unreferenced** by ours' `Resource.rc`/`vcxproj` (dead). →
   **Recommendation: keep for now** (zero cost, easy restore path); if the GTAIV/ps20
   pipes are re-enabled, re-add the rc rows (§3 build row) and rebuild those CSOs.
6. **Ours' `870acce` cut 53 files without saying so.** The Dec 25-28 remaster wave is
   the tested baseline, but its commit message doesn't mention feature removal. →
   **Recommendation: record this in `docs/reports/EXPERIMENTAL-KNOWN-ISSUES.md`**
   (merge re-added the files; wiring decisions = §4.1/4.3/4.4) so the cut is visible,
   not archaeology.
7. **Theirs' tree contains a committed conflict-marker file**: `shaders/ps/SMAA.hlsli`
   on `upstream/experimental` has literal `<<<<<<< HEAD` / `>>>>>>> master` blocks
   (botched merge upstream; the two sides differ only in an ASCII-art dash glyph).
   The merge also produced one marker-bearing blob for
   `backup_original/src/PC_GrassRenderer.h`; both were restored to ours' clean content.
   → **Recommendation: fix/flag upstream**; never take theirs' blob for these two paths.
8. **No build or shader compile was run in this lane** (no deploy rules; `cl /Zs` and
   `fast_build --shaders` skipped to stay read-only-safe per dispatch). →
   **Recommendation: before any push**, run `python tools/fast_build.py --shaders` and a
   full build **in a lane allowed to build** (must not touch `E:\games`), then boot-test.
9. **postfx monolith-vs-split parity audit.** Ours' 41-file split carries the shared
   features by subject (SSAO overhaul, velocity, GodRays, HeightFog present), but theirs'
   monolith had 4548 lines ours' split text doesn't contain (superset check not done
   line-by-line). → **Recommendation: spot-audit** `git diff 25040bb:<monolith>` against
   the split for any dropped pass; low risk since both descend from the same checkpoint
   and our wave was tested.
10. **`src/core/weather.*`, `hooks.h`, `external/injector/` exist only in ours' chain**
    (present at the checkpoint pair, absent on theirs). → **No action**; theirs' chain
    evidently handles weather/hooks elsewhere — note only if theirs-only files (restored)
    start referencing them.

---

## §5 Recommended ship plan (nothing cut)

1. **Review** branch `merge-expIV-experimental` @ `f18ea23` in
   `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\merge_wt` (this report is its last
   commit). No push from this lane — orchestrator review first.
2. **Validate build** in a build-allowed lane: `python tools/fast_build.py --shaders`
   then full MSBuild; expect zero references to dormant files (they are not in
   `skygfx.vcxproj`), so the tested build should behave identically to `e44dd34` plus
   nothing — this is the point of the "ours" policy.
3. **Decide §4.1/4.3/4.4** (wire vs formally prune the restored theirs-only features).
   Either choice is non-destructive: files are in git history at `25040bb` regardless.
4. **Game test** (own lane, no auto-deploy): boot, SMAA/SSAO/tonemap/vehicle-PBR checks,
   race + MCLA content (ours-only features), legacy envCar pipes.
5. **Update known-issues** (`docs/reports/EXPERIMENTAL-KNOWN-ISSUES.md`) with §4.6 note
   and §4.2 address-verification status.
6. **Push/tag** only after 2–4 pass — per orchestrator, not this lane.
7. **Leave untouched**: `lineage-merge` worktree (its 4 `docs/plans/merge-report-*.md`
   concern a *different* counterpart — `E:/dev(dave)/skygfx_plus_expIV` @ `e46be5d`, a
   third lineage descending from our `18f5303` with ~280 unique commits; its 12
   uncommitted E-seeded file edits are NOT inputs to this merge and were not used) and
   `upload_wt` (`experimental-upload` @ `4d3fdc0`).

---

Fix type: branch merge reconciliation | Duration: ~35 min | Files: 171 conflicts resolved (161 ours, 9 theirs, 5 ours, 1 deleted, 2 marker-repaired), 50 theirs-only files restored, +11228 lines, 1 report
