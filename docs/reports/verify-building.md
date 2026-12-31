# Verify: building pipe changes (VF6 lane)

Read-only verification of the claims against the current tree
(`C:\Dev\shaisse_hub\skygfx_plus`, `src/render/buildingPipe.cpp`,
`shaders/buildingPipePS.hlsl`). Both files are uncommitted working-tree
modifications vs `HEAD` (24d911a) - the diff is the change set verified here.

Verdicts: VERIFIED / PARTIAL / BROKEN / MISSING.

| # | Claim | Verdict | Evidence |
|---|-------|---------|----------|
| 1 | Parity contract matrix | VERIFIED | buildingPipe.cpp:1361-1414; every row re-checked against the callbacks (anchors in detail) |
| 2 | TreeAlpha ref bracket in all 4 cbs | VERIFIED | PS2 1515/1738, Xbox 1801/1905, Sphere 1940/2009, PBR 2686/3051 |
| 3 | PBR ambient sanitize+floor single value | VERIFIED | sanitize 479-490 + 539; floor 497-511; `bldAmb` 2610; PS c24 2612; VS c4 2742 |
| 4 | Shadow receipts `bldShadowCapture`/`Log` with delta | VERIFIED | definition 3161-3244; entry 3267-3272; exit+delta 3338-3342 (minor truncation hazard, see flags) |
| 5 | `d3d9device` guards | VERIFIED | all 69 `d3d9device->` uses in the file are behind a guard (e.g. 292, 332, 1217-1219, 2626, 3074-3093, 3169, 3284) |
| 6 | IBL re-assert L3 | VERIFIED (caveat) | snapshot 2391-2394; re-assert 2408-2445; `pipeForceCullMode(bldCull)` 2453; `pipeForceAlphaBlock()` 2460 |
| 7 | Terrain splat selector removed or wired | VERIFIED | selector has no splat branch 1303-1310; helper 1323-1359; call 2923-2927; IDR 207 resource.h:61, Resource.rc:121, fast_build.py:463, CSO present |
| 8 | `main_terrainSplat` height blend | VERIFIED | buildingPipePS.hlsl:287-313 (weights 292, heights 244-247/293-297, renormalize 305-306, sum 312-313) |
| 9 | `main_normMapBuilding` sampled normal | VERIFIED (build-path note) | buildingPipePS.hlsl:147-159 |

## Detail

### 1. Parity contract matrix - VERIFIED
The matrix (buildingPipe.cpp:1361-1414) was checked row by row against the
five callbacks. Every row matches the code:
VS c4 ambient: raw `buildingAmbient` in PS2 (1546), Xbox (1843), Sphere (1996),
floored `bldAmb` in PBR (2742). PS c24 ambient base: only PBR uploads it (2612).
WIND-aware meshHasAlpha: 1539-1540, 1840, 1991 (Sphere passes `true`), 2706.
VERTEXALPHAENABLE bracket: 1520/1735, 1786/1902 (+ early path 1790), 1933/2006,
2677/3048. BuildingRenderState bracket: 1506/1739, 1785/1906, 1929/2010,
2673/3052. TreeAlpha PS bind: 1606-1610 (skipped when `ivBound`), 1879, none in
Sphere, 2933. TAC: only PBR 2717-2719. ps2ModulateBuilding: PS2 1529-1532,
Xbox 1806-1807, Sphere 1945, PBR 2698-2699. detailMaps via selectPS: 1595/1599
(not IV), 1871/1873, no Sphere, PBR fallback only 2916-2918. dualPassBuilding:
1627, 1891, plain `D3D9Render` 2002, 3007. TagRenderCB: 1617, 1881, none, 2893.
Forward+: 1502 gated, no, no, 2670 self-guarded call. IV swap: PS2 only
(1459-1460, 1574-1600). WIND sway: per-mesh wind VS 1592-1595, per-atomic
1824-1828, none in Sphere, CPU tilt 2491-2492 (`config->treeWind` gated). Env
reflection: additive pass 1630-1685, env PS 1859-1871, none, PS c47 2805-2859
(cap 0.20 at 2847).
Note: `TreeAlpha_Upload` also writes PS c24 on tree meshes in the
PS2/Xbox/PBR cbs (treeWind.cpp:285) - a per-shader nuance the matrix row does
not mention, not a matrix violation (the TreeAlpha PS is a different shader).

