# Material classification, unified

Status: design report (UN4 lane, read-only). Sources: current tree at `C:\Dev\shaisse_hub\skygfx_plus`, the
shipped `E:\games\gtasa_skygfx_plus\models\texdb.txt` (16,620 texture names) and the recorded
`skygfx_dbg.log` from the last run.

## 0. Summary

There is no single material classifier today. A texture's "what is it" answer is computed by at least
seven independent mechanisms, in four different vocabularies, with five different caches and three
different defaults. Two of the name tables (`brdfLibrary.h` and `veh_shaders.cpp`) are near-verbatim
copies: over all 16,620 shipped texdb names they agree on every name that *both* recognize
(0 non-default disagreements) and differ only in their fallback and in a handful of extra vehicle
patterns. The alpha classifiers are two literal copies of the same algorithm (including two copies of
the DXT decoders), differing only in cache-key strictness.

The `MaterialType` ("part") classifier is dead end-to-end: the shipped texdb has **0** `materialType=`
lines, no C++ or shader consumes `TexInfo::materialType`, and the only trace of intent is a comment in
`ps2BuildingSSSVS.hlsl` saying the value should arrive in `c29.y` - which no C++ uploads.

The proposal is one `MaterialRecord` per texture, produced at texture bind/load, stored in `TexInfo`
(with identity guards), and exposed through the existing APIs as thin adapters so no consumer changes at
once.

## 1. Current classifier map

### C1 - TexInfo::surfaceType (load-time name cache)

- Producer: `src/extras/texdb.cpp:605` `ClassifySurfaceTypeByName(filename)` (alias of
  `ClassifyVisualSurface`, `brdfLibrary.h:699`), stored at `texdb.cpp:611` into `TexInfo::surfaceType`
  (`skygfx.h:1197`, `uint8`).
- Input: texture file name from `texdb.txt`. Output: `SurfaceType` (BRDF table index).
- Vocabulary: `SurfaceType` (`brdfLibrary.h:36-259`, merged surfinfo/plants/procobj/vehicle list).
- Cache: the `TexInfo` itself (one per name, affiliate/sibling-resolved).
- Consumers: `TexDbGetCachedSurfaceType` (`texdb.cpp:833`) -> `GetSurfaceTypeFromMaterial`
  (`brdfLibrary.h:740`) -> building PBR constants `c22/c23` (`buildingPipe.cpp:4199-4213`) and the
  classify MRT draw (`buildingPipe.cpp:4563`, `PipeChain_ClassifyBegin`, `postfx.cpp:9074`).
- Guard: the cache is only trusted when `_stricmp(info->name, texName) == 0` (`texdb.cpp:849`),
  because affiliate resolution can bind a texture to another entry.

### C2 - BRDF visual + gameplay classes (pure name function)

- Producer: `ClassifyVisualSurface` (`brdfLibrary.h:685`) over the ordered `g_brdfNameRules`
  (`brdfLibrary.h:606-679`), and `ClassifyGameplaySurface` (`brdfLibrary.h:731`) =
  `GameplayClassFromVisual` (`brdfLibrary.h:708`, identity for world classes, car classes projected
  onto the SA surface they behave like).
- Input: name string. Output: visual class (`SurfaceType`) and gameplay class (`SurfaceType`).
- Cache: `brdfClassCache` direct-mapped memo keyed by `RwTexture*` + first 15 name chars
  (`brdfLibrary.h:564-589`), invalidated by `InvalidateSurfaceTypeCache()` on pipe release/reset.
- Consumers: `GetSurfaceTypeFromMaterial` (building PBR, as above). The gameplay projection has **no
  consumer in this tree** - it is a contract waiting for a consumer (collision/audio/particles would
  be the game-side users).

### C3 - Vehicle surface classifier

- Producer: `surfaceTypeClassify` (`src/extras/veh_shaders.cpp:323`) behind
  `VehShaders_GetSurfaceType` (`veh_shaders.cpp:380`), with its own memo
  (`SurfaceMemoEntry`, `veh_shaders.cpp:313-318`).
- Input: name. Output: `SurfaceType`, **defaulting to `SURFACE_CAR_BODY`** for unknown names.
- Extra rules not in C2: `tail_light`, `rear_light`, `brakelight`, `brake_light`, `vehiclelights`
  -> headlight, `grunge` -> dirt.
