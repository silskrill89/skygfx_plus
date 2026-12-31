# VF9 - Verification of today's extras changes

Read-only verification lane. Scope: `src/extras/texdb.cpp`, `src/extras/brdfLibrary.h`,
`src/extras/vehicles.cpp`, `src/extras/dismember.cpp`, `src/extras/ragdoll_death.cpp`
(plus `src/entities/ragdoll.cpp` as the pool-validation cross-check). Method: full file
reads, SDK/header cross-checks (`external/d3d9/`, `E:/SDKs/plugin-sdk-master`,
`E:/SDKs/gta-reversed`), and a parser simulation over the real game data files. The game was
not run; every verdict is static-analysis only.

**Snapshot note:** `texdb.cpp` was modified by another lane while this verification ran
(mtime 2026-12-21 00:22: a stochastic-view table was added around lines 739-797 and 1063-1067).
Line numbers below are from that snapshot. The claim-relevant code (split, parser, cached
reader) did not move.

## Claim table

| # | Claim | Verdict |
|---|-------|---------|
| 1 | surfaceType/materialType split with readers audited | PARTIAL |
| 2 | Name via `RwTextureGetName` + bounded copy | VERIFIED |
| 3 | `materialType=` legacy parse restored | PARTIAL |
| 4 | vehicles.ide/handling parser fixed (200 vehicles, drive types) | VERIFIED (flagged) |
| 5 | Gib atomic added to clump | VERIFIED |
| 6 | Geometry flags | VERIFIED |
| 7 | UV stride | VERIFIED |
| 8 | hidx bounds | PARTIAL |
| 9 | ms clock | VERIFIED |
| 10 | Bullet COM-relative impulses | PARTIAL |
| 11 | Ragdoll ped pool validation | PARTIAL |

## Evidence per claim

### 1. surfaceType/materialType split with readers audited - PARTIAL

- Split is real: `TexInfo` now has two independent `uint8`s, `materialType` and
  `surfaceType` (`src/skygfx.h:1156-1157`). `surfaceType` is derived from the filename at
  load (`texdb.cpp:591-599`), `materialType` from its own `materialType=` token
  (`texdb.cpp:554-563`), and duplicate-name merges keep both (`texdb.cpp:637-640`).
- `static_assert(NUM_SURFACE_TYPES <= 256)` protects the uint8 store (`texdb.cpp:9`;
  enum is 191 values, `brdfLibrary.h:258`).
- `surfaceType` reader is audited: `TexDbGetCachedSurfaceType` (`texdb.cpp:820-837`)
  range-checks the value, rejects 0, and only trusts it when `info->name` matches the
  queried texture name; the only other use is the bounded `GetBRDF()` in the receipt log
  (`texdb.cpp:89-90`, `brdfLibrary.h:494-498`).
- **Gap:** `materialType` has **zero readers** in the tree. The only readers that existed
  (in `chars.cpp`) were deleted in this same change (`git diff src/entities/chars.cpp`,
  removed `info->materialType != MATTYPE_NONE`), the `PARTTYPE` enum no longer exists
  anywhere, and grep over `src/` finds `materialType` only in `texdb.cpp` and its field
  declaration. The comment at `texdb.cpp:549-551` ("read by chars.cpp") is factually wrong.
  The claimed "readers audited" is not demonstrable for `materialType`.

### 2. Name via RwTextureGetName + bounded copy - VERIFIED

- `brdfLibrary.h:740-754`: `RpMaterial *mat`, `RwTextureGetName(mat->texture)` (real macro,
  `external/d3d9/rwcore.h:2629-2630` -> `(_tex)->name`), then
  `char name[rwTEXTUREBASENAMELENGTH + 1]` with `strncpy(..., rwTEXTUREBASENAMELENGTH)` and
  an explicit `name[rwTEXTUREBASENAMELENGTH] = 0`.
- `rwTEXTUREBASENAMELENGTH` is 32 and `name` is a 32-byte array in the real `RwTexture`
  (`rwcore.h:2356`, `:2400-2407`), so the copy is bounded and always terminated.
- The old hand-mirrored `RwTexture` struct is gone (grep: no local `struct RwTexture` in
  `src/`). Includes are the real `<rwcore.h>`/`<rpworld.h>` (`brdfLibrary.h:18-19`).

