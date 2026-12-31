# Deep audit DA5 — entities (chars / ragdoll / death-ragdoll / dismember)

Read-only audit. No code changed. All findings are from static reading; runtime impact is marked
*verified by code* vs *needs runtime check*. I cannot run the game from this lane.

## Scope

| File | Lines | Role |
|---|---|---|
| `src/entities/chars.cpp` | 1743 | SSS post-pass, ped render-state span, 0x7491C0 chain hook, RpClumpRender span |
| `src/entities/chars.h` | 93 | Ped contract API, PartType/PartSSSParams |
| `src/entities/ragdoll.cpp` | 660 | Alive-ped "ragdoll" = secondary-motion overlay + ped-pool LOD manager |
| `src/entities/Ragdoll.h` | 138 | Bone/manager types |
| `src/entities/PlantSurfPropMgr.h` | 32 | Stub header |
| `src/extras/ragdoll_death.cpp` | 1248 | Bullet death ragdoll (listed in the task as part of this subsystem) |
| `src/extras/ragdoll_death.h` | 144 | Bullet pool API |
| `src/extras/dismember.cpp` | 649 | Gib baking/rendering, blood, stump zero-scale |
| `src/extras/dismember.h` | 55 | Dismember API |

`ragdoll_death.*` and `dismember.*` live in `src/extras/`, not `src/entities/`; they are audited
here because the task names them. Total audited: **4,762 lines**.

Snapshot: entities/extras mtimes 2026-12-20 18:35–19:32 UTC. `src/core/main.cpp` was being edited
concurrently by another lane (mtime 20:23 UTC); its line numbers below are a 20:27 UTC snapshot and
are always paired with the symbol name.

## Verdict

- The ped span is the most carefully state-managed code in the directory (3-layer state capture,
  SEH fences, span hoisting). Its weak point is the **contract**: `pedOpaqueContract`/`pedAlphaTestEnable`
  gate *which lane* runs, not *whether* the code runs. `chars.h:64-67`'s "0/off leaves the state
  exactly as found" is false.
- The alive-ped ragdoll is a **motion overlay**, not a ragdoll: it never calls the bone solver code it
  carries (`RagdollBone::Init/CalcWldMat/BlendKeyframe/Limit` are unreachable), and it has **no toggle
  at all** while writing into real animation matrices for up to 24 nearby peds every frame.
- The death-ragdoll/dismember pair contains the audit's most dangerous code: raw geometry layout
  writes, an unbounded stack index, a gib atomic that is never attached to its clump, and absolute
  world positions passed as Bullet centre-of-mass-relative impulse offsets.

## Top 10