- Consumers: `vehiclePipe.cpp:1842` (`surfType`, one per mesh) -> BRDF override `vehiclePipe.cpp:2456,
  2474`; `VehShaders_IsGlassTexture` (`veh_shaders.cpp:260`) for the glass guard; tire/headlight/
  taillight helpers (`veh_shaders.cpp:244-257`). It never reads `TexInfo`.
- Note: `VehShaders_FrameNameIsChrome` (`veh_shaders.cpp:471`) is a further name classifier, over
  *frame node names*, that promotes a material to `SURFACE_CAR_CHROME`.

### C4 - TAC (texture alpha class), two copies

- Building: `src/render/buildingPipe.cpp:3063-3330` (`bldClassifyTextureAlpha`, enum at 3074,
  512-entry cache at 3195, last-classified memo at 3310). Consumers: PBR building callback
  (`buildingPipe.cpp:4055-4077`), gated by `config->texAlphaClassify` (default 1,
  `main.cpp:4603`).
- Vehicle: `src/render/vehicle_state.cpp:221` (enum `vehicle_state.h:51`, 512-entry
  `s_vehAlphaCache` `vehicle_state.h:58`). Consumers: `vehiclePipe.cpp:2763` alpha test/blend
  reconcile, plus diagnostics at 1864/2136.
- Input: pixels of the top mip of the raster's D3D9 texture (sampled grid, DXT decoded by hand).
  Output: `TAC_UNKNOWN/OPAQUE/CUTOUT/FADED`.
- Divergences between the twins: the vehicle cache keys on `nameHash` as well (recycled pointers), and
  does **not** cache a transient lock failure; the building cache does both differently (no name hash,
  caches `UNKNOWN` after a lock failure until the next release).

### C5 - MaterialType ("part type")

- Producer: `texdb.cpp:568-577` from the `materialType=` token; field `TexInfo::materialType`
  (`skygfx.h:1196`), enum `MaterialType` (`skygfx.h:1174-1180`).
- Consumers: **none**. `grep materialType|MATTYPE_` over `src/` hits only `texdb.cpp`, `skygfx.h` and
  the log receipt. `chars.cpp` has no classification code at all today (it only forwards the detail-pool
  reset to texdb, `chars.cpp:1965-1971`). The shipped `texdb.txt` has 0 `materialType=` lines, so the
  field is 0 for every texture in practice. `ps2BuildingSSSVS.hlsl:3` expects it in `c29.y`, but
  `buildingPipe.cpp:4037` uploads only `colorScale` into `c29.x`.

### C6 - TexInfo::alphamode (declared alpha)

- Producer: `texdb.cpp:534-535` from `alphamode=`; field `TexInfo::alphamode` (`skygfx.h:1191`).
- Consumers: **none** in `src/`. The shipped `texdb.txt` declares it on **1,872** textures.
- This is the "declared alpha" that C4 (measured alpha) implicitly overrides or ignores.

### C7 - BuildingMaterials profile table (dormant)

- `src/render/building_materials.h:237` `BmClassifyName` -> `BM_*` classes (`BM_OTHER..BM_WINDOWGLOW`,
  17 classes), INI-overridable from `skygfx_materials.ini [Textures]`, own pointer+name caches.
- Consumers: **none**. `buildingPipe.cpp:4-5` records that it was dropped because the `c112-c116`
  upload had no shader consumer. It still compiles into no TU (header only, no includes).
- It is a sixth material taxonomy (`BM_*`), richer than `SurfaceType` for FX/window-glow profiles.

### C8 - Adjacent, not material classifiers (for scope)

- `TreeAlpha_*` (`treeWind.*`) - per-atomic tree cutout/lighting profile, consumed by all building
  callbacks.
- `dismember.cpp:555` body-part name table (`TORSO/HEAD/L_ARM/...`) - a part classifier, but for
  dismemberment geometry, unrelated to texture materials.
- `pipeForceAlphaBlock` / legacy material-alpha + vertex-alpha decisions - still the primary alpha
  input whenever TAC is `UNKNOWN`.

### Who consumes what

