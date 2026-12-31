# Deep Audit DA4 - World Pipes (building / vehicle / env / mirror / forward+)

Project: `C:\Dev\shaisse_hub\skygfx_plus` (GTA SA ASI, RW 3.6 D3D9, SM3.0)
Audit start: 2026-12-20 20:14 UTC. Read-only on code.

## Scope and method

Read in full (every line):

| File | Lines read |
|---|---|
| `src/render/buildingPipe.cpp` | 3358 |
| `src/render/vehiclePipe.cpp` | 4525 |
| `src/render/envmap.cpp` | 1664 |
| `src/render/neoCarpipe.cpp` | 1297 |
| `src/render/mirrorPass.cpp` | 1038 |
| `src/render/forwardplus.cpp` | 1170 |
| `src/render/neo.cpp` | 209 |

`neoWaterdrops.cpp` and `waterPipe.cpp` were grepped for env/reflection coupling
(`reflectionTex`, `reflectionCam`, `envFB`, `gRenderingSpheremap`, `pipeEnsureIBL`,
`RenderEnvTex`, `RenderReflectionMap`) - zero matches - so they do not intersect
this lane and were not read further. Cross-checked against live code only where
needed to verify a claim (`pipelinecommon.cpp`, `main.cpp`, `depthPrepass.cpp`,
`rw/gta.cpp`, `shaders/vs/envCarVS.hlsl`, `shaders/ps/envCarPS.hlsl`,
`shaders/vs/sphereBuildingVS.hlsl`).

**Caveat:** `envmap.cpp` (mtime 20:17:29) and `vehiclePipe.cpp` (20:15:33) were
being modified by other lanes while this audit ran. Every line number below was
re-verified with grep against the on-disk version at 20:20 UTC. `buildingPipe.cpp`,
`mirrorPass.cpp`, `forwardplus.cpp`, `neoCarpipe.cpp` and `neo.cpp` were stable
for the whole read.

---

## 1. Biggest issues, ranked

### Top 10

**1. Unchecked env-map plugin dereference in most material callbacks - NULL-deref crash class.**
The envmap flag comes from `material->surfaceProps.specular & 1`, but the
`CustomEnvMapPipeMaterialData` plugin slot can be unallocated (returns NULL):
- `buildingPipe.cpp:1367` -> `:1380` (PS2/GTAIV building cb)
- `buildingPipe.cpp:1596` -> `:1598` (Xbox building cb)
- `vehiclePipe.cpp:1486` -> `:1494`, `:1505` -> `:1509` (PS2 vehicle)
- `vehiclePipe.cpp:1649` -> `:1657`, `:1664` -> `:1668` (Specular)
- `vehiclePipe.cpp:1912` -> `:1932`, `:1966` (Xbox vehicle)
- `vehiclePipe.cpp:3566` -> `:3567` (EnvPBR paint path)
- `vehiclePipe.cpp:4238` -> `:4255` (Env)

The PBR building cb guards it (`buildingPipe.cpp:2599-2611`) and so does NEO
(`neoCarpipe.cpp:1016-1017`, `:1218`). The comment at `buildingPipe.cpp:2592`
explicitly documents that the PS2/Xbox cbs dereference unchecked - the guard was
written only for the PBR twin. Leeds (`vehiclePipe.cpp:2139`) and mobile
(`:2315`) guard the shininess read with a ternary.

**2. Per-callback dedupe cache is not invalidated after `TagRenderCB` draws.**
`TagRenderCB` (`buildingPipe.cpp:447-469`) renders the mesh through the game's
own `RxPipeline`, which binds its own shaders/textures outside the
`BldDedupCache`. The call sites (`buildingPipe.cpp:1358`, `:1618`, `:2677`) then
`continue` to the next mesh, whose `bldSetTexture`/`buildingPipe_bindVS/PS`
compare against a cache that no longer describes the device. A matching cached
value is skipped while the tag pipeline left something else bound
(wrong texture / stale shader for one mesh). `bldInvalidatePS()` exists
(`buildingPipe.cpp:221-227`) but only covers PipeChain.

**3. `CAR_MOBILE` / `CAR_ENV` can render nothing at all - hole in the world, no fallback.**
`vehiclePipe.cpp:4379-4388`: `CAR_MOBILE` draws only `if(iCanHasbuildingPipe)` -
no else, no log. `CAR_ENV` needs `buildingPipe && neoCar` and otherwise only logs
(throttled). The `CAR_MODERN`/`CAR_NEO` branches right next to them fall back to
the PS2 callback (`:4396`, `:4370`). Missing assets therefore delete every
vehicle in these two modes.