| # | ID | Issue | Where |
|---|---|---|---|
| 1 | R3 | Ragdoll bound to a raw `CPed*` with no pool/identity validation; never released when the ped read fails. A recycled ped slot gets driven by an old ragdoll, and one bad ped permanently consumes a pool slot. | `src/entities/ragdoll.cpp:575-590, 610-623, 534-549` |
| 2 | C1 | Ped contract is not a no-op when disabled: entry always forces ZWRITE/ZTEST/ZFUNC, runs `pipeForceAlphaBlock` and `chars_opaqueEnforce`; `pedOpaqueContract` only changes the exit. With `pedAlphaTestEnable=0` it force-enables blending. | `src/entities/chars.cpp:1225-1302, 1274-1283, 1286-1294, 1301`; `chars.h:64-67` |
| 3 | M1+M2 | Baked gib geometry requested with `0x11 | 0x100`, which is `TRISTRIP|NORMALS` plus an undefined bit: neither `rpGEOMETRYPOSITIONS` (0x2) nor `rpGEOMETRYTEXTURED` (0x4). The UV copy then indexes an `RwTexCoords` (8 B) array with `CVector` (12 B) stride — latent heap overflow the moment the textured flag is fixed. | `src/extras/dismember.cpp:296-298, 348`; `external/d3d9/rpworld.h:1289-1306`; `rwplcore.h:1371-1375` |
| 4 | M3 | `bool removeBone[32]` indexed by `hidx` (hierarchy node index) with only a `< 0` check → stack OOB write when a hierarchy has ≥32 nodes. | `src/extras/dismember.cpp:257-260` |
| 5 | M4 | The gib atomic is created but never added to the clump (`RpClumpAddAtomic` appears nowhere in `src/`), so the render loop's `ForAllAtomics` finds nothing and the baked mesh never draws; the geometry, atomic and frame are orphaned. | `src/extras/dismember.cpp:399-418`; `external/d3d9/rpworld.h:2990` |
| 6 | D9 | `applyImpulse(impulse, rel_pos)` is passed an **absolute world position** as `rel_pos` (Bullet semantics: offset from centre of mass) → torque with a kilometre-scale lever arm. | `src/extras/ragdoll_death.cpp:815, 831`; `src/extras/dismember.cpp:480`; `third_party/bullet/src/BulletDynamics/Dynamics/btRigidBody.h:334-341` |
| 7 | R1 | `Ragdoll_c::Init` sets `m_pPed` first and returns false on failure without clearing it; `IsActive()` is `m_pPed != nullptr`, so a failed init leaves the slot occupied forever and `AddRagdoll` refuses that ped forever. | `src/entities/ragdoll.cpp:203-231, 512-523`; `Ragdoll.h:97` |
| 8 | D4 | The death-ragdoll instance stores raw `pPed`/`pClump` and dereferences them every frame in `Ragdoll_ApplyPose`; nothing validates that the ped/clump still exist or still belong to the instance. | `src/extras/ragdoll_death.cpp:82-83, 1170-1228` |
| 9 | D1 | Death ragdolls activate for every dead ped in the pool with no distance/visibility test, and all 16 instances are stepped and pose-written every frame, on-screen or not. | `src/extras/ragdoll_death.cpp:966-1061, 411-423` |
| 10 | R4 | The secondary-motion overlay runs unconditionally from `RenderScene_before`; `Config::ragdollEnable` is documented and wired only for the death ragdoll. There is no key, menu row, or gate for this system. | `src/core/main.cpp:1951-1952, 5408`; `src/skygfx.h:663-664` |

## Findings

### A. chars.cpp / chars.h (10)