| Result | Consumers |
|---|---|
| `TexInfo::surfaceType` (C1) | building PBR constants, classify MRT; nothing on the vehicle/PS2/Xbox paths |
| BRDF visual class (C2) | building PBR (fallback), classify MRT |
| BRDF gameplay class (C2) | none |
| Vehicle surface class (C3) | vehicle PBR BRDF, glass guard, tire/light helpers, debug receipts |
| Frame-name chrome (C3b) | vehicle PBR chrome promotion |
| TAC (C4) | building PBR blend/alpha-test, vehicle PBR blend/alpha-test |
| `materialType` (C5) | none |
| `alphamode` (C6) | none |
| `BM_*` (C7) | none |

## 2. Where the classifiers disagree

### 2.1 Quantitative (all 16,620 shipped texdb names)

Running the two name tables over every texdb name:

- 15,849 names (95.4%) get a different answer from C2 vs C3.
- But **0** of those disagreements involve a non-default class on both sides. Every disagreement is
  one of:
  - C2 says `SURFACE_DEFAULT` while C3 says `SURFACE_CAR_BODY` (13,093 names): purely the different
    fallback. C3's caller only ever sees vehicle textures, so it can afford "body"; C2 cannot.
  - C2 has a world rule C3 lacks (grass 466, bar/metal-gate 393, road 273, wood 231, concrete 220,
    metal 212, rock 179, fence 139, tile 127, plant 82, lamp post 79, sand 64, paint 63, ...). These
    are names C3 would call `CAR_BODY` if it ever saw them - it does see some (wood/leather interiors).
  - C3 has a vehicle rule C2 lacks: `vehiclelights`, `tail_light`, `rear_light`, `brakelight`,
    `brake_light`, `grunge`.

So the two tables are copies with different defaults; unifying the rule list is mechanical, the
default split is the behavioral decision.

### 2.2 Sample of real texture names

`brdf` = C2, `veh` = C3, `TAC` = measured (from `skygfx_dbg.log` where present), `texdb` = declared
metadata, `BM` = dormant C7, `part` = C5 (always none today).

| Texture | brdf (C2) | veh (C3) | TAC (C4, measured) | texdb (C6) | BM (C7, dormant) | Disagreement |
|---|---|---|---|---|---|---|
| `vehiclelights128` | Default | Car Headlight (167) | OPAQUE | - | Wall | brdf misses the shared front/rear lens; TAC says the alpha channel is unused, so the lens is drawn opaque either way |
| `brakelight128` | Default | Car Taillight | n/a | - | Wall | C2 has `taillight`/`light_rear` but not `brakelight`/`tail_light`/`rear_light` |
| `vehiclegrunge256` | Default | Car Dirt (172) | OPAQUE | - | Fx Dirt | dirt overlay gets no dirt BRDF on the building path; measured alpha unused |
| `vehiclepoldecals128` | Default | Car Body (default) | FADED (zero=1468, partial=379) | alphamode=2 | Fx Shadow | decal: body-paint BRDF + blended alpha; TAC and alphamode agree it must blend, name rules say paint |
| `vehiclegeneric256` | Default | Car Body | OPAQUE (both 512x512 X8R8G8B8 and 256x256 DXT1) | - | Wall | four-way: name says body, TAC says opaque, material alpha=102 says translucent, glass fallback demotes it (log: `BODY-named glass -> opaque path`) |
| `copcarla92interior128` | Default | Car Body (160) | OPAQUE | - | Wall | interior material gets body clearcoat |
| `primo92interior128` | Car Wheel | Car Wheel | n/a | - | Wall | `rim` matches inside `p**rim**o`; same accident as basket rims |
| `Bow_Grimebrick` | Car Wheel | Car Wheel | n/a | - | Fx Dirt | `rim` matches inside `g**rim**e` (the documented "rim claims grime" shadowing); BM says dirt |
| `wallTrim2` | Car Wheel | Car Wheel | n/a | - | Wall | `rim` beats `trim` in both tables; the `trim` rule is unreachable |
| `bark04s64` | Metal Gate | Car Body | n/a | - | Wood (`bark`) | logged receipt: Metal Gate for bark; BM knows `bark` is wood |
| `ab_window_plastic` | Car Glass | Car Glass | n/a | - | WindowGlow | logged: `window` beats `plastic`; BM would treat a window as glow glass |
| `black256_intclotheshiphop` | Transparent Cloth | Car Body | n/a | - | Wall | logged: cloth class on a clothing texture that also has car-body BRDF on the vehicle path |
| `a51_glass` | Car Glass (164) | Car Glass | n/a | - | Glass | logged: building glass gets the *vehicle* glass class |
| `ah_dirt1` | Car Dirt | Car Dirt | n/a | - | Fx Dirt | logged: building dirt gets the *vehicle* dirt class |
| `Sprunk_postersign1` | Lamp Post | Car Body | n/a | - | Wall | `post` matches inside `poster` |
| `cw2_mounttrailblank` | Metal Gate | Car Body | n/a | - | Wall | `rail` matches inside `t**rail**` |
| `taxi92wheel64` | Car Wheel | Car Wheel | OPAQUE | - | Wall | name classifiers agree, alpha says no alpha channel at all |
| `leather_seat_256` | Car Leather | Car Leather | n/a | - | Wall | both name tables say car leather for a world/interior texture |
| `green_glass_64` | Car Glass | Car Glass | n/a | alphamode=2 | Glass | 1,872 textures declare an alpha mode that nothing reads |