**4. Vehicle pipe switch has no `default:` case.**
`vehiclePipe.cpp:4347-4405` covers only the 11 known enum values; an
out-of-range `vehiclePipe` value (INI typo, future enum) silently draws nothing
and leaks no diagnostic. The building twin has `default:` -> PS2
(`buildingPipe.cpp:2925-2928`).

**5. Xbox vehicle cb dereferences `pDirect` unchecked.**
`vehiclePipe.cpp:1822`: `RpLightGetFlags(pDirect)` runs before any NULL test.
Every sibling guards (`uploadLights` handles NULL, `vehiclePipe.cpp:789`,
`:4198`), and the same file has `pDirect ? ...` patterns everywhere
(`vehiclePipe.cpp:1851`, `3774`). NULL `pDirect` is possible in interiors /
teardown windows.

**6. Mirror band fix is not gated by `mirrorDistortionFix`.**
`mirrorPass.cpp:808` (`MirrorPass_ForceFFP()`) and the depth-scope guard
(`:777`, exit `:750`) run BEFORE the config gate at `:868`. With the feature
disabled the device shader state is still forced to FFP and depth is still
repaired - "toggle off" is not the vanilla path. No INI key can disable the
band fix.

**7. `hookBuildingPipe` makes permanent exe patches independent of any toggle.**
`buildingPipe.cpp:3312-3313` replaces both building pipe creators, and
`buildingPipe.cpp:3314` `Patch<uint8>(0x5D7200, 0xC3)` disables the game's
building interpolation outright. Only the `IsCBPCPipelineAttached` hook
(`:3316-3317`) honours `explicitBuildingPipe`. There is no code path that hands
the vanilla building pipe back.

**8. Leeds env capture lacks the device-target restore that the sphere and NEO spans have.**
`RenderReflectionMap_leeds` (`envmap.cpp:856-1049`) does `RwCameraEndUpdate` +
`RwCameraBeginUpdate(reflectionCam)` and restores the camera, view window, sky
state and alpha-write mask, but never RT0 / depth-stencil / viewport. The sphere
span restores all three explicitly (`envmap.cpp:1498-1512`, `EnvSwapRestoreRT0/DS/Viewport`)
and so does NEO (`neoCarpipe.cpp:721`, `CarEnvTexRestoreDeviceTargets`). Leeds
relies solely on the SEH-fenced best-effort `EnvSwapCheckedReBegin`
(`envmap.cpp:968-969`), which the NEO comments state can leave RT0 on the env
raster when it faults.

**9. Partial state hand-back at callback exit in the two Env callbacks.**
- EnvPBR restores only `ALPHATESTFUNCTION`, `SRCBLEND`, `DESTBLEND`, `FOGCOLOR`
  (`vehiclePipe.cpp:4086-4089`) from locals captured at entry; `TEXTUREADDRESS`,
  `ZWRITE`, `ALPHAREF`, `VERTEXALPHAENABLE` are left to the outer Switch.
- The Env cb restores `SRCBLEND`/`DESTBLEND` through the rw cache only
  (`vehiclePipe.cpp:4291-4292`) while the same block restores
  `ALPHABLENDENABLE`/`ALPHAFUNC`/`ALPHAREF` on all three layers
  (`:4298-4304`) - asymmetric within one exit block.

**10. Reflection mode / override system is unreachable from the INI.**
`vehiclePipe.cpp:2690` (`s_reflectionMode = REFLECTION_MODE_FULL`) with the
comment at `:2686-2689`: "no INI key is wired in this step". The setters
(`:2693-2710`) exist but nothing calls them, so OFF/SPECULAR/BALANCED presets
and the override mask are dead from a user's point of view.

### Remaining findings (medium)

11. `CCustomCarEnvMapPipeline__SetupEnv`: `frame` can be NULL and
    `RwFrameGetLTM(frame)` is called without a check (`vehiclePipe.cpp:764-766`).
    The building twin guards both pointers (`buildingPipe.cpp:381-385`).
12. Unguarded `d3d9device` derefs: `vehiclePipe.cpp:883`
    (`vehiclePipe_saveRenderState`) and `:1009-1024` (`vehiclePipe_cleanup`),
    while the same file null-checks the device a few lines away (`:405-410`,
    `:920`, `:1230`).
13. PBR building cb can return after the IBL pass without cleanup
    (`buildingPipe.cpp:2212`): the fullscreen Im2D IBL pass has already run, but
    `buildingPipe_cleanup()` (s1 unbind, stage-1 disable, VS/PS NULL) is skipped.