| ID | Sev | Finding | Where | Fix |
|---|---|---|---|---|
| C1 | High | Ped contract entry is unconditional; `pedOpaqueContract` gates only the exit restore, `pedAlphaTestEnable` selects a lane that always forces state. Header's "0/off leaves the state exactly as found" is contradicted. | `chars.cpp:1225-1302, 1274-1283, 1286-1294, 1301, 1332-1345`; `chars.h:64-67` | Wrap the whole entry/exit pair (depth trio, `pipeForceAlphaBlock`, enforce) in `if(config->pedOpaqueContract)`; when off, only capture and restore. Fix the header text either way. |
| C2 | Med | Two owners of the ped contract: `myDefaultCallback`'s ped branch and the chars span. Once the chars hook is installed, skinPipe atomics never reach the former; on frame 1 or after a re-patch they do. The two implementations can drift. | `chars.cpp:1571-1578, 1652-1678`; `main.cpp` `myDefaultCallback` ped block (snapshot 913-1117) | One owner: delete the main.cpp ped branch or have it call the chars span. Keep the shared ambient owner. |
| C3 | Med | Clump-span hook latch is set before installation; if the exe drifts or another mod re-hooked a site, it never retries (opposite of the 0x7491C0 path, which re-validates every frame). | `chars.cpp:1617-1635` | Set the latch only when `installed > 0`; re-validate like `chars_InstallPedContract`. |
| C4 | Med | `chars_init`/`chars_shutdown` have no callers in `src/`. The uninstall path is dead, so the 0x7491C0 and nine RpClumpRender patches are never removed (DLL detach calls `g_ragdollMan.Exit`/`Ragdoll_Shutdown` but not chars). | `chars.h:48-49`; `chars.cpp:1698-1743`; `main.cpp:5806-5811` | Call `chars_init` from main init and `chars_shutdown` from detach, or delete the dead API. |
| C5 | Med | Stage-0 resync is on by default and runs per ped atomic: a COM `GetTexture`+`Release` probe on every already-synced atomic, and the raster extension offset global is re-read every call. | `chars.cpp:1119, 1136-1218` | Cache the atomic's material texture → raster identity and skip the device probe; cache `0xB4E9E0` once at init. |
| C6 | Med | The SSS pass allocates two full-screen camera textures and runs 4 full-screen draws even when radius or strength clamps to 0 (blend factor 0 = no visible output). | `chars.cpp:545-562, 656-755` | Bail before `EnsureSSSRasters` when `strength == 0 || sssWidth == 0`; consider half-res blur rasters. |
| C7 | Med | SSS silently requires SSAO: `!config->ssaoEnable || !g_ssaoDepthTex` disables it even with `sssEnable=1`. The menu exposes SSS independently. | `chars.cpp:514-523` | A standalone depth path or a menu dependency hint; currently the coupling is undocumented outside this file. |
| C8 | Low | `sssPostProcessThreshold` is parsed, saved and menued but never read by any render path. | `skygfx.h:449`; `debugmenu_ui.cpp:2003`; no reader in `src/` | Wire it into the blur shader or remove it from config/menu. |
| C9 | Med | The whole classification/BRDF subsystem is dead: `chars_classifyByFrameName/Texture/Position/Atomic/Clump`, `chars_getPartParams`, `g_partSSSParams` have no callers; `chars_buildClassificationBuffer` is empty; `g_charsClassifyTex` is declared extern and never defined; `skinPBR` is created but never used. | `chars.cpp:54-267, 1704-1715`; `chars.h:80-93`; `pipelinecommon.cpp:1057` | Delete or finish; today it is maintenance surface and a broken header contract. |
| C10 | Low | Alpha-probe cache is 64 direct-mapped entries keyed by `geom >> 4`; collisions recompute and it is invalidated only on device reset/shutdown. | `chars.cpp:892-938, 1735` | Increase associativity or use a small open-addressed map; invalidate on model unload if a hook exists. |

### B. ragdoll.cpp / Ragdoll.h (9)

| ID | Sev | Finding | Where | Fix |
|---|---|---|---|---|
| R1 | High | Failed `Init` leaves `m_pPed` set → `IsActive()` true with no hierarchy cache/hierarchy setup; slot can never be reassigned and is only removed by the 60 m check. | `ragdoll.cpp:203-231, 512-523` | `m_pPed = nullptr` on every false return (RAII-style guard); have `AddRagdoll` roll back. |
| R2 | Med | Slot reuse does not reset the bone graph. `SetupBoneHierarchy` appends to `children[]` again; `numChildren` caps at 8 silently and old parents keep dangling children pointers. | `ragdoll.cpp:203-241, 452-472` | Reset `parent/numChildren/children` for all 32 bones at `Init` (or construct bones fresh). |
| R3 | High | No ped validity/identity check. If `Ragdoll_GetPedPosVel` fails, both the per-frame pass and the removal pass `continue`, so the instance is never released; pool slots are recycled by the game, so the ragdoll can end up animating a different ped. No SEH around the raw derefs. | `ragdoll.cpp:534-549, 575-590, 610-623` | Store the ped-pool index + a generation/reference and validate the slot; remove on failure. |
| R4 | Med | Always-on system: `ProcessAllPeds`+`Update` run every frame and `Init` at startup regardless of any config. `ragdollEnable` belongs to the death ragdoll. No menu row exists for this one. | `main.cpp:1951-1952, 5408`; `skygfx.h:663-664` | Add `pedMotionEnable` (default off while unproven), gate both calls. |
| R5 | Med | The motion overlay and the death ragdoll can target the same dead ped: the overlay has no state/dead check and runs first, the death ragdoll writes the same hierarchy matrices later. No exclusion or ownership. | `main.cpp:1951-1952` vs `2052`; `ragdoll.cpp:558+`; `ragdoll_death.cpp:1170-1228` | Skip peds owned by the death ragdoll (or merge the two managers). |
| R6 | Med | Friction is `vel *= 0.85` per Update call, independent of `deltaTime` → damping changes with frame rate. | `ragdoll.cpp:362-367` | `powf(0.85f, dt * 50.0f)` or an exponential decay with dt. |
| R7 | Med | Dead solver machinery: `RagdollBone::Init`, `CalcWldMat`, `BlendKeyframe`, `Limit` have no callers anywhere in `src/`; `SetupBoneHierarchy` exists only to feed `CalcWldMat`. The per-bone `RwMatrix`, quats and limits are unused memory in 24×32 bones. | `ragdoll.cpp:101-191, 452-472` | Delete the hierarchy/solver code or revive it deliberately; the overlay needs only tags and velocities. |
| R8 | Low | `RagdollQuatSlerp` returns the zero quaternion when `omega ≈ 0` (identical quats) or `≈ π`: `recipSinOmega` becomes 0 and both scales vanish. | `ragdoll.cpp:18-30` | Fall back to copying `from` when `sinOmega < 1e-6`. |
| R9 | Low | Hierarchy-index cache eviction: when all 24 slots are owned by other ragdolls, slot 0 is overwritten → that owner rebuilds next frame, thrashes every frame at full pool. | `ragdoll.cpp:77-97` | Store the cache slot index in `Ragdoll_c` and evict LRU/own only. |