### 2. TreeAlpha ref bracket in all 4 cbs - VERIFIED
Each callback applies after its own entry snapshot and restores before the
entry snapshot is handed back:
- PS2: apply 1515 (`alpharef` local), restore 1738.
- Xbox: apply 1801 (`rs.alpharef`), restore 1905; the `!frame` early return
  (1789-1793) runs before the apply and restores the state it did save.
- Sphere: apply 1940, restore 2009 (CPU half only - PS c0/c1 are fog's, as the
  matrix and the comment at 1934-1939 say).
- PBR: apply 2686, restore 3051.
All four bracket the full mesh loop; no early return sits between apply and
restore in any of them.

### 3. PBR ambient sanitize+floor single value - VERIFIED
`buildingAmbient` is sanitised once at the source (`CustomBuildingPipeline__Update`,
539 → `bldSanitizeAmbient` 479-490; ordered `>= 0` doubles as the NaN filter).
The PBR cb derives one value, `bldAmb = bldFloorAmbient(buildingAmbient)`
(2610, additive 0.02 luminance floor 497-511), and uploads exactly that value to
PS c24 (2611-2612) and to VS c4 per mesh (2742). Legacy cbs keep the unfloored
global (1546, 1843, 1996), matching the documented "floor only PBR" contract.
Note: `TreeAlpha_Upload` writes c24 from a mirrored copy of the same
sanitize+floor (`treeAlpha_ambient`, treeWind.cpp:40-61) with a duplicated
`0.02` constant marked KEEP IN SYNC - numerically equal today, drifts if one
side changes.

### 4. Shadow receipts bldShadowCapture/Log with delta - VERIFIED
`bldShadowCapture` (3161-3179) snapshots 23 D3D states from L3 (guarded
`d3d9device`, 3169-3170) and L2 (3171), plus the L1 rw tuple (3173-3177), with
0xFFFFFFFF pre-seeding so a failed Get can never match. Entry capture/log runs
BEFORE the shield writes (3267-3272); exit capture/log runs after every
hand-back (3338-3342) and prints a field-by-field `delta in->out`
(3220-3232, 3242-3243), plus the L2/L3 drift mask (3199-3202).

### 5. d3d9device guards - VERIFIED
Every `d3d9device->` dereference in buildingPipe.cpp (69 occurrences) is inside
an `if(d3d9device)` / `if(dev)` guard: e.g. bldSetTexture 292/332, stage-0 probe
358, sampler save/restore 794-795/812-813, vertex-alpha 864, probes 938-949 and
1023-1029, reflection pass 1675-1682/1721-1731, PBR IBL raw ZWRITE 2444-2445,
TAC alpha force/restore 2995-3004/3017-3020, exit sampler reset 3074-3093,
shadow capture 3169-3170, Switch 3283-3284/3292-3293/3331-3332. Locals that
alias the device are null-checked first (`dev` at 1217-1219, 2626-2627;
postfx 7545-7546).

### 6. IBL re-assert L3 - VERIFIED (caveat)
Before `pipeEnsureIBLBuffer()` (2395) the cb snapshots the entity's cull
(2391-2394). After the IBL pass it re-forces the alpha/blend block through L1+L2
(2408-2434), raw-writes ZWRITE (2444-2445), re-applies cull with the saved value
via `pipeForceCullMode` (2453, L3 pin by contract), and re-runs
`pipeForceAlphaBlock()` (2460). s3 is rebound raw after the pass (2624-2635).
Caveat: the second `pipeForceAlphaBlock()` can take its fast path
(1172-1178) when the pin's rw tuple still matches and `pipeRawEpoch()`` is
unchanged. postfx.cpp contains no `pipeRawEpochBump`/`pipeL3Set`, so the IBL
pass's raw writes (SaveRawGeomStates/RestoreRawGeomStates,
postfx.cpp:7666/7688) do not themselves invalidate the pin - the L3 guarantee
for ALPHAREF/ALPHAFUNC/ALPHATESTENABLE rests on the pass's own restore being
complete. Not proven broken; worth keeping on the watch list.

