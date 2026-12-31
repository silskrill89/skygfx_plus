# DA6 — Deep audit: `src/extras/` + `src/rw/`

READ-ONLY audit. No source file was modified.

**Scope (30 files, all read):**

- `src/extras/`: `texdb.cpp`, `veh_shaders.cpp`, `vehicles.cpp`, `wheels.cpp/.h`,
  `brdfLibrary.h`, `debugmenu_public.h`, `dismember.cpp/.h`, `ragdoll_death.cpp/.h`,
  `skygfx_bridge.cpp`
- `src/rw/`: `gta.cpp/.h`, `normalmap.cpp`, `normalmap_plugin.cpp`, `normmap_stubs.cpp`,
  `pipeplg.cpp`, `extendedplg.cpp`, `defaultFuncs.cpp`, `MemoryMgr.h`, `Pools.h`,
  `LinkList.h`, `ModuleList.hpp`, `ColData.h`, `HLSL_hook.cpp/.h`, `rtquat.h`,
  `rtslerp.h`, `rtanim.h`, `rphanim.h`

**Method:** every claim below is from the file contents, the vendored RW 3.6 headers in
`external/d3d9/`, the plugin-sdk headers under `E:\SDKs\plugin-sdk-master`, or the shipped
game data files under `E:\games\gtasa_skygfx_plus`. Build membership was checked against
`build/skygfx.vcxproj` (the file `tools/fast_build.py` builds).

**Counts**

| | |
|---|---|
| Files audited | 30 |
| Findings tracked | 36 (10 ranked + 26 secondary) |
| Memory safety (OOB / UAF / null / leak / uninit) | 12 |
| Wrong behaviour or wrong data | 8 |
| Conflicting definitions (same address/ID, two meanings) | 5 |
| Dead / duplicate / misplaced code | 8 |
| Hook-guard gaps | 2 |
| Config / toggleability | 1 |

---

## 1. Biggest issues, ranked

### 1. `GetGameTime()` is not a clock — gib lifetime and blood spurts are broken
`src/extras/dismember.cpp:113` reads `0xB7CB58` as "game time". plugin-sdk
(`CTimer.cpp:16`) identifies `0xB7CB58` as `CTimer::ms_fTimeStepNonClipped` — the
**per-frame delta** in 1/50 s units, not an absolute time. It is used as a timestamp:

- `dismember.cpp:170` and `:547` — `(now - spawnTime) > lifetime` with `lifetime` in
  seconds (`DISMEMBER_DEFAULT_LIFETIME 45.0f`, `dismember.h:14`). With a delta of ~1.0
  the difference never reaches 45 → gibs never expire.
- `dismember.cpp:621-623` — `(now - lastBloodSpurt) < g_bloodInterval * 1000.0f`
  (`0.2f * 1000 = 200`) → almost never spurs. The `* 1000` also shows the two call sites
  assume different units (seconds vs milliseconds) for the same global; at most one can
  be right.

**Best fix:** one helper returning seconds, e.g. accumulate
`CTimer__ms_fTimeStep / 50.0f` (the symbol already exists in `rw/gta.cpp:27`) into a
static, or add `CTimer::m_snTimeInMilliseconds` to `rw/gta.h`; then use plain seconds at
all three sites.

### 2. Hand-mirrored `RwTexture` layout reads the dictionary pointer as the texture name
`src/extras/brdfLibrary.h:646-680` (`GetSurfaceTypeFromMaterial`, called from the live PBR
building path at `src/render/buildingPipe.cpp:2659`):

```c++
struct RwTexture { void *raster; char name[32]; char mask[32]; };   // :655-659
```

The real RW 3.6 layout (`external/d3d9/rwcore.h:2400-2413`) is
`raster, dict, lInDictionary(8 bytes), name[32] at +0x10, mask[32]`. The local struct puts
`name` at `+0x04`, i.e. over `dict`, so `ClassifySurfaceTypeByName()` receives pointer bytes
as a string: wrong surface type for every building material, and an unbounded `strstri`
scan if those bytes contain no NUL. The 256-slot memo (`:669-679`) then caches the wrong
result keyed by texture pointer.

