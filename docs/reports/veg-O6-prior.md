# Vegetation - consolidation of prior decisions (lane O6)

Read-only consolidation. Sources swept: `docs/` (MASTER-TODO, plans/, reports/,
artifacts/), `src/` header + inline comments, and the implementation files.
No code was changed.

**Search note:** no "grass sweep L27" note exists anywhere in the tree
(`grep -rI "L27"` over md/txt/json returns nothing). The grass material that
does exist is the plant/grass pipeline described below; the L27 reference is
unresolved - either it lives outside this checkout or it was never written down.

---

## 1. Settled decisions (with source)

### Tree wind / motion
1. **Tree sway is a rigid object-space lean, not a per-vertex bend.** The CPU
   computes a lean from `CWeather::Wind` / `WindDir` and applies it to the
   composed WVP (`TreeWind_ApplyToTransform`), or the game hook sways the
   entity matrix (`TreeWind_OnEntity`). Source: `src/render/treeWind.h:8-24`,
   `src/render/motion_fx.cpp:157-205`, `src/render/buildingPipe.cpp:1393-1488,
   2479-2487`.
2. **Ownership rule prevents double sway.** `DefinedVertexShader::WIND`
   atomics are swayed by skygfx (VS path PS2/Xbox, or render-time tilt
   PBR/GTAIV); everything else is swayed by the game hook. The two never stack.
   Source: `treeWind.h:20-24`.
3. **The 0x534E90 hook REPLACES the stock routine** (does not wrap it), and is
   installed only when `treeWind=1` at startup. Source: `treeWind.h:16-18,
   80-82`, `src/core/main.cpp:5658-5660`.
4. **One motion clock for the whole family.** `MotionFxClockSeconds()` derives
   from the `CTimer__ms_fTimeStep` accumulator (pause-safe, freezes with the
   game), deliberately NOT a QPC wall clock. Source: `src/render/motion_fx.h:
   12-19`.
5. **Wind math is folded into `motion_fx.cpp`; `treeWind.cpp` keeps only the
   TreeAlpha lighting/alpha system.** The reference's separate `wind.cpp` child
   TU was folded in because the lane's write scope named only
   `treeWind.*`/`motion_fx.*`. Source: `treeWind.h:42-43`, `treeWind.cpp:5-14`,
   `motion_fx.cpp:2-14`.
6. **The reference's noise/material-variation gust band is dropped** - our
   `SkyNoise` has no material-variation generator (`noise.h` here is the cloud
   tile service). `motionFx_lean` is a thin wrapper until a noise-lane generator
   exists. Source: `treeWind.h:39-41`, `motion_fx.h:22-26`.
7. **`treeWind` defaults OFF (0)** in presets, INI parse and menu defaults.
   Source: `src/core/presets.cpp:315`, `main.cpp:4442-4443`,
   `src/core/debugmenu_ui.cpp:2783`.

### Tree alpha / lighting
8. **TreeAlpha profiles copy FusionFix:** PC `alphamul 0.625`, PC+ `1.0`,
   Console `4.0`; default/Off = `{profile 0, alphamul 1.0}` = exact no-op.
   Source: `treeWind.h:101-108`, `treeWind.cpp:70-72`.
9. **The TreeAlpha PS is only needed on the Console profile.** PC/PC+ differ
   only by `alphamul`, which the CPU-side `TreeAlpha_ApplyAlphaRef` implements
   in every pipe without binding a PS. Source: `treeWind.h:110-114`.
10. **TreeAlpha PS is embedded (IDR 257, `cso/TreeAlpha.cso`, 696 bytes) and its
    handle is unified into `treeWind.cpp:31`, loaded by
    `pipelinecommon.cpp`.** Source: MASTER-TODO §5b (`:122-123`),
    `docs/plans/feature-backport-program.md:46-47`.
11. **The PS is bound per mesh in the building callback** when
    `TreeAlpha_Active(atomic)` and no IV shader is bound, with the FFP alpharef
    applied/restored around it. Source: `buildingPipe.cpp:891-894` bind,
    `:1516`/`:1739`, `:1802`/`:1906`, `:2681`/`:3027` apply/restore;
    MASTER-TODO §5b:116 (F23 update).
12. **The tree PS reuses the world ambient, floored to match the PBR world**
    (`TREE_AMBIENT_FLOOR = BLD_AMBIENT_FLOOR`) so the canopy is not the only
    unfloored surface. Source: `treeWind.cpp:27-58`, `docs/reports/
    rage-lighting-model.md:261`.

