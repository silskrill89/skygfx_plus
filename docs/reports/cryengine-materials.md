# CE14 lane: CryEngine material system vs ours

Source tree: `E:/SDKs/CRYENGINE-5` (2016 CE fork, copyright 2001-2016; the
requested `GTASource/CRYENGINE-release` path does not exist).
Our side: `src/render/building_materials.h`, `src/extras/brdfLibrary.h`,
`src/extras/texdb.cpp`, `src/skygfx.h`, `src/render/buildingPipe.cpp`.

Note: this CE tree is source-only. `GameSDK` has no `Materials/` folder and
no `SurfaceTypes.xml` / `MaterialEffects.xml`, so the asset-side schema below
is read from the loaders, not from shipped data.

---

## 1. CE's material architecture (with anchors)

### 1.1 Material = shader item + surface type id

- `CMatInfo` (`Material.h:107`) is the runtime material. It holds
  - `SShaderItem m_shaderItem` (`Material.h:278`) = `{IShader*, IRenderShaderResources*, technique, preprocess flags}` (`IShader.h:2125`).
  - `int m_nSurfaceTypeId` (`Material.h:268`) - an integer, resolved once.
- `CMatInfo::SetSurfaceType` (`Material.cpp:323-330`) resolves the name to
  an id **at material load**:
  ```
  ISurfaceType* pSurfaceType = GetMatMan()->GetSurfaceTypeByName(sSurfaceTypeName, m_sMaterialName);
  if (pSurfaceType) m_nSurfaceTypeId = pSurfaceType->GetId();
  ```
- `GetSurfaceType()` (`Material.cpp:332-335`) is a pure array lookup by id.

### 1.2 MatMan: name -> material only at load

- `m_mtlNameMap` (`MatMan.h:129`) is the only name-keyed structure.
- `FindMaterial` (`MatMan.cpp:266`) / `LoadMaterial` (`MatMan.cpp:279`) do an
  `UnifyName` (lowercase, strip extension, `MatMan.cpp:137`) + map lookup.
  After load, everything holds an `IMaterial*`.
- Render objects store the pointer directly: `m_pCurrMaterial`
  (`RenderObject.h:263`). Mesh sub-objects index materials by `uint16
  m_nMatID` (`IShader.h:2224`) - no string ever reaches the per-mesh path.

### 1.3 .mtl XML schema (from the loader, `MatMan.cpp:417-550`)

`<Material>` attributes parsed:

| Attribute | Parsed at | Meaning |
|---|---|---|
| `MtlFlags` | `MatMan.cpp:434` | material flags (masked by `MTL_FLAGS_SAVE_MASK`) |
| `MatTemplate` | `MatMan.cpp:453` | parent material template |
| `Shader` | `MatMan.cpp:456` | shader name (`EF_LoadShaderItem`) |
| `GenMask` / `StringGenMask` | `MatMan.cpp:461-482` | shader generation mask (feature permutations) |
| `SurfaceType` | `MatMan.cpp:487-488` | gameplay surface name (`mat_concrete`, ...) |
| `Diffuse`, `Specular`, `Emittance`, `Shininess`, `Opacity` | `MaterialHelpers.cpp:633` (`SetLightingFromXml`) | fixed lighting colour/shininess |

Child nodes:
- `<Textures><Texture Map="Diffuse" File="..." IsTileU= TexType= Filter=>`
  -> `SetTexturesFromXml` (`MaterialHelpers.cpp:327`). `Map` maps to an
  `EEfResTextures` slot via `FindTexSlot` (`MaterialHelpers.cpp:71`).
- `<PublicParams FresnelPower="4" GlossFromDiffuseContrast="1" .../>`
  -> `ParsePublicParams` (`MatMan.cpp:815-834`): every attribute becomes an
  `SShaderParam` (name + Vec4 value) on the shader resource.
- `<MaterialLayers>`, `<MaterialLinkName>`, `<VertexDeform>`, `<DetailDecal>`
  (`MatMan.cpp:524-535`, `558-605`).

Example (`Editor/Materials/areasolid.mtl:1`):
```xml
<Material MtlFlags="524288" Shader="Illum" GenMask="0" StringGenMask="" SurfaceType="mat_concrete" ...>
 <Textures><Texture Map="Diffuse" File="Editor/Materials/areasolid.dds"/></Textures>
 <PublicParams FresnelPower="4" GlossFromDiffuseContrast="1" FresnelScale="1" .../>
</Material>
```

### 1.4 How material properties reach shader constants

1. XML -> `SInputShaderResources` (`m_Textures[]`, `m_ShaderParams`).
2. `EF_LoadShaderItem` (`MatMan.cpp:680`) binds shader + resources.
3. `CShaderResources` stores `std::vector<Vec4> m_Constants` and
   `SEfResTexture* m_Textures[EFTT_MAX]` (`RenderDll/Common/Shaders/ShaderResources.h:24-25`).