TAC rows are measured from the log; `n/a` means the building-path receipt was not enabled in that run
(`[TACstat]` requires `diagLevel <= 0`) and the texture was not seen on the vehicle path.

### 2.3 Structural disagreements

1. **Different default per context**: `Default` vs `Car Body`. Same name, two BRDFs.
2. **Different rule sets**: light lenses and grunge exist only in C3; world materials only in C2.
3. **Different order pathologies shared by both**: `rim` before `trim`, `bar` before `bark`, `post`
   before `poster`, `rail` before `trail`.
4. **Alpha declared vs measured vs material**: `alphamode` (declared, unread), TAC (measured, per
   raster), material alpha + vertex alpha (legacy). TAC can override both the other two.
5. **Part type has no data and no consumer**: `materialType` is an enum, a parser branch and a zero.
6. **Vehicle-specific classes leak into the world path**: `a51_glass` -> `Car Glass`,
   `ah_dirt1` -> `Car Dirt`, `admiral92wheel64` -> `Car Wheel` for a building texture.
7. **Per-texture vs per-name**: TAC is a property of the raster (the log shows `vehiclegeneric256`
   as both 512x512 X8R8G8B8 and 256x256 DXT1), the name classifiers are properties of the string.

## 3. The unified record

### 3.1 Shape

One record per texture, stored in `TexInfo` next to the existing fields (`skygfx.h:1183`). Everything
is fixed-size POD so the existing `memset`/copy semantics of `TexInfo` (including the stochastic view
copy, `texdb.cpp:787`) keep working.

```c
// Vocabularies stay the existing enums:
//   material class : SurfaceType        (brdfLibrary.h:36, 0..NUM_SURFACE_TYPES-1)
//   surface type   : SurfaceType        (SA gameplay projection)
//   alpha class    : TAC_*              (opaque/cutout/faded/unknown)
//   part type      : MaterialType       (none/skin/cloth/vegetation; extend later)

enum RecordSource {                 // bitmask, uint16
    RS_NAME_BRDF    = 1 << 0,        // shared ordered name table
    RS_NAME_CONTEXT = 1 << 1,        // vehicle/building context rule
    RS_TEXDB_TXT    = 1 << 2,        // texdb.txt metadata (alphamode=, materialType=, affiliate=)
    RS_ALPHA_SAMPLE = 1 << 3,        // TAC pixel sampling
    RS_INI_OVERRIDE = 1 << 4,        // skygfx.ini / skygfx_materials.ini override
    RS_AFFILIATE    = 1 << 5,        // inherited through affiliate/sibling resolution
    RS_PED_TXD      = 1 << 6,        // ped/player TXD dictionary
    RS_FRAME_NAME   = 1 << 7,        // frame-node name (vehAutoChrome)
};

enum RecordConfidence {             // 2 bits per field, packed
    RC_NONE = 0, RC_GUESS = 1, RC_STRONG = 2, RC_EXACT = 3
};

struct MaterialRecord {
    uint8 materialClass;    // SurfaceType: visual/BRDF class
    uint8 surfaceType;      // SurfaceType: SA gameplay class (projection of materialClass or explicit)
    uint8 alphaClass;       // TAC_*: measured top-mip alpha class
    uint8 partClass;        // MaterialType: skin/cloth/vegetation/none
    uint16 source;          // RecordSource bits that contributed
    uint8 confidence;       // packed 2 bits per field: class | surface<<2 | alpha<<4 | part<<6
    uint8 flags;            // bit0 nameFieldsValid, bit1 alphaValid, bit2 explicitOverride
    uint32 nameHash;        // FNV-1a(case-folded name) the record was computed from
    uint32 alphaStamp;      // hash(RwRaster*, IDirect3DTexture9*, w, h, fmt) the alpha was measured on
};
```

