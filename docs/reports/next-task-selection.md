# SkyGFX Plus — Next Task Selection (Docs-Only Lane)

## Objective
Rank the 10 highest-impact remaining code rows, include a dependency graph, suggest the next dispatch wave, flag rows blocked by in-flight lanes, and carry a leak/refcount/fault-cleanup hardening-pass brief.

## Findings

### Top 10 Highest-Impact Remaining Code Rows (Ranked by Impact)

1. **BLACK-MASS** (visual class #1, ~60 captures)  
   - *Files:* `src/render/buildingPipe.cpp` (`[BldBlack]`), `src/render/statecontract.cpp` (`SP_ShadowVolume`)  
   - *Evidence:* `docs/reports/issue-ranking.md` §2 #1; `docs/reports/black-mass-consolidation.md`  
   - *Impact:* Decides (a) building material zero-output vs (b) opaque stencil volume in one discriminator run; blocks all other black-mass follow-ups.

2. **SHADOW-VOLUME** (visual class #2, ~40 candidate captures)  
   - *Files:* `src/render/shadowContract.cpp` (`StencilPass_hook`), `src/render/statecontract.cpp` (`SP_ShadowVolume`)  
   - *Evidence:* `docs/reports/issue-ranking.md` §2 #2; `[SV-IN] cfg=1 active=0 entered=0`  
   - *Impact:* Stencil span never enters today; making it enter applies the shadow-volume profile and resolves the giant flat mass.

3. **SHADOW-DECAL** (visual class #3, ~30 captures)  
   - *Files:* `src/render/statecontract.cpp` (`SP_ShadowDecal`), `src/render/shadowContract.cpp` (`ShadowContract_CompositeDecalColor`), `src/render/shadows.cpp` (`Shadows_DecalOpacity`)  
   - *Evidence:* `docs/reports/issue-ranking.md` §2 #3; `shadow-bias-model.md`  
   - *Impact:* Vehicle shadow skirt drawn opaque; hooking callee `0x708300` at entry (call-site independent) fixes the hard slabs.

4. **NIGHT-CRUSH** (visual class #4, ~25 captures)  
   - *Files:* `src/render/pipelinecommon.cpp` (`RaiseAmbientToVanillaAtNight`, `kNightAmbientFloor`)  
   - *Evidence:* `docs/reports/issue-ranking.md` §2 #4; PBR ambient 0.202 vs game `pAmbient` 0.306 at dawn  
   - *Impact:* Whole-frame near-black at night/dawn; concrete one-line change (drop early-out, max against `GameAmbientThisFrame()`).

5. **PED-WHITE** (visual class #5, ~22 captures + 14 in pedwhite-master)  
   - *Files:* `src/entities/chars_texture.cpp` (`chars_PedStage0Resync`), `src/entities/chars_render.cpp`  
   - *Evidence:* `docs/reports/issue-ranking.md` §2 #5; 9 patches applied yet peds still white  
   - *Impact:* Per-material bind invariant gap (U9); re-run resync after the bind loop, with `pedTexResync=0` A/B.

6. **SKY-STATE** (visual class #6, ~8 captures)  
   - *Files:* `src/render/envmap.cpp` (`SkyDrawStateSave/Restore`, `CClouds__RenderSkyPolys`), `src/render/depthPrepass.cpp`  
   - *Evidence:* `docs/reports/issue-ranking.md` §2 #6  
   - *Impact:* Sky drawn black / stale sub-rect; foreign DS leak hypothesis confirmed by one dump.

7. **VEH-PAINT** (visual class #7, ~30 captures)  
   - *Files:* `src/render/vehiclePipe.cpp` (`vehiclePipe_setupMaterial`, prelight floor), `src/extras/veh_shaders.cpp` (glass)  
   - *Evidence:* `docs/reports/issue-ranking.md` §2 #7; `docs/plans/vehicle-parity-deltas.md`  
   - *Impact:* Vehicle body/glass black, flat paint; clamp `vehPrelightFallback >= 0.15` in the IV branch.

8. **CORONA-HALO** (visual class #8, ~30 captures)  
   - *Files:* `src/render/coronaShield.cpp` (point-light window), `src/core/main.cpp` (colour wrapper)  
   - *Evidence:* `docs/reports/issue-ranking.md` §2 #8; 56 flat quads in one frame  
   - *Impact:* Bind a soft radial alpha texture if `s0` raster is null/1x1; blend-side repairs already proven not the lever.

9. **WATER** (visual class #9, ~14 captures)  
   - *Files:* `shaders/ps/Water_Parallax.hlsl`, `src/render/waterPipe.cpp`  
   - *Evidence:* `docs/reports/issue-ranking.md` §2 #9  
   - *Impact:* Depth-copy validity + reflection mix log decides upload fix before colour/tile work.

10. **TEXDB-MISS** (visual class #10, ~13 captures)  
    - *Files:* `src/render/buildingPipe.cpp` (`bldSetTexture`), `src/extras/texdb.cpp`  
    - *Evidence:* `docs/reports/issue-ranking.md` §2 #10; `docs/reports/texdb-miss-audit.md`  
    - *Impact:* Neutral textured fallback on texdb miss; per-material log once per distinct material.

### Dependency Graph (Simplified)

```
[BLACK-MASS] -> buildingPipe.cpp (BldBlack) -> statecontract.cpp (SP_ShadowVolume)
       |
       v
[SHADOW-VOLUME] -> shadowContract.cpp (span enter) -> shadows.cpp (decal opacity)
       |
       v
[SHADOW-DECAL] -> statecontract.cpp (SP_ShadowDecal) -> vehiclePipe.cpp (skirt)
       |
       v
[NIGHT-CRUSH] -> pipelinecommon.cpp (ambient floor) -> vehiclePipe.cpp -> vehicle_state.cpp
       |
       v
[PED-WHITE] -> chars_texture.cpp (stage-0 resync) -> chars_render.cpp (per-material bind)
       |
       v
[SKY-STATE] -> envmap.cpp (DS leak) -> depthPrepass.cpp (bind bisect)
       |
       v
[VEH-PAINT] -> vehiclePipe.cpp (prelight floor) -> veh_shaders.cpp (glass)
       |
       v
[CORONA-HALO] -> coronaShield.cpp (s0 raster) -> main.cpp (colour wrapper)
       |
       v
[WATER] -> waterPipe.cpp (depth copy) -> Water_Parallax.hlsl (reflection mix)
       |
       v
[TEXDB-MISS] -> texdb.cpp -> buildingPipe.cpp (fallback)
```

### In-Flight Lane Blockers

- **BLACK-MASS / SHADOW-VOLUME:** blocked by in-flight `state_profiles`/`statecontract` and `shadows` lanes; `[LegacySync]` reconcile in `shadowContract.cpp`.
- **SHADOW-DECAL:** blocked by `postfx`/`shadowContract` legacy-sync lanes; runtime contract read (rows 27/75) still owed.
- **NIGHT-CRUSH:** unblocked; concrete one-line change.
- **PED-WHITE:** blocked by `chars_texture` lane (in flight); `pedTexResync` A/B owed.
- **SKY-STATE:** blocked by `depthPrepass` lane (in flight).
- **VEH-PAINT:** blocked by `vehicle_state`/`vehicle_env` heavy lanes.
- **CORONA-HALO:** blocked by `corona_draw`/`corona_state`/`corona_window` and `spriteFlushShield` lanes.
- **WATER:** blocked by `waterPipe`/`water_body` lanes.
- **TEXDB-MISS:** blocked by `texdb` lane (in flight).

### Suggested Next Dispatch Wave

1. **Priority 1:** NIGHT-CRUSH ambient early-out (unblocked, one-line change, high visual impact).
2. **Priority 2:** TEXDB-MISS neutral fallback (partially unblocked, bounded receipt already landed).
3. **Priority 3:** VEH-PAINT prelight floor clamp (unblocked after NIGHT-CRUSH).
4. **Priority 4:** PED-WHITE stage-0 resync after bind (unblocked after chars_texture lane lands).
5. **Priority 5:** BLACK-MASS discriminator run (blocked until statecontract/shadows lanes land; highest impact but gated).

### Leak/Refcount/Fault-Cleanup Hardening Pass Brief

- **Leak/Refcount coverage:** 22 `leak-audit-*.md` + 3 `hardening-*.md` + `water-const-reuse-fix.md` = 26 reports; 107/151 `.cpp` files covered (70.9%). Uncovered P0: `pipelinecommon.cpp`, `postfx.cpp`, `shadowContract.cpp`, `shadows.cpp`, `interior_shadows.cpp`, state family (`state_txn/state_sync/state_profiles/statecontract/zstate`), `main_ped.cpp`, `main.cpp`.
- **Refcount management (landed):**
  - `bldPbrTex` now uses 32-slot `bldTexDesc` with memoization (`buildingPipe.cpp:4244`).
  - `BldMatSamp` records `bias=%.2f` with dedupe key including bias (`bld_material.cpp:310`).
  - `BldPSProbeSphere` emits `[BldPS] px=(r,g,b,a)` with cap 6 (`bld_receipts.cpp:678`).
- **Fault-cleanup (landed):**
  - `vehiclePipe_cleanup()` on all `vehIvFence*` fault exits (`vehicle_render` audit).
  - `postfx_dump_debug` state + `locked` flag + `pBits` guard (`postfx_receipts.md`).
  - `RwFrameCreate` tracking with scissor + bind SEH + PS c0 (`postfx_rad-ssao.md`).
- **Hardening (landed):**
  - `bldConstLog` moved to 5s `GetTickCount` window (`bld_receipts.cpp:4-29`).
  - `bldPSProbeSphere` with cap 6 and `BLD_PS_READBACK_MAX=6`.
  - `bldSamplerGuardS3` with `D3DSAMP_MIPMAPLODBIAS` and `BldSamplerState` bias tracking.
  - `bldDedupLog` moved to 5s `GetTickCount` window (Q14, `bld_receipts.cpp:4-29`).
  - `texAlphaVerdict` CUTOUT arm for alpha-carrying formats (Q26, `texalpha.cpp:274-283`).
  - `bldSplatTerrainOnly` gate + `[BldSplat]` receipt (Q24, `bld_variants.cpp:44-95,170-178`).
  - `bldTacOpaqueAlphaGuard` gates TAC_OPAQUE ALWAYS bypass (Q30, `buildingPipe.cpp:4545-4560`).
  - `EDEDPluginAttach()` chained in `myPluginAttach` (Q43, `main_hooks.cpp:133-145`).
- **Residual open (not code rows now):** epoch-wrap external consumers (row 94), detach/normalmap cleanup gaps (row 95), INI key-audit doc debt (row 93), morning probes MP1-MP14.

## Status
- **Fix Type:** docs
- **Duration:** 12:13:47Z-12:19:06Z
- **Files:** docs/reports/next-task-selection.md