### 3. materialType= legacy parse restored - PARTIAL

- Parser is present and handles both symbolic and numeric values
  (`texdb.cpp:554-563`: vegetation/skin/cloth, else `clampU8(atoi(...))`), the token is
  merged across duplicate lines (`:639-640`), and a `materialType=`-only line now creates an
  entry (`:583`, `:598-599`).
- **Gap:** nothing consumes the value (see claim 1), and the shipped
  `E:/games/gtasa_skygfx_plus/models/texdb.txt` contains **0** `materialType=` lines
  (grep). The `SubsurfaceScattering.hlsl` the enum comment points at is deleted in this tree
  (`git status`: `D shaders/include/SubsurfaceScattering.hlsl`), so `MATTYPE_*` has neither
  data nor reader nor shader contract. The parse is restored, the legacy behaviour is not.

### 4. vehicles.ide/handling parser fixed (200 vehicles, drive types) - VERIFIED (flagged)

- `vehicles.cpp:247-267`: `sscanf` into fields, `trimInPlace` on every string field
  (`:254-260`), reject on `parsed < 8 || id < 400 || id >= 600` (`:250`), capacity guard
  (`:241`), section detection via `startsWithKeyword` (`:217-220`, `:233-240`) so a model
  name containing "cars"/"end" cannot flip the section.
- `vehicles.cpp:272-312`: whitespace tokenizer, `n < 17` reject (`:296`), `tokens[15]` must
  be F/R/4 (`:297-298`), `tokens[16]` P/D/E (`:299-300`), and every vehicle sharing a
  handling id is updated (`:303-309`, the old `break` is gone). Token positions match the
  game's own handling.cfg header (field Q = drive, R = engine; verified against a real
  BANSHEE line: token 15 = `R`, token 16 = `P`).
- Simulation over the real files: 212 `cars` entries; 12 have id >= 600 and are dropped, so
  exactly **200** are kept - matching the claim. 199/200 handling ids match; drive split is
  F=18, R=127, 4WD=54 (+1 default RWD).
- **Flag:** the `id >= 600` cutoff (`vehicles.cpp:250`, mirrored by `MAX_MODEL_ID 600` at
  `:78`) silently discards 12 real SA vehicles: picador(600), swatvan(601), alpha(602),
  phoenix(603), glenshit(604), sadlshit(605), bagboxa(606), bagboxb(607), tugstair(608),
  boxburg(609), farmtr1(610), utiltr1(611). Also `WAYFARE` (id 586) never matches
  handling.cfg's `WAYFARER`, so it stays RWD.

### 5. Gib atomic added to clump - VERIFIED

- `dismember.cpp:449-453`: `RpClumpAddAtomic(clump, atomic)` with a rollback path
  (`RpAtomicDestroy` + `RpClumpDestroy`) on failure; the atomic is wired to the clump's own
  frame at `:426-429`.
- Address `0x74A490` is confirmed by `E:/SDKs/plugin-sdk-master/plugin_sa/game_sa/RenderWare.cpp:2267`.
  `RpClumpDestroy` now goes through the verified `0x74A310` wrapper (`rw/gta.cpp:167`),
  replacing the old local `0x748C50` (`dismember.cpp:58-59`).

### 6. Geometry flags - VERIFIED

- `dismember.cpp:305-312`: `fmt = rpGEOMETRYPOSITIONS`, `|= rpGEOMETRYNORMALS` when source
  normals exist, `|= rpGEOMETRYTEXTURED | rpGEOMETRYTEXCOORDSETS(1)` when source texcoords
  exist; lock mask built to match (`rpGEOMETRYLOCKPOLYGONS|VERTICES|NORMALS|TEXCOORDS`).
- Matches `external/d3d9/rpworld.h:1293-1299` and `:1333-1337`. The old `0x11 | 0x100`
  (tri-strip + normals, no positions/texture, undefined 0x100) is gone.
- Minor: `rpGEOMETRYTEXCOORDSETS(1)` is redundant for a single set per the header docs
  (`rpworld.h:1280-1283`); `rpGEOMETRYTEXTURED` alone requests one set. Harmless.

### 7. UV stride - VERIFIED