Added to `TexInfo`:

```c
MaterialRecord material;    // unified classification
```

That is 16 bytes per TexInfo entry (plus padding), acceptable for a table bounded by the number of
distinct texture names.

`alphaStamp` is the key insight for correctness: the alpha class is measured from a D3D9 texture, and a
device reset or texture stream-out can recreate that texture under the same RwTexture. Hash the full
identity (raster, D3D texture, size, format) and revalidate before trusting `alphaClass` - this is the
same identity both current TAC caches key on, minus their inconsistency. The name fields are
revalidated with `nameHash` against the queried texture's name (the same rule as
`TexDbGetCachedSurfaceType`, `texdb.cpp:849`).

### 3.2 Precedence and confidence

Highest wins, per field:

| Priority | Source | Confidence |
|---|---|---|
| 1 | Explicit INI override (`[Textures]` in `skygfx_materials.ini`, future material overrides in `skygfx.ini`) | EXACT |
| 2 | `texdb.txt` authored tokens (`materialType=`; `alphamode=` only as an alpha *hint*, never over a measured TAC) | EXACT for that field |
| 3 | Measured alpha sampling (TAC) for `alphaClass` | EXACT (measured), but only for the matching `alphaStamp` |
| 4 | Context name table (vehicle/building-specific rules) | STRONG |
| 5 | Shared name table | STRONG |
| 6 | Affiliate/sibling inherited metadata | GUESS for class fields (name may differ), STRONG for detail/dualPass |
| 7 | Enum defaults (`Default`, `MATTYPE_NONE`) | GUESS |

`source` records every contributor, not just the winner, so a receipt can explain a verdict:
`class=CarGlass src=NAME_BRDF|TEXDB_TXT conf=EXACT`.

### 3.3 Producer

One producer function, owned by `texdb.cpp`:

```c
// Fills the name-derived fields once per texture bind. Pure string work.
void TexDbClassifyName(TexInfo *info, const char *texName);
// Fills/revalidates the alpha class on first consumer use (lazy, keeps today's
// cost profile: textures that are never drawn are never locked).
int  TexDbAlphaClass(TexInfo *info, RwTexture *tex);
```

- `TexDbClassifyName` runs in `TexDbFindCB` (`texdb.cpp:890`) when the plugin slot is bound, and in
  `readTxt` after the duplicate merge (`texdb.cpp:675`) so entries have a record even before binding.
  It calls the shared name table once, fills `materialClass`, derives `surfaceType` through
  `GameplayClassFromVisual`, copies `materialType` into `partClass`, and sets `source`/`confidence`.
- `TexDbAlphaClass` runs from the TAC adapters. It computes the `alphaStamp`; if it matches, returns
  the cached class; otherwise it runs the single shared TAC implementation and stores the verdict,
  stamp and `RS_ALPHA_SAMPLE`.
- `TexDbPartClass` is the accessor for `partClass` (no consumer yet; the shader contract in
  `ps2BuildingSSSVS.hlsl` would need the `c29.y` upload added to use it).

Affiliate caveat: the plugin slot points at the resolved entry (`texdb.cpp:921-951`), so an affiliate
texture would see the target entry's record. The `nameHash` guard makes the adapter reject that and
fall back to the shared pure name function. The clean long-term fix is to grow the plugin slot to
`{ TexInfo *info; MaterialRecord rec; }` so the record is per texture rather than per entry; the
report recommends it as an optional phase-0b, but the guarded-TexInfo design already satisfies the
task's "cached in TexInfo" requirement for the common case.