**Best fix:** `#include <rwcore.h>` (already on the include path) and use the real
`RpMaterial`/`RwTexture` types; delete both local mirrors.

### 3. `vehicles.ide` fields keep their leading whitespace, so every string compare fails
`src/extras/vehicles.cpp:233-234`:

```c++
sscanf(t, "%d, %31[^,], %31[^,], ...", &v->id, v->name, ...);
```

`trim()` is applied to the whole line (`:216`) but not to the captured fields. The shipped
file has tabs/spaces after every comma (`400,\tlandstal, \tlandstal, ...`, verified in
`E:\games\gtasa_skygfx_plus\data\vehicles.ide`), so `vehicleClass` is e.g. `"\tnormal"`,
`anims` `"\tnull"`, `handlingId` `"\tLANDSTAL"`. Consequently:
`:137` `strcmp(vehicleClass,"richfamily")`, `:150` `strcmp(anims,"truck")`,
`:157` `strcmp(anims,"van")`, and the handling-ID match at `:308` never match.

**Best fix:** trim each captured field right after `sscanf` (or parse with a tokenizer that
skips whitespace).

### 4. `handling.cfg` parser can never parse a line
`src/extras/vehicles.cpp:247-321`. The parser only starts after a line containing
`";@Handling"` (`:258`) and splits fields on `';'` (`:286`). The shipped `handling.cfg`
contains no `;@Handling` marker and the data lines are whitespace-separated with zero
semicolons (verified: `grep @Handling` → nothing; `sed -n 90p ... | tr -cd ';' | wc -c` → 0).
So `inHandling` is never true, `driveType`/`engineType` are never applied, `drive` stays
`VDRIVE_RWD` (`:239`). Knock-on: `IsVehicleFWDByID()` is always false → the FWD glass tint
(`veh_shaders.cpp:217`) never fires, and wheel selection always uses the RWD weights.