### C. extras/ragdoll_death.cpp / .h (9)

| ID | Sev | Finding | Where | Fix |
|---|---|---|---|---|
| D1 | Med | Pool scan activates ragdolls for every dead ped in the world (no camera-distance or visibility test), and all instances are stepped/posed each frame. With 16 slots this both wastes physics and starves nearby deaths. | `ragdoll_death.cpp:966-1061, 411-423` | Distance/visibility gate at activation; skip simulation and pose for sleeping/off-screen instances. |
| D2 | Med | `dismemberState = new DismemberState()` happens before the clump/hierarchy/matrix validation; the three failure returns never delete it. | `ragdoll_death.cpp:431, 439-452, 464-468` | Allocate after validation, or use a smart owner in the instance. |
| D3 | Med | One static ground plane per instance at the ped's death Z, with no world geometry in the Bullet world: a corpse dying on a roof/slope floats at that height, and nothing collides with buildings. | `ragdoll_death.cpp:716-726` | Share one ground body and feed it real world collision (or use the game's collision); clamp plane to actual ground under the ped. |
| D4 | High | `pPed`/`pClump` are raw and unvalidated; `Ragdoll_ApplyPose` dereferences the clump hierarchy every frame. If the corpse is cleaned up or the clump rebuilt, this is a use-after-free or a write into an unrelated model. | `ragdoll_death.cpp:82-83, 1170-1228` | Store pool index + validate, capture hierarchy pointer with an ownership check, deactivate when the ped is gone. |
| D5 | Med | Two INI resolution schemes: ragdoll_death reads `".\ragdoll.ini"` (process CWD), dismember reads `<asipath>\ragdoll.ini`. Launched from another CWD, half the settings are ignored. | `ragdoll_death.cpp:145-157`; `dismember.cpp:118-136` | One shared `RagdollIniPath()` used by both. |
| D6 | Med | Time units disagree on the same clock: gib lifetime is `45.0` while the blood interval converts seconds with `* 1000.0f`, compared against `GetGameTime()` (`0xB7CB58`). One of the two is wrong by 1000×. | `dismember.cpp:113, 547, 622`; `ragdoll_death.cpp:1076-1080` | Use `CTimer__ms_fTimeStep`-consistent seconds (or ms) everywhere; define the unit in one helper. |
| D7 | Med | The "Death ragdoll" menu row writes `config->ragdollEnable`, but `g_ragdollDeathEnable` is assigned only once in `readIni`; toggling at runtime has no effect until reload. | `main.cpp:3968`; `debugmenu_ui.cpp:1714` | Apply the change at the menu write (or derive `g_ragdollDeathEnable` from config each frame). |
| D8 | Low | `Ragdoll_Init` builds the whole Bullet world and runs `Dismember_Init` even when `ragdollEnable=0`. | `main.cpp:5412`; `ragdoll_death.cpp:346-382` | Lazy-init on first activation. |
| D9 | Med | `applyImpulse(impulse, com)` / `applyImpulse(impulse*f, com)` pass an absolute world position where Bullet expects a COM-relative offset (`applyTorqueImpulse(rel_pos.cross(...))`) → enormous torque. Same bug in dismember's gib impulse. | `ragdoll_death.cpp:815, 831`; `dismember.cpp:480`; `btRigidBody.h:334-341` | Pass `btVector3(0,0,0)` for a central impulse, or `worldPoint - body->getCenterOfMassPosition()` for an off-centre hit. |