### 3.4 Adapters (every existing consumer keeps its API)

| Existing API | Today | After |
|---|---|---|
| `int GetSurfaceTypeFromMaterial(void *material)` (`brdfLibrary.h:740`) | cached surfaceType -> memo -> name table | record lookup via `RwTextureGetTexDBInfo`; on miss, `TexDbClassifyName` then shared pure function. Same return type/values |
| `int TexDbGetCachedSurfaceType(RwTexture*, const char*)` (`texdb.cpp:833`) | name-compared `TexInfo::surfaceType` | nameHash-compared `material.materialClass`; same 0-means-unset contract |
| `int ClassifySurfaceTypeByName(const char*)` (`brdfLibrary.h:699`) | name table | shared pure name function (kept, deprecated alias) |
| `int ClassifyGameplaySurface(const char*)` (`brdfLibrary.h:731`) | visual -> gameplay | unchanged, now also the `surfaceType` producer |
| `int VehShaders_GetSurfaceType(const char*)` (`veh_shaders.cpp:380`) | own table + memo, default BODY | shared pure function with vehicle context (extra light/grunge rules), `Default -> Car Body` mapped at the boundary. Same signature and same results for every name the old table recognized |
| `bool VehShaders_IsGlassTexture(...)` (`veh_shaders.cpp:260`) | `GetSurfaceType == Glass` + alpha fallback | unchanged logic; may additionally consult the record when an `RwTexture` is available (signature stays) |
| `int vehClassifyTextureAlpha(RwTexture*)` (`vehicle_state.cpp:221`) | own cache + decoders | `TexDbAlphaClass(info, tex)`; no cache of transient failures (the vehicle rule, kept) |
| `int bldClassifyTextureAlphaMemo(RwTexture*)` (`buildingPipe.cpp:3319`) | own cache + decoders | `TexDbAlphaClass(info, tex)`; drops the duplicate decoder and the stale-UNKNOWN-on-lock-failure behavior |
| `BuildingMaterials_ResolvePtr(...)` (`building_materials.h:334`) | dormant | delete, or re-express as an INI override layer feeding `RS_INI_OVERRIDE` |
| `TexInfo::materialType` consumers | none | `TexDbPartClass` |

## 4. Migration order

Each phase is independently shippable and keeps every public API unchanged.

Phase 0 - record plumbing (no behavior change).
- Add `MaterialRecord` to `TexInfo`, zero it in `readTxt`/`initTexDB`/`faketexinfo`.
- Fill the name fields in `readTxt` from the existing `ClassifySurfaceTypeByName`, and copy
  `materialType`.
- Add a `[MatRec]` receipt (throttled) that prints the record next to the existing
  `texdb: classify` line so the old and new verdicts can be diffed from one log.
- Verify: every `texdb: classify` line has a matching `[MatRec]` with identical class.

Phase 1 - one alpha classifier.
- Extract the TAC implementation (texel readers, DXT1/3/5 decoders, sampling grid, thresholds) into
  one shared unit. Both current copies are byte-identical in the algorithm; only the cache differs.
- One cache keyed on the strict identity: `(tex, ras, d3dTex, w, h, fmt, nameHash)`, with the vehicle
  rule of never caching a transient lock failure.
- Rewire `vehClassifyTextureAlpha` and `bldClassifyTextureAlphaMemo` as wrappers; store the verdict +
  `alphaStamp` in the record.
- Behavior deltas to expect in the diff: building lock failures are retried instead of pinned to
  UNKNOWN (fix), and the building cache now rejects recycled RwTexture pointers (fix).
- Verify: `/TACstat`-style receipts for both paths over one run, diffed against the old log.

Phase 2 - one name table.
- Move `g_brdfNameRules` to the union list: the C2 order plus the C3-only patterns inserted at the
  right priority (`vehiclelights`, `tail_light`, `rear_light`, `brakelight`, `brake_light`, `grunge`).
- `VehShaders_GetSurfaceType` becomes: shared classifier, then `SURFACE_DEFAULT -> SURFACE_CAR_BODY`,
  then context overrides if any remain. Delete `surfaceTypeClassify`.