14. Forward+ is never wired into the Xbox building callback: `ForwardPlus_SetConstants`
    appears only in the PS2/GTAIV cb (`buildingPipe.cpp:1239`) and the PBR cb
    (`:2397`). Xbox buildings never receive cluster lights even with the feature on.
15. `_Env` c20 layout contradicts the file's own contract. The contract at
    `vehiclePipe.cpp:39-91` says c20 = {ambient, spec, diffuse, prelight}; the
    Env cb's struct is {ambient, diffuse, specular, prelight}
    (`vehiclePipe.cpp:4119-4124`, uploaded at `:4273`) and it works only because
    `envCarVS.hlsl:24` reads `.y` as diffuse and `envCarPS.hlsl:26` reads `.z` as
    spec. The EnvPBR sibling was deliberately reordered to the contract at
    `:2851-2856` ("C1 FIX"). Any shader swap between the two silently swaps
    diffuse and specular.
16. `envMapUseLODs` is inert: the capture now shrinks LOD scales unconditionally
    (`envmap.cpp:1353` comment, values applied around `:1360-1364`). The INI key
    survives with no effect.
17. Dead code: `CEntity::GetIsOnScreen` has an unreachable second `return false;`
    after the sphere-map return (`envmap.cpp:454-458`).

### Remaining findings (low / polish)

18. Xbox vehicle cb sets stage-0 texture ops per mesh and restores none of them
    at exit (only stage 1 is disabled in its tail). Relies on RW re-authoring
    stage 0 from the next material.
19. `CVisibilityPlugins__RenderWheelAtomicCB` (`vehiclePipe.cpp:4428-4435`)
    sets `renderingWheel = 1` around the draw without SEH; a fault leaves it
    stuck at 1, disabling spec/env passes for the rest of the session.
20. Xbox vehicle cb restores alpha/src/dst/fog/zwrite through L1 only
    (the block ending `RwRenderStateSet(rwRENDERSTATEZWRITEENABLE, ...)`), while
    the same file's FX passes were converted to three-layer restores.
21. `CCustomBuildingDNPipeline__CustomPipeRenderCB_Sphere` does not call
    `buildingPipe_cleanup()` and leaves stage-0 texture bound; it only NULLs
    VS/PS manually (`buildingPipe.cpp:1735-1736`).
22. `buildingPipe_terrainSplatPS` writes PS c1/c2 raw, bypassing the dedupe
    (`buildingPipe.cpp:1136-1139`); `setWindParams` (`:441-442`) and
    `setDnParams` (`:425-426`) likewise. No stale-cache bug today because the
    cache never tracks those registers, but any future `bldSet` on them would
    skip against stale values.
23. `TagRenderCB` forces the PS2 blend pair through L1 only
    (`buildingPipe.cpp:457-460`) - the same applied[]-gated no-op class the file
    documents at length elsewhere.
24. `_rwD3D9EnableClippingIfNeeded` is called without a `curCamera` guard in the
    vehicle cbs (`vehiclePipe.cpp:1311` etc.), while every building cb guards it
    (`buildingPipe.cpp:1203`).
25. `CollectLights` sets `intensity = r+g+b` (`forwardplus.cpp:276`) and the
    upload multiplies the colour by that intensity (`:495`) - brightness is
    folded in twice unless the shader expects it; worth one verification against
    `VehiclePBR_Modern.hlsl`.

---

## 2. Best fix + cross-system connections

**Best single fix: one guarded env-plugin accessor, used everywhere.**
Add e.g. `CustomEnvMapPipeMaterialData *pipeGetEnvMapData(RpMaterial *)` in
`pipelinecommon.cpp` that checks the plugin offset, the pointer, `texture` and
`texture->raster` (the exact PBR guard at `buildingPipe.cpp:2599-2611`), and
route all ten call sites in §1.1 through it. It removes a crash class from the
building pipe, the vehicle pipe and (optionally) NEO in one change, and the
raster-class check already exists in one place to copy from.

**Second: `bldInvalidateAll()` after every `TagRenderCB`.** The cache struct and
invalidate helpers live in `buildingPipe.cpp:99-227`; adding a full reset call
after the three tag call sites is small and closes a silent-wrong-output class
that only shows on tagged meshes.

Cross-system connections verified in this audit:

- **Shared ambient:** `buildingAmbient` is produced once per frame in
  `CustomBuildingPipeline__Update` (`buildingPipe.cpp:328-357`) from
  `GetTimecycleAmbientPBR()`, the same helper the vehicle `uploadLights`
  (`vehiclePipe.cpp:806`) and NEO `ShaderSetup` (`neoCarpipe.cpp:874`) use.
  Changing the ambient policy touches all three pipes plus the ped path.