### D. extras/dismember.cpp (8)

| ID | Sev | Finding | Where | Fix |
|---|---|---|---|---|
| M1 | High | `fmt = 0x11 | 0x100`: 0x11 is `TRISTRIP(1)|NORMALS(0x10)`, 0x100 is not a geometry flag. `rpGEOMETRYPOSITIONS(0x2)` and `rpGEOMETRYTEXTURED(0x4)` are not requested, and no `rpGEOMETRYTEXCOORDSETS(1)` is passed. The later vertex/UV writes assume those arrays exist. | `dismember.cpp:296-298`; `rpworld.h:1289-1306, 1324` | `RpGeometryCreate(newIdx, newTris, rpGEOMETRYPOSITIONS|rpGEOMETRYNORMALS|rpGEOMETRYTEXTURED)` (0x16), plus texcoord-set count only if texCoords are really copied. |
| M2 | High | UV copy uses `CVector` (12 B) for both arrays; `RwTexCoords` is 8 B (two `RwReal`). Once texture coords exist this writes 4 B past each element → heap overflow. Today the write is skipped because M1 leaves `texCoords[0]` NULL. | `dismember.cpp:348`; `rwplcore.h:1371-1375` | Use `RwTexCoords` for both src and dst and copy `u,v` only. |
| M3 | High | `removeBone[hidx] = true` with `hidx` from `RpHAnimIDGetIndex`; only `hidx < 0` is rejected. A node index ≥ 32 writes past the stack array. | `dismember.cpp:257-260` | Size the array by the hierarchy's node count or clamp `hidx < 32`. |
| M4 | High | `RpClumpCreate()` then atomic/frame are wired to each other, but `RpClumpAddAtomic` is never called (no occurrence in `src/`). `Dismember_Render` iterates the clump's atomics, finds none, and skips every gib. | `dismember.cpp:399-418, 575-581` | `RpClumpAddAtomic(clump, atomic)` before returning. |
| M5 | Med | Resource ownership is incomplete: after `RpAtomicSetGeometry` the creator's geometry reference is never released; the geometry's default material is overwritten without releasing it; the atomic/frame are orphaned if the clump is destroyed. | `dismember.cpp:297-409` | Drop the extra geometry ref after set, release the replaced material, let the clump own atomic+frame. |
| M6 | Med | Hierarchy node index (`hidx` from `RpHAnimIDGetIndex`) and skin bone index (`indices[v*4]`) are treated as one domain (`removeBone[domBone]`, `boneWorld[boneIdx]`). They only coincide when skin bone order equals hierarchy node order. | `dismember.cpp:257-267, 335` | Map skin bone → hierarchy node explicitly (or use the hierarchy index for the removal test). |
| M7 | Med | The node→bone and node→flag tables disagree: node 5/6 (hands) set the arm-removed flags, bake a calf (`NodeToBone(5)=35`, `(6)=25`) and zero the arm bones. Unmapped node ids (1, 15-18) fall through to bone 5 (head) and sever the head. | `dismember.cpp:92-111, 429-442, 520-527` | One table mapping node → {flag, bone(s)}; reject unmapped nodes. |
| M8 | Low | `s_gibCount` drifts: the expired-slot reuse branch frees the gib but neither decrements nor increments the count, while the free-slot branch increments and `GibFree` decrements. | `dismember.cpp:168-190` | Increment on reuse or drop the counter (it is only used in logs). |