4. The renderer uploads those constants for the shader's declared slots.
   Public params only land if the **shader declares a param with the same
   name** - `SetShaderParamsFromXml` (`MaterialHelpers.cpp:692`) searches
   `m_ShaderParams` for `key` and drops unknown attributes (`bFound`).
   `IShader::SetShaderParams` (`IShader.h:362`) is the typed sink.

This is the key gate: an undeclared parameter costs nothing because CE never
uploads it.

### 1.5 Surface types (SurfaceTypeManager)

- `MAX_SURFACE_ID 255` (`SurfaceTypeManager.h:20`).
- Two containers (`SurfaceTypeManager.h:68-71`): `m_idToSurface[256]` array +
  `m_nameToSurface` map. Name is used once at registration; runtime uses ids.
- `LoadSurfaceTypes` (`SurfaceTypeManager.cpp:325`) parses
  `Libs/MaterialEffects/SurfaceTypes.xml` (`:327`), id 0 = `mat_default`
  (`:162-165`), dynamic ids start at 100 (`:24`).
- `GetSurfaceTypeFast` (`SurfaceTypeManager.cpp:233-251`) is an array index.
- Per-surface data is physics/audio/AI, **not** visual shading: `<Physics>`
  friction/elasticity/breakability (`:383-469`), `<breakable_2d>` (`:472`),
  `<BreakageParticles>` (`:507-533`), `<AI>` (`:535-549`). `Execute()` is
  empty (`:109`).

### 1.6 Material effects: surface pair -> effect via a precomputed matrix

- `MaterialEffects.cpp:277 LoadSpreadSheet` reads a 2D table. Column headers
  are surface names, resolved **once** to ids (`MaterialEffects.cpp:353`),
  stored as `m_surfaceIdToMatrixEntry[matId] = colIndex` (`:366`).
- The matrix is a `SSurfacesLookupTable` (`SurfacesLookupTable.h:17`), a flat
  `T* m_pData` with `GetValue(row, col, default)` (`:61`).
- Runtime hit: `GetEffectId(surf1, surf2)` (`MaterialEffects.cpp:548`) ->
  two id->index lookups + `InternalGetEffectId` (`MaterialEffects.h:130`) ->
  one array read. No strings, no hashing.

---

## 2. Our side (with anchors)

| Piece | Where | What it does |
|---|---|---|
| `BuildingMaterialProfile` (17 floats + name/cls) | `building_materials.h:46-66` | bump/noise/roughness/wet/spec/metal/env/clearcoat/variation/overlay/darken |
| 17-class table | `building_materials.h:25-44` (enum), `88-107` (defaults), `109-112` (names) | BM_OTHER..BM_WINDOWGLOW |
| INI overrides | `building_materials.h:155-206` | `skygfx_materials.ini` via `GetPrivateProfile*`, `[Textures] name=Class` at `:161-184` |
| Name classifier | `building_materials.h:237-303` | ~40 `strstr` substring tests, priority-ordered |
| Name hash cache | `building_materials.h:305-330` | FNV hash -> 256-slot direct-mapped |
| Pointer front cache | `building_materials.h:334-347` | `RwTexture*` -> profile, 256 slots |
| BRDF surface enum | `brdfLibrary.h:36-259` | 190+ entries from surfinfo/plants/procobj |
| BRDF table | `brdfLibrary.h:266-488` | `{name, specular, glossiness, clearcoat, subsurface, tintRGB}` |
| BRDF name classifier | `brdfLibrary.h:575-656` | `strstri` chain (60+ scans) |
| BRDF texture memo | `brdfLibrary.h:547-572`, `658-688` | pointer-keyed 256 slots, name prefix guard |
| `TexInfo` | `skygfx.h:1130-1144` | name/affiliate/affiliateTex/detailnum/detail/detailtile/alphamode/hassibling/stochastic/dualPass/zwriteThreshold/materialType |
| texdb name map | `texdb.cpp:44`, `100-112` | lowercase name -> `TexInfo*` |
| texdb per-texture binding | `texdb.cpp:499-553` | `TexDbFindCB`: name lookup at texture load, then stored in an `RwTexture` plugin slot (`texdb.cpp:474-486`) |
| `RwTextureGetTexDBInfo` | `texdb.cpp:450-461` | per-draw: one plugin-offset deref, no strings |
| c112-c116 upload | `buildingPipe.cpp:2608-2658` (inside the mesh loop at `:2596`) | 5 PS constants per mesh from the profile |