- **Shared env resources:** `reflectionTex`/`envFB`/`reflectionCam` are owned by
  `envmap.cpp` and consumed by vehiclePipe (leeds, mobile, Env, EnvPBR), CarPipe
  (`neoCarpipe.cpp:962`) and NEO's mask composite. `ReleaseEnvMapResources`
  (`envmap.cpp:126`) is the single reset point; any new binding site must respect
  `gRenderingSpheremap`.
- **Shared IBL:** `pipeEnsureIBLBuffer()` is the once-per-frame gate shared by
  the PBR building cb and the vehicle EnvPBR cb (`buildingPipe.cpp:2124`,
  `vehiclePipe.cpp:2894`); the tile-light hand-back (`FpSaveStage5`/`FpRestoreStage5`)
  is the only s5 owner.
- **Shared alpha repair:** `pipeForceAlphaBlock` is DEFINED in `buildingPipe.cpp:940`
  but called by the vehicle Switch (`vehiclePipe.cpp:4341`) and EnvPBR (`:2917`)
  as well - see §6.
- **Mirror vs building pipe:** the mirror band exists because the mirror pre-pass
  renders the world through the building pipe and leaves shaders bound; the
  leave-FFP doctrine depends on every shader-owning callback re-binding at entry
  (`mirrorPass.cpp:291-301`). That contract is what makes the ungated FFP force
  "work" - and what makes finding §1.6 risky to change casually.

---

## 3. Efficiency wins

1. **Hoist per-atomic values out of the vehicle mesh loop.**
   `VehShaders_GetModelIndex(object)` is called per mesh (`vehiclePipe.cpp:3174`)
   although the model belongs to the atomic.
2. **Move the stage-5 bind under the once-per-atomic guard.**
   `ForwardPlus_SetConstants()` runs per mesh in the paint path (`vehiclePipe.cpp:3822`)
   and rubber path (`:3513`). The constants are cached (`forwardplus.cpp:486-490`),
   but the four `SetSamplerState` calls + `SetTexture` (`forwardplus.cpp:831-837`)
   re-run per mesh. `opaqueConstsDone` already exists for exactly this.
3. **Throttle-first in the entity probe.** `buildingPipe_logEntityState`
   (`buildingPipe.cpp:798-813`) calls the game's `CVisibilityPlugins::GetModelInfo`
   and tests flags for EVERY mesh before `dbglog_throttle("bld_entity")` - the
   throttle check should be first (the tree-state probe at `:724-728` already
   does it that way).
4. **Hash the dedupe const table.** `bldConstHit` linearly scans 16 slots on
   every constant upload (`buildingPipe.cpp:142-152`); index by (stage, reg).
5. **Replace per-mesh `powf(x, 2.2f)` with a LUT.** 3 powf for glass
   (`vehiclePipe.cpp:3275-3277`) and 3 for rubber (`:3434-3436`) per mesh.
6. **Memoise the vehicle texture classifier like the building one.**
   `bldClassifyTextureAlphaMemo` (`buildingPipe.cpp:2077-2092`) has a
   last-texture memo; `vehClassifyTextureAlpha` (`vehiclePipe.cpp:269`) goes
   straight to the 512-entry table.
7. **Trim the per-callback state save.** `vehiclePipe_saveRenderState`
   (`vehiclePipe.cpp:877-911`) performs ~15 driver queries per atomic, including
   three sampler-address pairs, even for callbacks that never touch them.
8. **Delete the dead c0-c3 upload in the Sphere cb.** The WVP is uploaded at
   `buildingPipe.cpp:1672-1673` and immediately overwritten by the world matrix
   at `:1704` (the shader treats c0-c3 as the world matrix -
   `sphereBuildingVS.hlsl:40`).

---

## 4. Legacy-path guarantee when toggles are off

Verified facts:

- **Vehicle:** only `CAR_PC` reaches the game's own callback
  (`vehiclePipe.cpp:4351` -> `rw/gta.cpp:170`, `EAXJMP 0x5D9900`). Every other
  "legacy" value (`CAR_PS2`, `CAR_XBOX`, `CAR_SPEC`, `CAR_MOBILE`, `CAR_NEO`,
  `CAR_LCS`/`CAR_VCS`, `CAR_ENV`, `CAR_GTAIV`) is a re-implementation in this
  tree, so "exactly as vanilla" is unattainable by construction for them; the
  guarantee can only be "as the reimplementation". Even `CAR_PC` is not
  bit-vanilla: the Switch's state shield (`vehiclePipe.cpp:4324-4342`) runs
  `pipeEnterCullMode`/`pipeEnterAlphaMode`/`pipeForceAlphaBlock` before the
  original callback sees the device.