### Grass / plants
13. **Grass sway is a CPU matrix bend**, `at.x/at.y = (1+var*rand) *
    wind_bending*bend_scale` per plant - one rigid bend, no per-vertex phase.
    Source: `src/render/PC_GrassRenderer.cpp:498-513`.
14. **The grass wind math is copied from `CEntity::ModifyMatrixForTreeInWind`**
    (same wave table, calm/0.2/0.5 wind bands). Source:
    `src/render/PC_PlantsMgr.cpp:329-359` ("stolen from
    CEntity::ModifyMatrixForTreeInWind()").
15. **Plants render with `ALPHATESTFUNCTIONALWAYS` at ref 0**, then restore.
    Source: `PC_PlantsMgr.cpp:503-506`, restore `:624-625` (per
    `docs/artifacts/alpha-defects.md:33`).
16. **Do NOT port compute-shader grass batching** (`BatchCS.fxh`) - no CS/UAV/
    indirect draw in D3D9/SM3.0; the CPU per-plant loop is the ceiling.
    Source: `docs/reports/rage-vegetation-terrain.md:330-333`,
    `docs/reports/cryengine-vegetation-terrain.md:301-303`.
17. **Vegetation SSS enhancement is a config surface already wired in the PBR
    custom mode** (`vegetationEnhanceEnable`, `vegetationSSSStrength`,
    `vegetationAmbientBoost`), but "wire into the main pipeline" is still
    listed as remaining. Source: `src/render/custom_mode.cpp:124-126`,
    `docs/artifacts/parity-matrix.md:246-248`, `docs/Future Features.md:36`.

---

## 2. Open questions

- **`TreeWind_UploadWindExt` is defined but never called** - wire it into the
  tree-wind pass or delete it. Source: MASTER-TODO §5b:76,
  `backlog-100.md:177,196`, `motion_fx.cpp:362`, decl `treeWind.h:96`.
- **Clump sway is dropped.** Stock leans `rwObject->parent`'s frame for any
  type; our atomic-only bail misses clump trees. Needs `TreeWind_OnEntity` to
  accept clump/RwObject (header change). Source:
  `docs/artifacts/motion-fx-analysis.md:22-26`.
- **Two stock behaviours unreproduced:** the pause/menu flag bails
  (`0xB7CB48`/`0xB7CB49`) and the call to unidentified `0x72C950`. Needs an RE
  pass. Source: `motion-fx-analysis.md:27-30`.
- **`WindTabel[]` has no definition in the tree** (`extern` in
  `PC_PlantsMgr.cpp:329`, "defined in Entity.cpp"). Provide the game-side
  definition or a wrapper. Source: MASTER-TODO §5b:78, `backlog-100.md:180`.
- **Terrain splat has no live consumer:** `terrainSplatPS` is declared
  (`buildingPipe.cpp:26`) but never assigned, so the guard always sees NULL.
  Needs a Config field, an IDR resource, `makePS` and a VS exporting world
  normal/Z. Source: `backlog-100.md:160`.
- **Per-vertex tree bend direction is not decided.** Both RAGE and CE reports
  rank it #1/#3; no lane has chosen a template or committed the VS work.
  Source: `rage-vegetation-terrain.md:290-296`,
  `cryengine-vegetation-terrain.md:256-263`.
- **Per-vertex grass sway vs. CPU bend is not decided.** Source:
  `rage-vegetation-terrain.md:282-288`,
  `cryengine-vegetation-terrain.md:269-274`.
- **Runtime toggling is unsafe:** `treeWind`/`treeFx` changes need a restart
  (hooks installed at startup only). Source:
  `docs/artifacts/parity-off-evidence.md:373`.

---

## 3. Duplicated / contradictory statements

1. **"treeWind landed" vs "treeWind is ONLY-E".**
   `MASTER-TODO §5b:125` and `backlog-100.md:170` say `treeWind` + `motion_fx`
   landed in our tree (L51). `docs/plans/merge-matrix-src.md:167-168` lists
   `render/treeWind.cpp`/`.h` as ONLY-E. The merge matrix is a snapshot that
   appears to predate the port - re-verify before trusting either count.
2. **TreeAlpha wiring status self-corrects in place.** MASTER-TODO §5b:115 says
   "no callers / no tree-pass binding"; the F23 UPDATE at :116 says that part is
   now stale (PS is bound). The same bullet keeps both, so a reader can quote
   the wrong half.
3. **Line-number drift.** F23 cites `buildingPipe.cpp:1037` for the bind; the
   tree has it at `:891-894` (and apply/restore at `:1516`/`:1739`, not `:933`/
   `:1168`). Resource `TreeAlpha` is at `resource.rc:114` per MASTER-TODO but
   `Resource.rc:126` per `docs/reports/deep-audit-build-docs.md:163` (case/line
   mismatch). Treat all cited line numbers as approximate.
4. **`treeAlphaPS` "double definition".** MASTER-TODO §5b:123 says it was
   doubly defined and has been unified into `treeWind.cpp:31`; the
   `pipelinecommon.cpp:1005` getter is the only reader. The residual risk is
   that older notes still describe two handles.
5. **Wind-math ownership.** `motion_fx.h`/`treeWind.h` document the fold as
   deliberate (wind math in `motion_fx.cpp`), while `motion-fx-analysis.md:
   34-39` recommends moving the tree-sway-specific math back into
   `treeWind.cpp`. Both agree the clock stays in `motion_fx.cpp`; the file split
   is the open disagreement.
6. **Grass alpha state looks contradictory but is intentional.** Plants force
   `ALPHATESTFUNCTIONALWAYS` @ ref 0 (`PC_PlantsMgr.cpp:504-505`) yet
   `alpha-defects.md:33` reports "flat yellow" grass and
   `parity-off-evidence.md:248` notes `dualPassGrass` default 1 (ULTRA) vs 0.
   These describe different layers (plant pass alpha test vs dual-pass blend),
   not a conflict - but the artifact notes read as if the alpha ref 0 is a bug.
7. **`treeFx` vs `treeWind` are separate knobs** that both appear under "tree
   system" work items; `treeFx` selects the alpha/lighting profile, `treeWind`
   installs the sway hook. Several backlog entries say "treeWind" when they
   mean the alpha half (`treeAlphaPS`). Source: `treeWind.h:98-126`,
   MASTER-TODO §5b:115.

---

## 4. Candidate matrix rows (5)

Format: `id | feature | RAGE | CE | ours | verdict | effort`
(RAGE = GTA V, CE = CRYENGINE 5; effort S < 1 day, M 1-3 days, L > 3 days.)

| id | feature | RAGE | CE | ours | verdict | effort |
|---|---|---|---|---|---|---|
| VEG-01 | Per-vertex tree branch bend with painted stiffness | Pivot bend, 3 smoothed-triangle basis waves, stiffness from vcol.a, length-preserving (`trees_windfuncs.fxh:127-180, 205-223, 381-440`) | `_DetailBending`: vcol R edge / G phase / B stiffness, 4 triangle waves, `_MainBending` re-normalises length (`ModificatorVT.cfi:722-804`) | Rigid CPU object lean + height mask only (`motion_fx.cpp:157-205`, `treeWind.h:47-56`) | **PORT** - biggest missing piece; ALU-only, SM3.0-feasible | M-L |
| VEG-02 | Per-vertex grass sway with per-plant phase | `sin(timer*freq + phase)`, amp from vcol r/b, phase vcol.g (`grass.fx:682-697`) | Detail bend with speed scaled by vertex height (`ModificatorVT.cfi:761-763`) | CPU matrix bend, one rigid bend per plant (`PC_GrassRenderer.cpp:498-513`) | **PORT** - verify SA plant vertex format exposes colour/normal first | M |
| VEG-03 | Wind soft clamp + distance attenuation | `ApplySoftClamp` saturating spring (`trees_windfuncs.fxh:346-360`) | `max/(max+len)` + view-distance attenuation + temporal smoothing (`3dEngine.cpp:3366, 3394-3395, 3410-3411`) | None - raw lean | **PORT** - CPU only, no shader cost | S |
| VEG-04 | Terrain height-blended splat weights | `bw *= pow(bw*n.a, 10); normalize` (`terrain_cb_common.fxh:2280-2289`) | Height map shifts midpoint + `pow` falloff (`shadeLib.cfi:729-733`) | Heuristic `mask*slope*elevation` (`buildingPipePS.hlsl:208-227`) | **PORT** - cheap ps_3_0, but blocked on the missing `terrainSplatPS` consumer (`backlog-100.md:160`) | S-M |
| VEG-05 | Tree cutout supersampling + leaf translucency | SSTAA 4x along ddx/ddy + `translucency = saturate(a*2-1)` (`trees_common.fxh:1806-1929`) | Plain `clip(diffuse.a - alphaTest)` + back-diffuse/transmittance (`Vegetation.cfx:654-718, 807-818`) | CPU ALPHAREF scale by profile + optional Console PS clip (`treeWind.cpp:227-276`, `TreeAlpha.hlsl:111-139`) | **PARTIAL / PORT** - no alpha-to-coverage without MSAA; average into alpha or dither | M |

---

Fix type: veg-consolidation | Lane O6 | Read-only | Files: docs/reports/veg-O6-prior.md