- `dismember.cpp:365-372` copies `u`/`v` through `RwTexCoords*` instead of a 12-byte
  `CVector`. `RwTexCoords` is `{RwReal u; RwReal v;}` = 8 bytes
  (`external/d3d9/rwplcore.h:1371-1375`), so the overrun is fixed.

### 8. hidx bounds - PARTIAL

- Fixed in `BuildGibClump`: `if (hidx < 0 || hidx >= 32) return nullptr;`
  (`dismember.cpp:267`), matching the 32-entry `removeBone[]`/`boneWorld[]`.
- **Still unbounded:** `Dismember_ProcessPed` indexes `ma[hidx]` with only `hidx >= 0`
  checked (`dismember.cpp:500-502`), and `Dismember_ApplyZeroScale` indexes `ma[idx]` with
  only `idx < 0` checked (`:568-570`). Both indices come from `RpHAnimIDGetIndex` so they are
  normally valid, but there is no upper bound if the hierarchy changed after activation -
  and the death ragdoll keeps no pool identity to detect that (claim 11).
- Functional note: the 32 cap can reject legitimate hierarchy indices >= 32 (a ped
  hierarchy has more than 32 nodes), which silently downgrades a limb gib to the box path
  (`dismember.cpp:505`, `:542`).

### 9. ms clock - VERIFIED

- `dismember.cpp:116-121`: `GetGameTime()` now reads `CTimer::m_snTimeInMilliseconds`
  (`0xB7CB84`) and returns seconds. Confirmed by
  `E:/SDKs/plugin-sdk-master/plugin_sa/game_sa/CTimer.cpp:22`. The old `0xB7CB58` was
  `ms_fTimeStepNonClipped`, a per-frame delta (`CTimer.cpp:16`).
- Consumers are now unit-consistent: gib lifetime `(now - spawnTime) > lifetime` in seconds
  (`:190`, `:585`) and blood interval without the old `* 1000.0f` (`:662`).
- `ragdoll_death.cpp:1081-1085` still uses `0xB7CB5C` (`ms_fTimeStep`) / 50 for the physics
  delta; that is the project-wide convention (`main.cpp:2081-2082`) and is consistent with
  `ms_fTimeStep` being expressed in 1/50 s units.

### 10. Bullet COM-relative impulses - PARTIAL

- Fixed in `ragdoll_death.cpp:813-818` (hit body) and `:833-836` (spine): zero `rel_pos`
  with a comment explaining that `applyImpulse(impulse, rel_pos)` wants a COM-relative
  world offset.
- **Still broken in dismember:** `dismember.cpp:518` calls `body->applyImpulse(bImp, bPos)`
  where `bPos` is the body's absolute world origin (`:507`, `:513`), not a COM-relative
  offset. That produces `bPos.cross(impulse)` as torque - the exact bug fixed on the
  ragdoll side. The MASTER-TODO entry (`docs/MASTER-TODO.md:138`) lists both files and is
  only half addressed.

### 11. Ragdoll ped pool validation - PARTIAL

- Alive-ped ragdoll (`src/entities/ragdoll.cpp`) is well validated: pool pointer/null checks
  (`:119-124`), slot range + stride alignment (`:128-137`), and per-use re-validation of
  slot-free bit, slot generation (`m_uID`), ped pointer and finite positive health
  (`:196-209`, `:326-332`); binding is released in `Exit()` (`:371-380`) and on scan
  removal (`:769-780`). Stride `0x7C4` is correct: the pool is `CPool<CPed, CCopPed>` and
  `sizeof(CCopPed)` is `0x7C4` (`CCopPed.h:42`), not `sizeof(CPed)` (`0x79C`).
- Death ragdoll (`ragdoll_death.cpp`) only checks `pool && pool->storage && pool->flags &&
  pool->size > 0` (`:1005-1008`). It stores raw `pPed`/`pClump` (`ragdoll_death.h:82-83`),
  never re-validates generation/free-bit/health, and `Ragdoll_ApplyPose` writes
  `matArray[idx]` (`ragdoll_death.cpp:1209`) without any pool check. `pool->size` is also
  unbounded. This is the open MASTER-TODO item `docs/MASTER-TODO.md:141`.
- The dead-ped trigger itself is suspect, see flag F1.