**Best fix:** tokenise on whitespace and treat the section header comment
(`; the next line is a handling line` / `HANDLING` block) as the section marker, or drop
the parser and derive drive type elsewhere (the game's own `CVehicle` handling data).

### 5. Gib atomic is never added to its clump → gibs never render, and everything leaks
`src/extras/dismember.cpp:391-418`. `BuildGibClump` creates `atomic` (`:391`), `frame`
(`:395`) and `clump` (`:399`), wires atomic→frame (`:404`) and sets the geometry (`:409`),
then returns `clump` (`:418`) without ever adding the atomic to it. There is no
`RpClumpAddAtomic` anywhere in `src/` (grep). `Dismember_Render` (`:576-581`) fetches the
first atomic from `g->clump` and skips when there is none, so no gib is ever drawn. The
atomic, frame, geometry (extra ref from `RpAtomicSetGeometry`) and cloned material leak on
every processed body part; `GibFree` only destroys the empty clump (`:199`).

**Best fix:** `RpClumpAddAtomic(clump, atomic)` before returning, and release the extra
geometry ref / material on the same ownership rules as the clump.

### 6. Unbounded bone index written into a 32-entry stack array
`src/extras/dismember.cpp:257-260`:

```c++
int hidx = RpHAnimIDGetIndex(hier, boneTag);
if (hidx < 0) return nullptr;
bool removeBone[32] = {}; removeBone[hidx] = true;
```

`hidx` is a hierarchy node index; for a full ped hierarchy it can exceed 32, and the only
check is `< 0`. Stack corruption in the death path.
**Best fix:** `if (hidx < 0 || hidx >= 32) return nullptr;` (or index a
`RwUInt8 removeBone[RAGDOLL_MAX_NODES]` bitset).

### 7. 12-byte copy into a 2-float texture-coordinate array
`src/extras/dismember.cpp:348`:

```c++
if (newTex && texCoords) ((CVector*)newTex)[nv] = ((CVector*)texCoords)[v];
```

`RwTexCoords` is `{float u, v;}` (8 bytes). Writing a `CVector` overwrites the next
vertex's UV and writes 4 bytes past the end of the buffer for the last vertex.
**Best fix:** `((RwTexCoords*)newTex)[nv] = ((RwTexCoords*)texCoords)[v];`.

### 8. Wrong geometry format flags for the gib mesh
`src/extras/dismember.cpp:296`: `unsigned int fmt = 0x11 | 0x100;` with the comment
"positions | norms | textured". Per `external/d3d9/rpworld.h:1291-1324`:
`rpGEOMETRYTRISTRIP = 0x01`, `rpGEOMETRYPOSITIONS = 0x02`, `rpGEOMETRYTEXTURED = 0x04`,
`rpGEOMETRYNORMALS = 0x10`, and texture-coordinate sets are
`rpGEOMETRYTEXCOORDSETS(n) = (n & 0xff) << 16`. So `0x11` requests **tri-strip + normals**
(no positions, no texture) and `0x100` is not a defined flag. Consequences: the triangle
list written at `:350-357` is interpreted as strips, and `newTex` (`:329`) is null so the
texcoord copy is silently skipped.
**Best fix:** `rpGEOMETRYPOSITIONS | rpGEOMETRYNORMALS | rpGEOMETRYTEXTURED`
(plus `rpGEOMETRYTEXCOORDSETS(1)` if the array form is used).

### 9. Two different addresses for `RpClumpDestroy`
`src/extras/dismember.cpp:55-56` calls `0x748C50`; `src/rw/gta.cpp:164-167` wraps
`0x74A310` and documents it as "real export (SI5 disasm; plugin-sdk RenderWare.cpp:2287)".
`PC_PlantsMgr_overlay.cpp` uses the `gta.cpp` wrapper. The gib cleanup paths
(`dismember.cpp:158, 177, 199, 497`) call the local macro, so at least one of the two
call sites jumps to the wrong function.
**Best fix:** delete the local macro and call the verified `gta.cpp` wrapper.

### 10. `DismemberState` leaks on every failed ragdoll activation
`src/extras/ragdoll_death.cpp:431` allocates `new DismemberState()` before three early
returns (`:439-442`, `:448-452`, `:464-468`) that set the instance back to
`RAGDOLL_DEATH_INACTIVE` without freeing it. `Ragdoll_Deactivate` only visits non-inactive
instances (`:885-886`), so the allocation is never released and the pool slot keeps a
dangling `dismemberState`.
**Best fix:** allocate after all three checks, or route the failures through one cleanup
label that deletes the state.

### 1b. Secondary findings (S1–S26)

| # | Where | Finding |
|---|-------|---------|
| S1 | `rw/normalmap.cpp:48-49` vs `rw/gta.h:399-400`, `rw/defaultFuncs.cpp:363` | `RSPIPE_PC_CustomBuilding_PipeID` and `..._DN_...` are swapped in `normalmap.cpp` (98/9C vs 9C/98). Harmless today (both values are tested at `:217`), wrong for any future single-value use. |
| S2 | `rw/normalmap.cpp:52` vs `rw/gta.cpp:67` | `gfNightState` and `CCustomBuildingDNPipeline__m_fDNBalanceParam` are the same address `0x8D12C0` under two names, used with opposite day/night semantics (`:327-354`). |
| S3 | `rw/normalmap.cpp:347-349` vs `rw/gta.cpp:53-58` | `VectorToSun[CurrentTimecycValue]` is unmasked in `normalmap.cpp` but `& 15` in `GetSunDirection`; one of the two indexes out of bounds or wraps wrongly. |
| S4 | `rw/normalmap.cpp:540-542` vs `render/vehiclePipe.cpp:4465` | Both jump-patch `0x5D5B80` with no chaining. `normalmap_tryAttach` runs later (game init), sees the existing `E9`, logs a warning and overwrites `CCarFXRenderer__IsCCPCPipelineAttached`; the legacy car-env-map predicate is silently lost while `normalMapEnable=1`. |
| S5 | `rw/defaultFuncs.cpp:49 + 82-87` | `envData` is initialised to `nullptr` and dereferenced (`envData->scaleX/texture/shininess`) whenever `material->surfaceProps.specular & 1`. Guaranteed crash if the DN pipe is wired up. Currently unreachable (see §6). |
| S6 | `rw/defaultFuncs.cpp:215-218` | `vertBuffer->Lock(...)` return value is ignored; `vertexData` is uninitialised and then tested, so a failed lock reads garbage. |
| S7 | `rw/defaultFuncs.cpp:429` | `specularLighting = lightMult*spec + lightMult*spec` — the second term duplicates the first. |
| S8 | `rw/defaultFuncs.cpp:76-90` | `texMat` is computed but never applied (`RwD3D9SetTransform` missing); `RwRenderStateSet(rwRENDERSTATETEXTUREADDRESS,...)` is issued twice identically (`:79-80`). |
| S9 | `rw/MemoryMgr.h:150-151` | `PATCH_JUMP` returns true immediately when the site already holds `E9`, skipping the target-executable check that the header comment (`:62-63`) promises; a drifted `E9` into data would be accepted. |
| S10 | `rw/MemoryMgr.h:210-216` | `Nop()` has no site verification (unlike `InjectHook`) and ignores `VirtualProtect` failure. |
| S11 | `rw/Pools.h:35-36, 77-91` | The default constructor leaves all members uninitialised; `Flush()` (also called from the destructor) then reads `m_nNumSlots` → UB if a default-constructed pool is destroyed. |
| S12 | `rw/Pools.h:137-149` | `New(int nHandle)` does not bounds-check the handle and its `while(!free) ++m_nFirstFree;` runs past the array when the pool is full. `Delete()` (`:151-157`) does not range-check either. |
| S13 | `rw/LinkList.h:41-59` | `Init()` called twice leaks the first array; `Shutdown()` frees the array but leaves the four list heads pointing into it (a later `Clear()`/`Next()` is UAF). |
| S14 | `extras/debugmenu_public.h:82-85` | `strchr(modulePath,'\\')` finds the first separator (`C:\`) not the last, so the fallback loads `C:\debugmenu` instead of the ASI's directory. `strrchr` is intended. |
| S15 | `extras/debugmenu_public.h:89-103` | Every `GetProcAddress` result is stored unchecked, then `isLoaded = true` unconditionally → a missing export is a null call from any `DebugMenuAdd*` wrapper. |
| S16 | `extras/wheels.cpp:23-35, 115` | The 10 weight rows are labelled in a different order than the `VGROUP_*` enum (`vehicles.cpp:16-32`: CLASSIC=3, LOWRIDER=4, LUXURY=5, TRUCK=6, VAN=7, UTILITY=8, EMERGENCY=9, BIKE=11...). Row 3 is labelled LOWRIDER but receives CLASSIC; `group >= 10` clamps BIKE/BOAT/AIRCRAFT/MILITARY to STANDARD. Also every query (`Wheels_SelectForVehicle`, `Wheels_GetEntry`, ...) has zero callers. |
| S17 | `extras/veh_shaders.cpp:161` vs `:150` | `SelectPaintType` can return 4 (Clearcoat), but `GetPaintPBR` clamps `paintType > 3` to 0, so Clearcoat is silently rendered as Gloss. |
| S18 | `extras/texdb.cpp:430, 544-555` | Texture plugin slots receive raw `TexInfo*` with no destructor registered (`:380` passes `nil`); `shutdownTexDB` deletes every `TexInfo` while textures may still hold the pointer. |
| S19 | `extras/texdb.cpp:429` | `if(sourceStochastic) info->stochastic = true;` mutates the shared table entry permanently (sticky), not just for this lookup. |
| S20 | `extras/ragdoll_death.cpp:147, 156, 163, 170` | `ragdoll.ini` is opened as `".\\ragdoll.ini"` (CWD) while `dismember.cpp:118-128` resolves it against `asipath`. If the process CWD is not the game directory the ragdoll half silently uses defaults. |
| S21 | `extras/ragdoll_death.cpp:93, 161-171` | `g_hitMassSqrtFactor` is never loaded and never read; `LoadJointIni` reads `"type"` twice into two buffers and never uses either. |
| S22 | `extras/ragdoll_death.cpp:1162` | `Dismember_Render()` (real D3D9 draw calls) is invoked from `Ragdoll_Simulate`, which runs in `RenderScene_after` (`main.cpp:2880`), not from the render list. |
| S23 | `rw/normalmap_plugin.cpp:1294` | 1328-line duplicate of the DK22Pac `.asi` with its own `DllMain` (see §6). |
| S24 | `extras/skygfx_bridge.cpp:55-56, 91-93, 124` | Own `DllMain`; `Bridge_SendCommand` copies `cmd.result` back immediately after zeroing it → `*result` is always 0, there is no wait for the consumer; `Bridge_Init` resets the shared read/write indices, dropping commands if a second process attaches. |
| S25 | `rw/HLSL_hook.cpp:7-17` | `CompileVertexShader` / `CompilePixelShader` are stubs that ignore their arguments and return `nullptr`; no caller exists. |
| S26 | `extras/veh_shaders.cpp:311`, `extras/brdfLibrary.h:556` | Both memo-invalidation functions (`VehShaders_ResetSurfaceMemo`, `InvalidateSurfaceTypeCache`) have zero callers, so the documented "drop on device reset" path never runs. |

---

## 2. Best fix + cross-system connections

**Best single fix: stop hand-mirroring engine structs; use the RW 3.6 headers already in
`external/d3d9/`.**

- It fixes #2 outright (the `RwTexture` mirror) and is the same root cause behind the
  `RpMaterial`/`RpGeometry`/`RpAtomic` offset mirrors in `dismember.cpp:223-253, 361-364`
  and `normalmap_plugin.cpp`'s local structs. One header include removes a whole class of
  drift bugs and makes `static_assert`-checked layouts possible (the project already uses
  `static_assert` for `CColourSet` in `rw/gta.h:327-335`).
- Cross-system reach of the individual fixes:
  - **#2** → `buildingPipe.cpp:2659` → `GetBRDF()` → `pipeUploadPBR()` c22/c23 → all PBR
    building shading; also `vehiclePipe.cpp:3674/3692` uses the same table.
  - **#1** → gib lifetime (#5), blood spurts, and any future use of "game time"; note
    `Ragdoll_Simulate` already uses the correct `ms_fTimeStep` (`ragdoll_death.cpp:1076`,
    `gta.cpp:27`), so only `dismember.cpp` is wrong.
  - **#3/#4** → vehicle DB → `veh_shaders` paint/glass/tire tables → `wheels.cpp` weights →
    `vehiclePipe.cpp:3616-3621`. All three extras consumers read the same broken DB.
  - **#5/#6/#7/#8** are all in one function (`BuildGibClump`): fixing them together makes
    gibs render and removes the memory corruption.
  - **#9** → shared with `PC_PlantsMgr_overlay.cpp`, which already uses the correct
    wrapper.
- Recommended fix order: #2 (highest reach, smallest diff), #1, #6/#7 (memory safety),
  #3/#4 (one parser rewrite), #5/#8, #10, #9.

---

## 3. Efficiency wins

1. **`brdfLibrary.h` is header-only with a 191-entry `static const` table** (`:260-482`),
   included by `buildingPipe.cpp`, `vehiclePipe.cpp` and `veh_shaders.cpp`. Each TU that
   references it gets its own copy (~6 KB of table + string literals). Move the table to
   one `.cpp` behind `const BRDFMaterial *GetBRDFTable()`.
2. **`wheels.cpp` is initialised at startup and never queried** (`vehiclePipe.cpp:471`
   calls `Wheels_Init`; no caller of any query exists). Dropping it saves the JSON parse,
   the 512-entry array and the 10-row table.
3. **`ragdoll_death.cpp:717-726`** creates one `btStaticPlaneShape` + `btRigidBody` ground
   plane per instance (up to 16). One shared static plane at Z=0 (or one per active
   instance) is enough.
4. **`ragdoll_death.cpp:1006-1060`** scans the whole ped pool every 4th frame; the debug
   branch at `:1051-1058` additionally formats and logs per 256 frames. A death hook (or
   reusing the game's entity list) avoids the scan entirely.
5. **`defaultFuncs.cpp:220-320`** re-scans the declaration array (`for(i=0; dcl[i].Usage != ...; ++i)`)
   for every attribute and again inside the vertex loops; the offsets are fixed once per
   geometry.
6. **`texdb.cpp:397`** `char *txdnames[65500]` = 256 KB of BSS and a 65 500-iteration free
   loop at shutdown (`:537-542`); a `std::vector`/map indexed by slot would be smaller and
   bounds-safe.
7. **`veh_shaders.cpp:376-393`** and `brdfLibrary.h:646-680` memos are good; their
   invalidation entry points are just never wired (S26).

---

## 4. Legacy-path guarantee

**Mechanisms that do preserve legacy behaviour**

- `normalmap.cpp:124-183`: the `0x5DA610` hook goes through a trampoline that executes the
  *complete* original body (stolen 10-byte prologue + re-emitted `jmp`), so the mid-body
  patches (`main.cpp:5357-5363`) still run.
- `normalmap.cpp:220-244`: `0x5D7F40` is chained (`s_prevCBPipeline`) onto whatever
  `buildingPipe.cpp:3317` installed; with no prior hook it reproduces the original game
  predicate (`:214-217`).
- `normalmap.cpp:414-428`: the `0x53D903` attach call is intercepted and chained
  (`InterceptCall`), so `main.cpp`'s `myPluginAttach` and the normal-map attach both run.
- `MemoryMgr.h:115-173`: `InjectHook` refuses drifted sites and leaves them byte-identical,
  so a wrong EXE build degrades to vanilla instead of corrupting code.
- `texdb.cpp:463-486`: the naked hooks preserve `eax`/`edx` and `:409` only writes the
  plugin slot when `texdbOffset > 0`.
- `normalmap.cpp:456-519`: attach is latched off after one failure (no repeated plugin
  registration).

**Where the guarantee breaks**

- **`0x5D5B80` (S4):** unlike `0x5D7F40`, this site is not chained. With normal maps
  enabled, `normalmap.cpp:542` overwrites `vehiclePipe.cpp:4465`'s predicate (or vice
  versa if install order changes), so the legacy car-env-map classification changes.
- **`0x5DA610`:** `normalmap.cpp:156-161` only accepts one exact 15-byte prologue, while
  `main.cpp:5266-5280`'s audit accepts 5/6/9-byte variants and would report "OK" for a
  variant the hook then refuses. Not a legacy break (the hook is skipped), but the audit
  and the hook disagree.
- **PDS plugin (`pipeplg.cpp:66-74`):** `PDSPipePluginAttach` returns 1 even when
  `RpAtomicRegisterPlugin` failed (offset not checked), so `pdsAtmCB` could later use
  offset 0.

---

## 5. Toggleability gaps

1. **Dismemberment has no config/debug-menu toggle.** `g_dismemberEnable` comes only from
   `ragdoll.ini [DISMEMBER] enable` (`dismember.cpp:81, 142`); there is no `Config` field
   and no mention of "dismember" in `debugmenu_ui.cpp`. The ragdoll side has
   `ragdollEnable` (`skygfx.h:664`).
2. **`Ragdoll_Init()` runs unconditionally** (`main.cpp:5386`) even with
   `ragdollEnable=0`: the Bullet world, the INI reads and `Dismember_Init()` are all
   created; only `Ragdoll_Simulate/Activate` are gated (`ragdoll_death.cpp:412, 964`).
3. **`ragdoll.ini` is read from two different locations** (S20) — the ragdoll half may
   silently ignore the user's settings.
4. **`wheels.cpp` has no toggle and no consumer** (S16).
5. **`texdb` has no toggle:** `hooktexdb()` is called unconditionally (`main.cpp:5726`)
   and `Mobile_details.txd` is loaded whenever present (`texdb.cpp:303-327`).
6. **Paint/glass/tire tables are hard-coded `static const`** (`veh_shaders.cpp:43-122`);
   only `vehAutoChrome` is exposed in the config. The chrome marker bit 3 written into
   `surfaceProps.specular` (`veh_shaders.cpp:461-463`) stays in the materials after the
   toggle is turned off (the function returns early at `:469`, but nothing clears it).
7. **Memo caches cannot be invalidated** (S26) although their comments say to call the
   reset on device reset.

---

## 6. Placement

- **`rw/normalmap_plugin.cpp` (1328 lines) is a dead duplicate.** It is the standalone
  DK22Pac `.asi` (own `DllMain` at `:1294`, own RW globals at `:431-445`, own INI reader
  `:37-68`) already reimplemented inside `normalmap.cpp` + `normmap_stubs.cpp`. It is
  excluded from the build (`build/skygfx.vcxproj:201`, commented out), but
  `premake5.lua:20` globs `src/rw/*.*`, so regenerating the project would compile it →
  duplicate `DllMain`, duplicate `RwEngineInstance` etc. Either delete it or move it out
  of the globbed tree.
- **`extras/skygfx_bridge.cpp`** has its own `DllMain` (`:124`) and is likewise globbed by
  premake but excluded from the vcxproj. Same risk.
- **`rw/HLSL_hook.cpp`** is a stub-only file with no callers and is not in the vcxproj.
- **`rw/defaultFuncs.cpp` (535 lines) has no live entry point:** `D3D9RenderNotLit` /
  `D3D9RenderPreLit` are only called from the other functions in the same file, and
  `DNInstance_default`, `CCustomBuildingDNPipeline__CreateCustomObjPipe`,
  `CCustomCarEnvMapPipeline__CustomPipeRenderCB` have no callers anywhere in `src/`
  (superseded by `buildingPipe.cpp`'s `*_PBR` / `*_Switch`). The null-deref at S5 only
  matters if this file is ever wired up.
- **`rw/rtquat.h`, `rw/rtslerp.h`, `rw/rtanim.h`, `rw/rphanim.h`** are stock RenderWare SDK
  headers (Criterion copyright). `rtquat.h:240-244` (`RtQuatSquareRootMacro` computes
  `result->imag.x` and then overwrites it) is an upstream quirk, not a local change.
- **`rw/normalmap.cpp` vs `rw/normalmap_plugin.cpp`:** keep `normalmap.cpp` (hooked,
  chained, latched, verified) as the single implementation.
- **`extras/brdfLibrary.h`** holds both the data table and the material classifier; the
  classifier is the only part needed by the render TUs, so splitting table/classifier
  would remove the per-TU table copies (see §3).

---

*End of DA6. No files outside this report were written.*

Fix type: audit | Duration: 20:14:21-20:27 UTC (2026-12-20) | Files: docs/reports/deep-audit-extras-rw.md