### E. PlantSurfPropMgr.h (1)

| ID | Sev | Finding | Where | Fix |
|---|---|---|---|---|
| P1 | Low | The stub declares only `ms_props`/`ms_numProps`, but render consumers use `CPlantSurfPropMgr::GetSurfProperties/Initialise/AllocSurfProperties/LoadPlantsDat` and `m_SurfPropPtrTab`. Either another upstream header wins include order or those TUs are excluded from the build; the stub's include guard `__PLANTSURFPROPMGR_H__` makes that order-dependent. | `PlantSurfPropMgr.h:27-30`; `PC_PlantsMgr.cpp:532`; `PC_PlantsMgr_overlay.cpp:748-1109` | Complete the stub from the upstream SA header or remove it and include the real one; do not keep a partial duplicate with the upstream guard. |

## Cross-system connections

- **Ped render state**: `chars.cpp` span ↔ `main.cpp` ped branch ↔ `pipelinecommon.cpp` `pipeEnter/ExitAlphaMode`, `pipeForceAlphaBlock`, `pipeEnter/Force/ExitCullMode` ↔ `postfx.cpp` `ImmediateModeRenderStatesStore/Set/ReStore`, `SaveRawGeomStates/RestoreRawGeomStates`. The chars pass is the only ped consumer that snapshots raw geometry states around its own post-pass.
- **SSS**: `postfx.cpp` front buffer + `DepthHook` INTZ + `GetScreenSize` + `chars_ReleaseDefaultPoolResources` from the device-reset path. The SSS pass is the only postfx consumer that temporarily swaps the camera raster and parks the depth hook.
- **Ped hooking**: `main.cpp:5596` installs `myDefaultCallback` at 0x7491C0; chars re-chains it at runtime; `dismember.cpp:607` calls 0x7491C0 directly, so gib rendering traverses the same chain.
- **Ragdoll systems**: `src/entities/ragdoll.cpp` (motion overlay, always on) and `src/extras/ragdoll_death.cpp` (Bullet death ragdoll, config-gated) both write `RpHAnimHierarchy` matrices for the same peds, in that order within `RenderScene_before`.
- **Dismemberment**: `ragdoll_death.cpp` owns the `DismemberState`, calls `Dismember_ProcessPed` at activation and `Dismember_ApplyZeroScale/SpurtBlood` every frame; `dismember.cpp` owns gibs and the Bullet bodies.
- **Duplicated game offsets**: `0xB74490` ped pool, CPed stride `0x7C4`, clump at `+0x18`, velocity `+0x44` appear in both `ragdoll.cpp:632, 547` and `ragdoll_death.cpp:1004, 438, 742`; `0x530`, `0x540`, `0x754` in ragdoll_death only. The two pool-iteration idioms (`bitfield free:1` vs `flags & 0x80`) are equivalent on MSVC but duplicated.

## Efficiency wins

