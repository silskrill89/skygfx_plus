# Leak / Backend Hardening Audit — extras + entities

Scope (write set): `src/extras/vehicles.cpp`, `src/extras/wheels.cpp/.h`,
`src/extras/veh_shaders.cpp`, `src/extras/dismember.cpp`,
`src/extras/ragdoll_death.cpp/.h`, `src/entities/ragdoll.cpp`.

## Audit findings

### Stream handles / tables
- `vehicles.cpp`: `parseVehiclesIDE` / `parseHandlingCFG` open with `fopen` and
  `fclose` on every exit path (no early returns after open). Static
  `vehicleDB` / `byModel` tables own no heap. Satisfied.
- `wheels.cpp`: metadata `FILE*` is closed on the normal path; table is static.
  Early failures latched `g_wheelsInitialized = true` before checking the path /
  file open, so a later init could never retry. Fixed latch reset.

### Bullet world / instance ownership (`ragdoll_death.cpp`)
- `Ragdoll_Init` allocated config/dispatcher/broadphase/solver/world without
  cleanup on any partial allocation failure -> leaked all earlier helpers and
  left non-null pointers for the next retry. Fixed with `RagdollDestroyWorld()`
  called on every failure path and from `Ragdoll_Shutdown`.
- `Ragdoll_Shutdown` did not clear ped bindings for slots that were already
  inactive and left the handled-ped latch set; repeated init/shutdown now clean.
- `Ragdoll_Deactivate` returned immediately when `g_bulletWorld == nullptr`,
  leaving active instances with their Bullet shapes/bodies/joints/motion
  states, `groundShape` and heap `DismemberState` leaked and the slot stuck
  ACTIVE. Now frees everything through `RagdollReleaseInstanceBullet()`, which
  guards world removal calls but always deletes owned heap objects.
- `Ragdoll_Activate` failure cleanup only freed `DismemberState`; partial
  body/shape/constraint/ground allocations made before a failure would leak.
  Failure path now calls the release helper. Added null checks for shape,
  motion state, rigid body, constraint and ground allocations; failed body
  allocation frees its orphan motion state.
- `LoadRagdollConfig` reused mutable globals as defaults across repeated inits
  and accepted non-finite values; now restores built-in defaults first, rejects
  NaN/Inf INI floats and non-positive body masses.

### Dismember gibs (`dismember.cpp`)
- `Dismember_Shutdown` only released `active` slots; now releases every slot
  unconditionally and zeroes the structure (idempotent shutdown/re-init).
- `Dismember_ProcessPed`: added null checks/cleanup for box/motion-state/body
  allocation failures (were unchecked dereferences / leaked `gibClump`); added
  NaN/Inf guards for damage vector and bone position inputs.
- `Dismember_Render`: moved `IMM_SET()` inside the SEH `__try` so a fault in
  the immediate-mode set still runs `__finally { IMM_RESTORE(); }`.
- `ReadIniF`: rejects NaN/Inf INI values (prevented permanent gib lifetime /
  zero blood throttle corruption).

### Vehicle shader bridge (`veh_shaders.cpp`)
- `VehShaders_Init` latched `shadersInitialized` before checking `gameDir`;
  empty dir permanently disabled vehicle DB init. Now defers without latching.
- Paint-marker receipt memo keyed only on `RpAtomic*`; a recycled atomic address
  with a new geometry skipped receipt scanning. Memo now also keys geometry.
- Added null output-pointer guards on paint/light/glass/tire PBR getters and
  color generation; finite guards on dirt level, dirt application,
  saturation check and dirt clamping.

### Alive ragdoll overlay (`entities/ragdoll.cpp`)
- No heap allocations (static pools/caches); bindings released on `Exit()` and
  invalid bindings drop slots.
- Added NaN/Inf guards for `deltaTime`, `pedPos` and `pedVel` in
  `Update`/`ProcessMotion` (NaN delta previously bypassed `<= 0`).

### Vehicles init (`vehicles.cpp`)
- Added path truncation guards for both data paths and moved the `initialized`
  latch to the end of a successful init so early path failures do not latch a
  permanently empty DB.

## Preserved semantics
- Receipts (`[LensPolicy]`, `[PaintMark]`, `[RagdollDeath]`, `[Dismember]`)
  untouched; paint marker receipt budget/format unchanged.
- Table contents, defaults, `legacyFaithful` paths untouched (none read here).

## Validation

Command: `python tools/fast_build.py --fastest`
Result: exit code 0; MSBuild Release|Win32 OK; deployed
`E:\games\gtasa_skygfx_plus\skygfx.asi` = 2,923,008 bytes.

Notes:
- First invocation failed in `src/core/main_scene.cpp` (`sZTest` / `sZWriteRw` /
  `sVtxAlphaRw` undeclared) while another lane was mid-edit; not in this write
  scope and fixed by that lane. Second invocation MSBuild succeeded but deploy
  hit `PermissionError: ... skygfx.dll` due concurrent lane lock. Retried after
  MSBuild cleared; final invocation passed cleanly.
- All scoped objects compiled (`vehicles.obj`, `wheels.obj`, `veh_shaders.obj`,
  `dismember.obj`, `ragdoll_death.obj`, `ragdoll.obj`).

Fix type: hardening | Duration: 2026-12-24 07:33-07:41 UTC | Files: src/extras/vehicles.cpp, src/extras/wheels.cpp, src/extras/veh_shaders.cpp, src/extras/dismember.cpp, src/extras/ragdoll_death.cpp, src/entities/ragdoll.cpp, docs/reports/leak-audit-extras-entities.md