- Validate offline by running old and new tables over all 16,620 texdb names and diffing: the only
  expected changes are the names matching the newly added vehicle patterns (they move from Default to
  Headlight/Taillight/Dirt on the building path too - decide whether that is a fix or needs a context
  flag).
- `VehShaders_IsGlassTexture` and the light/tire helpers keep their signatures.

Phase 3 - record becomes the only cache.
- Point `GetSurfaceTypeFromMaterial` at the record; delete `brdfClassCache` and its memo in
  `brdfLibrary.h`; keep `InvalidateSurfaceTypeCache()` as a shim that bumps the record epoch.
- `TexDbGetCachedSurfaceType` returns the record field.
- Verify: classify MRT and PBR constants are unchanged frame-for-frame.

Phase 4 - part type decision.
- The field exists but has no producer data and no consumer. Recommended: keep `partClass` at
  `MATTYPE_NONE`, add a ped-TXD-derived producer only if SSS part params are actually wanted, and
  decide separately whether to restore the `c29.y` upload in `ps2BuildingSSSVS`. Do not delete the
  enum while the shader still declares the contract.

Phase 5 - cleanup.
- `alphamode`: 1,872 declared values with no consumer. Either feed it as a low-priority alpha hint
  (`RS_TEXDB_TXT`, never overriding measured TAC) or delete the field and parser branch.
- `building_materials.h`: delete or revive as an override layer.
- Update `debugmenu_ui.cpp` receipts (the "exactly two TAC sites" comment at 3598 and the texAlpha
  help text) to describe the record.
- Remove the backup copies of the old classifiers if any remain.

## 5. Risks

1. **RwTexture lifetime vs TexInfo**: plugin slots hold raw `TexInfo*` and the game's textures outlive
   the DLL. The record adds no pointers, but `alphaStamp` must be treated as opaque - never
   dereferenced after `shutdownTexDB` (`texdbAlive == false`).
2. **Affiliate/sibling sharing**: one `TexInfo` serves several texture names. Without the `nameHash`
   guard, TAC and BRDF verdicts leak between them. The guard is mandatory; the slot-struct
   (phase 0b) is the clean fix.
3. **Device reset / stream-out**: alpha is raster-derived; a stale `alphaClass` after a reset would
   pin the wrong blend mode. `alphaStamp` revalidation plus the existing
   `texdb_ReleaseDefaultPoolResources` forwarding (`chars.cpp:1970`) covers it.
4. **Default split**: `Default` vs `Car Body`. If the vehicle adapter stops mapping the default, 13,093
   names change appearance on the vehicle path. Map at the boundary, never in the shared table.
5. **New vehicle patterns on the building path**: phase 2 changes `vehiclelights128`/`brakelight` from
   Default to Headlight for buildings. Gate with a context flag if that is not wanted.
6. **Order pathologies are shared, not fixed**: unification makes `bark -> Metal Gate` consistent, not
   correct. Fix rule order separately with the corpus diff, or BM-style wood-before-metal ordering.
7. **TAC cost at load**: locking every texture at bind time would cost startup/streaming time for
   textures never drawn. Keep alpha lazy-on-first-use; only the name fields are eager.
8. **Two runs, two rasters**: the same name can be a 512x512 uncompressed and a 256x256 DXT1 texture
   (observed for `vehiclegeneric256`); a per-name alpha verdict is wrong. The record must stay keyed
   per raster identity.
9. **Thread safety**: `TexDbFindCB` can run on the streaming thread while draws classify on the main
   thread. Today's memos assume single-threaded rendering. Either keep classification on the render
   thread (record filled lazily there) or add a lock; do not silently write the record from both.
10. **Memory**: 16 bytes per TexInfo over up to ~16k entries is ~256 KB - fine, but the stochastic
    view copies and any future per-texture slot struct multiply it.
11. **False confidence**: name rules are heuristics (bark, posters, trail). `confidence` must reflect
    that honestly or receipts will overstate accuracy.
12. **Dead-code trap**: `building_materials.h` compiles nowhere today; if it is revived in the same
    phase as the record, two classifiers will disagree again. Keep it out until phase 5.