## Flags (suspicious findings, not necessarily part of today's diff)

- **F1 (HIGH, pre-existing):** the death poll tests `pedState == 66 || pedState == 65`
  (`ragdoll_death.cpp:1018`), but `ePedState` has `PEDSTATE_DEAD = 55` and
  `PEDSTATE_DIE = 54` (`external` SDK equivalent `E:/SDKs/plugin-sdk-master/plugin_sa/game_sa/enums/ePedState.h:65-66`;
  gta-reversed agrees; offset `0x530` is correct, `CPed.h:468`). 65/66 are not valid states,
  so the death path likely never triggers. Not introduced by today's diff.
- **F2 (HIGH, pre-existing):** `CPed::m_nBodypartToRemove` (0x754) is an `ePedNode`
  (`RemoveBodyPart(ePedNode, ...)`, gta-reversed `Ped.cpp:3430`; default -1 at `:243`).
  `Dismember_ProcessPed` treats it correctly as a node (`dismember.cpp:467-480` with
  `NodeToBone`), but the hit-reaction block in `Ragdoll_Activate` indexes a 55-entry
  **eBoneTag** table with it (`ragdoll_death.cpp:740-742`, `:765-802`). Node 2 (HEAD) maps to
  bone 2 (PELVIS), etc. The comment at `:735` is wrong.
- **F3 (HIGH, pre-existing):** `DismemberState` is allocated at `ragdoll_death.cpp:431`
  before three early returns that set the instance INACTIVE without freeing it
  (`:439-442`, `:448-451`, `:464-467`); `Ragdoll_Deactivate` skips inactive slots, so it
  leaks. Open `docs/MASTER-TODO.md:153`.
- **F4 (MED):** `dismember.cpp:518` absolute-position impulse (see claim 10).
- **F5 (MED):** unbounded hierarchy indices at `dismember.cpp:500-502` and `:568-570`
  (see claim 8).
- **F6 (MED):** 12 SA vehicles dropped by the `id >= 600` filter and `MAX_MODEL_ID 600`
  (`vehicles.cpp:78`, `:250`).
- **F7 (MED):** `materialType` is now write-only; the comment at `texdb.cpp:549-551` claims
  a `chars.cpp` reader that no longer exists (and `PARTTYPE` is gone).
- **F8 (MED):** `InvalidateSurfaceTypeCache()` (`brdfLibrary.h:582`) still has zero callers,
  so the memo can serve stale classifications after a device reset/texture recreation.
  Same for `VehShaders_ResetSurfaceMemo` (`veh_shaders.cpp:311`).
- **F9 (MED):** the ped scan iterates `pool->size` with no upper cap and no SEH around the
  per-slot dereferences (`ragdoll_death.cpp:1008-1065`); a corrupt pool size or slot reads
  out of bounds. Also `Ragdoll_Activate`'s 256-bound at `:488` is arbitrary while
  `Ragdoll_ApplyPose` has no upper bound at `:1209`.
- **F10 (LOW):** two different `ragdoll.ini` resolution rules: `dismember.cpp:126-136`
  resolves via `asipath`, while `ragdoll_death.cpp:145-157` still opens `".\\ragdoll.ini"`
  from the CWD.
- **F11 (LOW):** the single `stepSimulation` is gated only on active ragdoll instances
  (`ragdoll_death.cpp:1093-1103`); when no instance is active but dismember gibs exist, the
  gib bodies stop stepping (they still expire by lifetime).
- **F12 (LOW/INFO):** `ClassifyGameplaySurface` (`brdfLibrary.h:731`) has no callers, and
  `veh_shaders.cpp:319-372` keeps a second, divergent copy of the car name table (defaults
  to `SURFACE_CAR_BODY` vs `SURFACE_DEFAULT` in `brdfLibrary.h:693`).

## Verdict summary

6 of 11 claims fully verified (name/bounded copy, 200-vehicle parse + drive types, gib
atomic in clump, geometry flags, UV stride, ms clock); 5 are PARTIAL - real fixes but
incomplete: the materialType split has no reader, hidx
bounding covers one of three sites, COM-relative impulses cover one of two files, and death
ragdoll pool validation is still absent. The most severe issues found (F1-F3) pre-date
today's diff but sit in the same code paths.