Shader consumer check: `main_building` (`shaders/ps/VehiclePBR_Modern.hlsl`)
declares nothing above c80 (`clusterLightCol[32] : register(c80)`,
`VehiclePBR_Modern.hlsl:70`). `grep -rn "c11[2-6]" shaders/` returns nothing.
**c112-c116 has no consumer.**

---

## 3. Term table

| CE term | Ours | Verdict |
|---|---|---|
| `CMatInfo` material object (`Material.h:107`) | `TexInfo` (`skygfx.h:1130`) + `BuildingMaterialProfile` | Partial. TexInfo is per-texture metadata; the profile is a separate global table. CE keeps both on one object. |
| `m_nSurfaceTypeId` int on the material (`Material.h:268`) | no field; name re-classified (`building_materials.h:237`, `brdfLibrary.h:575`) | **Gap.** Ours re-derives from the name instead of storing an int. |
| `SurfaceType` name in `.mtl` (`MatMan.cpp:487`) | texdb.txt metadata + `[Textures] name=Class` (`building_materials.h:161`) | Equivalent intent, different source. |
| `m_idToSurface[256]` + `GetSurfaceTypeFast` (`SurfaceTypeManager.h:68`, `.cpp:233`) | `g_brdfTable[surfaceType]` + `GetBRDF` (`brdfLibrary.h:494`) | Same shape. Ours is already an array index. |
| `m_nameToSurface` map (`SurfaceTypeManager.h:71`) | `texdb` std::map (`texdb.cpp:44`) | Match. Both name-keyed only at load. |
| Surface type = physics/audio/AI (`SurfaceTypeManager.cpp:383-549`) | BRDF = visual; TexInfo materialType = gameplay (`skygfx.h:1143`) | **We conflate.** CE separates visual material from gameplay surface. |
| `.mtl` XML typed attributes (`MatMan.cpp:417`) | flat INI sections (`building_materials.h:155`) | Ours is simpler and adequate. |
| `PublicParams` -> `SShaderParam` (`MatMan.cpp:815`) | INI float -> PS constant (`buildingPipe.cpp:2633-2655`) | Same idea; CE validates against declared shader params, we do not. |
| `SetShaderParamsFromXml` drops unknown params (`MaterialHelpers.cpp:692`) | c112-c116 uploaded unconditionally (`buildingPipe.cpp:2641-2655`) | **Gap** - see the dead path below. |
| `SShaderItem` = shader + resources (`IShader.h:2125`) | PS/VS handles + `CreateShaders` (`pipelinecommon.cpp`) | Equivalent. |
| `m_nMatID` chunk index (`IShader.h:2224`), `m_pCurrMaterial` (`RenderObject.h:263`) | `RpMaterial*` -> `material->texture` in the callback | CE stores an int/pointer; we walk to the texture every mesh. |
| Effect matrix `SSurfacesLookupTable` (`SurfacesLookupTable.h:17`, `MaterialEffects.cpp:366`) | none | Not needed today; relevant only if surface-pair FX arrive. |
| `EF_LoadShaderItem` (`MatMan.cpp:680`) | `CreateShaders` per pipeline | Equivalent role. |
| `GenMask` / feature permutations (`MatMan.cpp:461`) | pipeline enums (`PIPELINE_PBR(0)`) + separate CSO entry points | CE uses masks; we use separate shaders. Both valid. |

---

## 4. Does CE's approach solve our per-mesh classification cost?

**Yes in principle, and our texdb is already halfway there.**

What CE does that we do not:
1. Resolve the classification **once, at load**, and store an `int` on the
   material (`Material.cpp:323-330`).
2. Pass materials around as pointers/indices (`RenderObject.h:263`,
   `IShader.h:2224`), never names.
3. Index flat arrays at runtime (`SurfaceTypeManager.cpp:233`,
   `MaterialEffects.h:130`).

What we do:
- `BuildingMaterials_ResolvePtr` (`building_materials.h:334`) is a
  pointer-keyed memo, but a **miss** still runs `BmClassifyName`'s ~40
  `strstr` tests (`:237`) and re-hashes the name.
- `GetSurfaceTypeFromMaterial` (`brdfLibrary.h:658`) is the same pattern with
  a 60+ scan `strstri` chain (`:575`).
- Both caches are 256-slot direct-mapped, so a scene with many distinct
  textures thrashes, and both must be invalidated on device reset
  (`InvalidateSurfaceTypeCache`, `brdfLibrary.h:565`).

The decisive observation: **`TexInfo` is attached to the `RwTexture` by plugin
offset** (`texdb.cpp:474-486`, read at `:450`), which is exactly CE's
"metadata lives on the object" model. It already carries an unused
`materialType` field (`skygfx.h:1143`) that `readTxt` never parses -
`texdb.cpp:357-358` only copies it forward from a duplicate entry. Adding a
`materialClass`/`surfaceType` byte there, filled once in `readTxt`
(`texdb.cpp:183`) or lazily on the first `TexDbFindCB` (`:499`), removes the
hash, the strstr chain, the 256-slot thrash and the reset invalidation from
the per-mesh path entirely. That is CE's model applied to our data.