- **Building:** `hookBuildingPipe` replaces both pipe creators unconditionally
  (`buildingPipe.cpp:3312-3313`), so no `buildingPipe` value reaches the game's
  original building renderer once the ASI is loaded. `BUILDING_PS2` is the
  reimplementation, not vanilla FFP. `explicitBuildingPipe` only gates the
  `IsCBPCPipelineAttached` patch (`:3316-3317`), and `explicitBuildingPipe == 0`
  still runs the hooked function (`:3302` only bails for `> 0`).
- **Mirror:** with `mirrorDistortionFix = 0`, the composite is skipped, but FFP
  forcing and depth repair still run (§1.6).
- **Forward+ off:** `ForwardPlus_SetConstants` clears c45 and hands stage 5 back
  (`forwardplus.cpp:789-802`); `ForwardPlus_CullAndUpload` returns right after
  the stage-5 restore (`:642-654`). Clean.

Conclusion: the only genuinely vanilla path left in this tree is vehicle
`CAR_PC`, and it is state-shielded. Everything else is a legacy-looking
reimplementation.

---

## 5. Toggleability gaps

1. `mirrorDistortionFix` does not gate the FFP force / depth-scope repair
   (`mirrorPass.cpp:808` vs `:868`).
2. Reflection presets/overrides have no INI key (`vehiclePipe.cpp:2686-2710`).
3. `forwardPlusFallback` is a startup-only INI read outside `Config`
   (`forwardplus.cpp:546-566`); not reloadable, not in the debug menu.
4. `envMapUseLODs` is inert (`envmap.cpp:1353`).
5. `betaEnvmaptest` (and its two tweaks) is a global only reachable from the
   debug menu (`vehiclePipe.cpp:371`, `:4468-4475`).
6. `bldEnvReflect` gates only the PBR building env term; the PS2/Xbox building cbs
   add env unconditionally (`buildingPipe.cpp:1366`, `:1595`).
7. Forward+ cannot be enabled on the Xbox building pipe (§1.14).
8. `CAR_MOBILE`/`CAR_ENV` have no fallback (§1.3), and the vehicle switch has no
   default (§1.4).
9. The building interpolation patch (`buildingPipe.cpp:3314`) cannot be turned off.
10. `explicitBuildingPipe` is only read at startup
    (`main.cpp:5346` copies the tmp value once); the menu shows it greyed.

---

## 6. Placement - what belongs elsewhere

| Code | Where it is | Where it belongs |
|---|---|---|
| Texture-alpha classifier + DXT decoders + raster->D3D9 texture (~250 lines, two near-identical copies) | `buildingPipe.cpp:1836-2092` and `vehiclePipe.cpp:138-366` | A shared `texalpha.cpp/h` (the reference tree has one; `vehiclePipe.cpp:125-126` says this tree has no such module) |
| rw blend -> D3D converter (three copies) | `buildingPipe.cpp:636-641`, `vehiclePipe.cpp:115-120`, `pipelinecommon.cpp:1665-1671` | One exported `pipeBlendToD3D` in pipelinecommon |
| Frame-constant upload cache + light fingerprint (two identical implementations) | `buildingPipe.cpp:1750-1823` and `vehiclePipe.cpp:2390-2466` | One template in pipelinecommon |
| `pipeForceAlphaBlock` - "the alpha half of pipeForceCullMode", used by vehiclePipe | defined `buildingPipe.cpp:940-1092` | `pipelinecommon.cpp`, next to `pipeForceCullMode` (`pipelinecommon.cpp:1571`) |
| `SkyRTProbe` / `SkyDrawState` (debug + state save) | `envmap.cpp:522-713` | A shared state/debug module; `neoCarpipe.cpp:9` already reaches across TUs for `SkyRTProbe` |
| `REG_*` register enums (same names, different values per pipe) | `buildingPipe.cpp:50-74` vs `vehiclePipe.cpp:11-36` | Keep local (per-shader maps) but rename per pipe (`BLD_REG_*` / `VEH_REG_*`) to stop cross-TU confusion |

---

## Counts

| Severity | Count |
|---|---|
| High (crash / silent wrong output / feature dead) | 5 |
| Medium | 12 |
| Low / polish | 8 |
| Placement items | 6 |

Fix type: audit | Duration: 20:14-20:23 UTC (2026-12-20) | Files: docs/reports/deep-audit-world-pipes.md