### 7. Terrain splat selector removed or wired - VERIFIED
`buildingPipe_selectPS` has no splat branch and documents why (1303-1310: the
legacy VSs write TEXCOORD0 only; `xboxBuildingVS`'s TEXCOORD1 is env UV, which
would be mis-read as a normal). The consumer is `buildingPipe_terrainSplatPS`
(1323-1359) called only from the PBR cb under `buildingPBRVS` and never under
the TreeAlpha PS (2919-2928). Fully wired: IDR 207 (resource.h:61), RCDATA
(Resource.rc:121), build entry (fast_build.py:460-463), CSO present
(resources/cso/terrainSplatPS.cso), lazy `makePS` (1335).

### 8. main_terrainSplat height blend - VERIFIED
buildingPipePS.hlsl:287-313. Three-layer weight distribution summing to 1
(292), height proxies from packed alpha else luminance (244-247, 293-295),
RAGE-style `b_i = w_i * (w_i*h_i)^4` (296-297; k=4 via two squarings 233-237,
RAGE's k=10 documented as an approximation), renormalisation with
`bb > 1e-7` rsqrt guard (305-306), weighted sum (312-313). The normal
perturbation consumer is guarded end-to-end: det 328-330, normalize 332-333,
NaN-safe microShade 340-343.

### 9. main_normMapBuilding sampled normal - VERIFIED (build-path note)
buildingPipePS.hlsl:147-159: the normal map is sampled (148) using `.wy`, z is
reconstructed with `saturate` (149), normalize is length-guarded (151-152), and
the 7-light loop plus the diffuse term dot against `normal` - the old
`N = normalize(IN.texcoord0)` (a UV) is gone. Debug views 163-166 return the
same guarded vector.
Build-path note: `main_normMapBuilding` is NOT in fast_build.py's
`multi_entry` table (only `main_terrainSplat` is, fast_build.py:443-463), and
the file sits in shaders/ root, so this entry is not compiled from
buildingPipePS.hlsl. The compiled twin `shaders/ps/normMapBuildingPS.hlsl`
(92 lines, `/E main`) carries the same sampled-normal fix (62-80) and is the
one that actually ships.

## Suspicious / follow-ups

1. **Stale header comments in buildingPipePS.hlsl** - 175-177 say fast_build
   does NOT compile this file, and 209-210 say "Wiring is still pending";
   fast_build.py:460-463 compiles `main_terrainSplat` and the wiring (resource
   ID, rc entry, makePS, call site) is complete. Documentation only, but it
   contradicts the shipped state.
2. **bldShadowAppendDelta truncation** - buildingPipe.cpp:3186-3190: MSVC
   `_snprintf` returns -1 and leaves the buffer unterminated on truncation;
   the caller returns `cap` and the buffer is later printed with `%s`
   (3242-3243) - a potential out-of-bounds read in the log path when the delta
   line exceeds 768 bytes. Low severity (logging only).
3. **s_terrainSplatPS not dropped on device reset** - ReleaseBuildingPipeCaches
   (3717-3747) clears the PBR const/dedupe/TAC caches but not the lazy splat
   handle, and the one-shot `tried` flag (1332-1336) never retries. Same shape
   as the other shader handles (none are reset there), but this one is
   lazy-loaded, so a lost/failed shader is permanent for the session.
4. **Mirrored ambient floor** - treeWind.cpp:40-61 duplicates
   `BLD_AMBIENT_FLOOR`/`bldFloorAmbient` instead of sharing it (file-static in
   buildingPipe.cpp); documented KEEP IN SYNC, a drift risk.
5. **PBR `rs` snapshot ordering** - buildingPipe_saveRenderState (2673) runs
   AFTER the IBL re-assert block (2408-2445), so the PBR cb's restore hands
   back post-IBL values, not the true cb entry. The outer Switch
   (pipeExitAlphaMode + zwrite hand-back, 3320-3333) owns the real restore, so
   this is by design - but it is easy to misread.
6. **`main_normMapBuilding` channel convention** - the shader reads the normal
   map's alpha as x and green as y (`.wy`, buildingPipePS.hlsl:148). Documented
   in the shader, but it depends on the asset's channel packing; verify against
   the actual normal-map convention if this entry is ever compiled.