So: CE's approach does not merely "solve" it - the mechanism it relies on is
already present in our codebase and unused.

---

## 5. Does it address the dead c112-c116 path?

CE's model says: a material parameter reaches the GPU only if the shader
declares it. `SetShaderParamsFromXml` (`MaterialHelpers.cpp:692`) matches by
name against `m_ShaderParams` and silently drops the rest; `IShader::
SetShaderParams` (`IShader.h:362`) is the typed sink. There is no path in CE
where material data is pushed into registers the shader never reads.

Ours: `buildingPipe.cpp:2641-2655` writes c112-c116 for every changed mesh
inside the mesh loop (`:2596`), while `main_building` declares nothing above
c80. The cost is small (5 `RwD3D9SetPixelShaderConstant` calls, deduped by
`s_bldLastBmp`/`s_bldLastBmEn`/`s_bldLastBmTex` at `:2269-2271`), but it is
dead work and a live hazard: any future shader that uses c112+ silently
inherits stale values.

CE-style fixes, in order of preference:
1. Add the consumer to `main_building` (declare c112-c116 and use them), or
2. Gate the upload on a flag set only when the bound PS declares the block
   (CE's `bFound` check), or
3. Delete the upload until a consumer exists.

The same pattern applies to the BRDF block at `buildingPipe.cpp:2832-2842`:
it feeds c22/c23, which the shader does read, so it is not dead - but it is
recomputed per mesh from the name path rather than read from a stored int.

---

## 6. Ranked adoption list

1. **Store the material class on the texture (TexInfo).** Add fields to
   `TexInfo` (`skygfx.h:1143` area), classify once in `readTxt`/`TexDbFindCB`,
   and have `building_materials.h` and `brdfLibrary.h` read them. Kills the
   per-mesh strstr/hash path and the reset invalidation. Precedent:
   `Material.h:268`. Highest value, lowest risk.
2. **Resolve the BRDF surface type once per material and pass the int.**
   Replace `GetSurfaceTypeFromMaterial` (`brdfLibrary.h:658`) with a stored
   id, mirroring `SurfaceTypeManager.cpp:233`. Medium value; depends on (1).
3. **Make c112-c116 honest.** Either add the shader consumer or gate the
   upload (CE `bFound` model, `MaterialHelpers.cpp:692`). Removes a dead
   per-mesh write and a stale-constant hazard.
4. **Separate gameplay surface from visual BRDF.** CE keeps them apart
   (`SurfaceTypeManager.cpp:383-549` vs `Material.cpp` shader item). Ours
   conflates them in `brdfLibrary.h:36-259`. Medium value if physics/audio
   surface hooks are ever wanted.
5. **A surface-pair effect matrix** (`SurfacesLookupTable.h:17`) only if
   surface-dependent FX/decals are added. Low priority today.
6. **XML/typed material schema** (`.mtl`, `MatMan.cpp:417`). Our INI
   (`building_materials.h:155`) is adequate; skip.

---

## 7. File:line index

CE:
- `Cry3DEngine/Material.h:107,268,278`; `Material.cpp:323,332`
- `Cry3DEngine/MatMan.h:129,142`; `MatMan.cpp:137,266,279,417,434,456,461,487,664,680,815`
- `Cry3DEngine/MaterialHelpers.cpp:71,327,633,692`
- `Cry3DEngine/SurfaceTypeManager.h:20,68,71`; `SurfaceTypeManager.cpp:24,162,200,233,266,325,383,472,507,535`
- `CryAction/MaterialEffects/MaterialEffects.cpp:61,277,353,366,548`; `MaterialEffects.h:130`; `SurfacesLookupTable.h:17,61`
- `CryCommon/CryRenderer/IShader.h:362,2125,2224`; `CryCommon/CryRenderer/RenderObject.h:263`
- `RenderDll/Common/Shaders/ShaderResources.h:24,25`
- `Editor/Materials/areasolid.mtl:1`

Ours:
- `src/render/building_materials.h:25,46,88,109,119,155,161,210,237,305,314,334`
- `src/extras/brdfLibrary.h:21,36,266,494,503,547,565,575,658`
- `src/extras/texdb.cpp:44,100,183,357,450,474,499`
- `src/skygfx.h:1130,1143`
- `src/render/buildingPipe.cpp:2269,2596,2608,2633,2641,2655,2832,2842,2865`
- `shaders/ps/VehiclePBR_Modern.hlsl:70` (last declared PS constant, c80)