1. `chars.cpp:545` — skip SSS raster creation and all four full-screen draws when `strength == 0 || sssWidth == 0` (currently still draws with blend factor 0).
2. `chars.cpp:437-458` — half-resolution blur rasters for a screen-space blur (large fill-rate win).
3. `chars.cpp:1139-1218` — stage-0 resync runs per atomic: cache the last material texture per atomic and skip the `GetTexture` probe when unchanged; cache `0xB4E9E0`.
4. `chars.cpp:892-938` — alpha probe: 64 direct-mapped entries thrash when more than 64 geometries are visible; a 2-way set or a hash map of ~256 removes per-frame full prelit scans.
5. `ragdoll.cpp:101-191, 452-472` — delete the unused bone solver/hierarchy (memory per 24×32 bones and per-Init setup).
6. `ragdoll.cpp:243-368` — four separate 32-bone passes (max speed, clamp, apply, friction) can be one pass; the friction pass runs even when the apply loop did nothing.
7. `ragdoll.cpp:374-381, 412-428` — `ApplyForce` does a linear 32-bone `FindBone` per call, 8 calls per ped per frame; the tag→slot mapping is fixed, so index directly.
8. `ragdoll.cpp:261` — `GetAnimHierarchyFromSkinClump` per active ragdoll per frame; cache it in `Ragdoll_c` keyed by clump.
9. `ragdoll.cpp:512-523, 651` — `FindForPed` runs twice per candidate (caller and `AddRagdoll`); pass the result in.
10. `ragdoll_death.cpp:716-726` and `590-623` — per-instance ground plane and per-instance shapes/bodies; share the ground body and the 11 capsule shapes across instances.
11. `ragdoll_death.cpp:1170-1228` — skip pose write-back for sleeping instances (state is already settled) and cache `RpHAnimIDGetIndex` per instance.
12. `dismember.cpp:510-536` — `ApplyZeroScale` recomputes the hierarchy and 9 `RpHAnimIDGetIndex` every frame per instance; cache indices in `DismemberState`.
13. `dismember.cpp:559-611` — `Dismember_Render` always pays `IMM_STORE/SET/RESTORE` even with zero gibs; early-out on `s_gibCount == 0`.
14. `ragdoll_death.cpp:1160-1162` — `Dismember_Update/Render` are called every simulated frame; `Update` is already gated, `Render` is not.
15. `ragdoll_death.cpp:1006-1022` — the `alreadyActive` scan is O(16) per dead ped per scan; a ped→instance map removes it (and helps D4).

## Legacy-path guarantee (ped contract must be a no-op when disabled)

**Verdict: FAIL.**

With `pedOpaqueContract=0` and `pedAlphaTestEnable=0` the span still:

- forces `ZWRITE=TRUE`, `ZTEST=TRUE`, `ZFUNC=LESSEQUAL` on all three layers (`chars.cpp:1274-1283`);
- runs `pipeForceAlphaBlock()` (`chars.cpp:1286`);
- runs `chars_opaqueEnforce(0)`, which sets `ALPHABLENDENABLE=TRUE`, `SRCBLEND=SRCALPHA`, `DESTBLEND=INVSRCALPHA`, `ZWRITE/ZTEST/ZFUNC` and `ALPHATESTENABLE=FALSE` on all layers (`chars.cpp:1023-1073, 1301`);
- still intercepts the atomic through the 0x7491C0 chain and the clump span (`chars.cpp:465, 1652-1678`);
- still runs stage-0 resync at its default (`chars.cpp:1141`).

`pedOpaqueContract` changes only the exit: `chars_opaqueRestore` vs a canonical GE@1 reset (`chars.cpp:1332-1345`). `pipeExitAlphaMode` additionally forces `ALPHATESTENABLE=TRUE` by design (`pipelinecommon.cpp:2015-2027`), so a disabled contract still leaves a canonicalized alpha-test state, not the entry state. If the intended baseline is the pre-chars `myDefaultCallback` ped branch, the extra delta is the unconditional ZTEST/ZFUNC force and the opaque enforce; if the baseline is "vanilla", the delta is the whole ped contract.

What *is* correctly gated: `pedTexResync` returns early when off (`chars.cpp:1141`), `pedCullMode=-1` skips the cull force (`chars.cpp:1245-1249`), `dualPassPed` gates the second leg (`chars.cpp:1499, 1529`), `sssEnable`/`sssPostProcessEnable` gate the SSS pass (`chars.cpp:494-503`), `skinEnhanceEnable` gates skin parameters (`chars.cpp:570-573`).

## Toggleability matrix

| Key | Default | Consumed at | Works at runtime? | Gap |
|---|---|---|---|---|
| `pedOpaqueContract` | 1 | `chars.cpp:1230, 1332` | Partial | Entry contract still runs; only exit differs |
| `pedAlphaTestEnable` | 1 | `chars.cpp:1231, 1301` | Partial | Both lanes force state; 0 force-enables blending |
| `pedCullMode` | -1 | `chars.cpp:1245-1256, 1527` | Yes | `pipeForceCullMode` re-assert per atomic even at -1 |
| `pedTexResync` | 1 | `chars.cpp:1141` | Yes | Per-atomic probe cost when on |
| `dualPassPed` | presets | `chars.cpp:1499`; `main.cpp` ped branch | Yes | Two implementations |
| `zwriteThresholdPed` | 128 | `chars.cpp:1539`; `main.cpp` ped branch | Yes | clamped 254 |
| `sssEnable` | 1 | `chars.cpp:494` | Yes | Ped hook still installed when off |
| `sssPostProcessEnable` | 1 | `chars.cpp:499` | Yes | Requires SSAO depth |
| `sssPostProcessThreshold` | 0 | none | **No** | Dead knob |
| `sssAmbientBoost` / `skinEnhanceEnable` / `skinSSSStrength` | 1 / 1 / 0.3 | `chars.cpp:565-573` | Yes | — |
| `ragdollEnable` | 1 | `main.cpp:3968` only | **No at runtime** | Menu row does not update `g_ragdollDeathEnable`; `Ragdoll_Init` runs regardless |
| Entity motion ragdoll | always on | `main.cpp:1951-1952` | **No key exists** | No config, no menu, no gate |
| Dismember enable | ragdoll.ini | `dismember.cpp:142` | ragdoll.ini only | Not in skygfx config/menu |

## Placement

- **One ped-render owner**: keep the span in `src/entities/chars.cpp` and delete `myDefaultCallback`'s ped block (or make it call the span). Keeping both is how C2 drifts.
- **State contract**: put the whole entry+exit pair behind `pedOpaqueContract`; the lever's name implies it.
- **Shared game offsets**: move `0xB74490`, CPed stride `0x7C4`, `+0x18` clump, `+0x44` velocity, `+0x530` pedState, `+0x754` bodypart into `src/rw/gta.h` (they are duplicated across `entities/ragdoll.cpp`, `extras/ragdoll_death.cpp`, `extras/dismember.cpp`).
- **Ragdoll ownership**: the motion overlay belongs to the ped animation path, not a "Ragdoll" class; either rename it (`PedMotion_c`) or merge it with the death ragdoll manager so one component owns `RpHAnimHierarchy` writes and can exclude dead peds.
- **Config plumbing**: add `pedMotionEnable` and a menu-apply path for `ragdollEnable`; expose `dismemberEnable` if it is meant to be user-visible.
- **INI**: one `RagdollIniPath()` in a shared header used by both extras readers.
- **Gib ownership**: fix in `dismember.cpp` (`RpClumpAddAtomic`, geometry ref, UV stride, flags) before reviving any dismember feature.
- **Plant stub**: complete or remove `src/entities/PlantSurfPropMgr.h`; it is not a ped subsystem and should not carry the upstream guard while being partial.

## Counts

- Files audited: **9** (5 in `src/entities/`, 4 in `src/extras/`), 4,762 lines.
- Findings: **37**.
  - High: **8** (C1, R1, R3, D4, M1, M2, M3, M4)
  - Medium: **22** (C2-C7, C9, R2, R4-R7, D1-D3, D5-D7, D9, M5-M7)
  - Low: **7** (C8, C10, R8, R9, D8, M8, P1)
- By file: chars.cpp/.h **10**, ragdoll.cpp/.h **9**, ragdoll_death.cpp/.h **9**, dismember.cpp/.h **8**, PlantSurfPropMgr.h **1**.
- Dead/unreachable code: `chars` classification+BRDF (**C9**), `RagdollBone` solver+limits (**R7**), `RagdollQuatSlerp` consumer path (**R8**).
- Verified contract violations: ped no-op guarantee (**C1**), ragdoll slot lifecycle (**R1, R3**), gib resource ownership (**M4, M5**), Bullet impulse semantics (**D9**).

Fix type: audit | Duration: 20:14-20:33 UTC (2026-12-20) | Files: docs/reports/deep-audit-entities.md
