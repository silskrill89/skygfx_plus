# Building pipe variants → one dispatcher

Read-only analysis of `src/render/buildingPipe.cpp` (5,458 lines, current working
tree) against the parity-matrix contract comment (1818-1871) and
`docs/reports/verify-building.md`. Design only: no source change is made here.

## 0. Summary

| Question | Answer |
|---|---|
| Variants | 5 dispatch rows: `ps2`, `iv` (PS2 callback + IV shader swap), `xbox`, `sphere`, `pbr` - carried by 4 render callbacks + 1 `Switch` dispatcher |
| Shared code today | The Switch shield, all helper layers (dedupe, `bldSetTexture`, state save/restore, cleanup, receipts, bind guards) - the callbacks themselves are ~21% envelope, ~38% capability-gated, ~41% variant-unique by line count |
| Shared code after unification (est.) | ~60% of today's callback lines (envelope + cap-gated helper machinery); ~40% stays in four small variant bodies |
| Migration steps | M0-M7, each gated on identical receipts per variant (see §6) |

## 1. Variant inventory

`CCustomBuildingDNPipeline__CustomPipeRenderCB_Switch` (4882-4990) is the only
callback registered on the pipeline (5363). It owns the state shield and
dispatches:

| Row | Selected when | Callback | Anchor |
|---|---|---|---|
| `ps2` | `buildingPipe == BUILDING_PS2` (also the `default:` arm) | `..._PS2` | 4943-4947 |
| `iv` | same callback, `IV_Sub(IV_BUILDING) && gtaivBuildingVS && gtaivBuildingPS` | inside `..._PS2` | 2275-2276, 2420-2440 |
| `xbox` | `buildingPipe == BUILDING_XBOX` | `..._Xbox` | 4948-4950 |
| `sphere` | `gRenderingSpheremap` - for ANY configured pipe, before the switch | `..._Sphere` | 4940-4941 |
| `pbr` | `buildingPipe == BUILDING_PBR` | `..._PBR` | 4951-4953 |

`TagRenderCB` (964-998) is not a variant: it is a per-material escape branch
inside `ps2`/`xbox`/`pbr`.

Note: `BUILDING_GTAIV` is not a separate row - it is `ps2` + the IV swap (the
Switch comment at 2320-2321 and the IV condition at 2275-2276 depend on
`config->ivMode || buildingPipe == BUILDING_GTAIV` through the façade).

## 2. Variant matrix

Line anchors are in `buildingPipe.cpp`. "IV" is the `iv` sub-state of the PS2
callback.

### 2.1 Shader pairs

| Slot | ps2 | iv | xbox | sphere | pbr |
|---|---|---|---|---|---|
| Primary VS | `ps2BuildingVS` 2447 | `gtaivBuildingVS` 2421 | `xboxBuildingVS` 2729 | `sphereBuildingVS` 2914 | `buildingPBRVS` 3886, fallback `xboxBuildingVS` 3893 |
| Wind VS | `ps2BuildingWindVS` per mesh 2443 | - (CPU tilt 2285-2286) | `xboxBuildingWindVS` per atomic 2726 | - | fallback only 3891 (+ CPU tilt 3781-3782) |
| FX VS | `ps2BuildingFxVS` 2538 | same | - | - | - |
| Primary PS | `selectPS(texinfo,false)` 2444/2448 | `gtaivBuildingPS` 2424 | `selectPS(texinfo,env)` 2781/2783 | `simpleFogPS` 2915 | `buildingPBRPS` 3903; fallback `selectPS` 4240 |
| Tree PS | 2456 (skipped when `ivBound`) | not bound | 2790 | not bound (fog owns c0/c1) | 4254 |
| Detail PS | via selectPS 1748-1758 | not IV | via selectPS | - | fallback only 2916-2918 |
| Terrain-splat PS | - | - | - | - | 4246-4248 (lazy `IDR_TERRAINSPLATPS`) |
| Depth-prepass PS | - | - | - | - | 4431 |

### 2.2 Constants uploaded

| Register | ps2 | iv | xbox | sphere | pbr |
|---|---|---|---|---|---|
| VS c0-c3 WVP | 2287 | same | 2701 | 2882, then overwritten by world LTM 2913 | 3783 |
| VS c4 ambient | 2389 (floored) | same | 2753 (floored) | 2940 (floored) | 4080 (`bldAmb`) |
| VS c5-c18 lights | Force-PS 2315-2316 | same | - | - | Force 3830-3840 (+ frame cache) |
| PS c5-c18 lights | - | - | - | - | cached 3847-3863 |
| VS c19 matCol | always 2384 | same | LIGHT-gated 2756 else white 2764 | always 2935 | LIGHT-gated 4084 else white 4105 |
| VS c20 surfProps | by name always 2390 | same | LIGHT-gated 2757 else `{1,1,1,0}` 2765 | by name always 2943 | LIGHT-gated 4101 else `{1,1,1,0}` 4106 |
| VS c21/c22 wind | 2442 | same | 2725 | - | 3884/3890 |
| VS c24-c27 world | - | - | - | c0-c3 reused 2913 | 3788 |
| VS c29 shaderParams | 2372 | same | - | - | 4037 |
| VS c30/c31 DN | 2302 | same | 2716 | 2899 | 3794 |
| VS c32-c35 texmat | 2374 | same | 2745 | 2930 | 4040 |
| VS c34 eye | 2309 | same | - | - | - (c36 instead: 3817, cached) |
| VS c36/c37 fx/env xform | 2535-2536 (env pass) | same | 2779-2780 | - | 4191-4192 (fallback only) |
| VS c38-c40 envmat | 2305 | same | 2719 | - | 3869 |
| VS c44 reflCamPos | - | - | - | 2901 | - |
| PS c0 colorScale | per mesh 2371 (+`255/128` when `ps2ModulateBuilding`) | re-assert `0.5` 2430-2431 | once `1.0` 2698 | fog colour 2879 | per mesh 4036 |
| PS c1 | detail tile 1750 / treeAlpha | - | detail tile / treeAlpha | reflCamPos 2902 | treeAlpha / splat c1/c2 1807-1808 |
| PS c2 eye | 2310 | same | - | fog 2890/2894 | 3824 |
| PS c20 iblAmbient | - | - | - | - | 3930 |
| PS c24 ambient | - (treeAlpha only) | - | - (treeAlpha only) | - | 3912, re-posted after tree 4263 |
| PS c29 screen | - | - | - | - | 3981/3986 |
| PS c47 env block | - | - | - | - | 4182 |

### 2.3 Per-variant behaviour

| Behaviour | ps2 | iv | xbox | sphere | pbr |
|---|---|---|---|---|---|
| `bldDedupReset` position | first stmt 2236 | same | 2657 | 2856 | first stmt 3665 |
| Frame counter log | `ps2FrameCount` 2237 | same | `xboxFrameCount` 2635 | - | `pbrFrameCount` 3757 |
| Atomic/frame null check | 2261-2262 | same | 2679-2684 (restores before return) | no frame check | 3765-3766 (no restore) |
| `_rwD3D9EnableClippingIfNeeded` | 2264 | same | 2694 | 2876 | 3767 |
| `BuildingRenderState` save | 2333, after eye/lights | same | 2672, before frame check | 2859 | 3997, after IBL re-assert |
| `matS0Entry` bracket | 2336-2337 / 2625-2626 | same | 2675-2676 / 2835-2836 | 2862-2863 / 2969-2970 | 4000-4001 / 4581-4582 |
| `savedVtxAlpha` bracket | 2351 / 2620 | same | 2677 / 2830 | 2867 / 2964 | 4005 / 4576 |
| TreeAlpha ref bracket | 2346 / 2623 | same | 2692 / 2833 | 2874 / 2967 | 4014 / 4579 |
| `meshHasAlpha` WIND-aware | yes 2379-2380 | yes | yes 2721-2724 | no (true) 2932 | yes 4044 |
| TAC classify | - | - | - | - | 4056-4077 |
| Alpha-test force/restore | - | - | - | - | 4454-4550 |
| Dual pass | 2492 | same | 2819 | plain `D3D9Render` 2960 | 4511 |
| TagRenderCB | 2482-2489 | same | 2809-2816 | - | 4216-4223 |
| Env reflection | additive extra draw 2514-2618 | same | PS swap 2769-2784 | - | PS c47 weight 4128-4183 (cap 0.20) |
| Forward+ | `if(config)` 2329-2330 | same | - | - | unconditional 3991 (self-guards) |
| IBL s3 bind/restore | - | - | - | - | 3942-3956 / 4632-4633 |
| Depth prepass | - | - | - | - | 4426-4436 |
| PipeChain classify | - | - | - | - | 4558-4573 |
| BRDF c22/c23 | - | - | - | - | 4199-4213 (deduped) |
| `[BldBlack]` | legacy receipt 2470-2480 | pipe=iv | legacy 2796-2807 | legacy 2947-2957 | inline 4354-4417 |
| `[BldPS]` probe | IV only 2498-2511 | yes | - | - | 4518-4531 |
| `[Tree]` probe | 2462-2465 | same | - | - | 4266-4269 |
| `[BldEntity]` probe | Switch only | - | Switch only | Switch only | Switch + mesh 4273-4274 |
| Exit: cleanup | `buildingPipe_cleanup()` 2627 | same | 2837 | NULL shader handoff 2973-2974 | cleanup + s2-s5 + stage ops 4590-4642 |
| Exit: dedupe log | 2628 | same | 2838 | 2975 | 4643 |

## 3. Commonality table

"Identical" = same helper, same arguments. "Same helper, different position" =
the operation is shared but its placement in the callback differs and must be
preserved by the migration. "Divergent" = genuinely variant-specific.

| Element | Variants | Status |
|---|---|---|
| Switch shield: `pipeEnterCullMode` / `pipeEnterAlphaMode` / ZWRITE 3-layer force / `pipeForceAlphaBlock` / `pipeExit*` / flush / raw pin / `fixSAMP` | all | Identical (4881-4990) |
| Shadow receipt `bld_shadow_in` before shield writes, `bld_shadow_out` + delta after every hand-back | all | Identical (4902-4908, 4983-4987) |
| `[BldEntity] switch_in` probe | all | Identical (4912) |
| Interior `[BldBlack]` probe after dispatch | all | Identical (4961) |
| `buildingPipe_setupResEntry` (indices, streams, decl) | all | Identical |
| `setDnParams` → VS c30/c31 | all | Identical |
| `CustomBuildingEnvMapPipeline__SetupEnv` → VS c38-c40 | ps2, iv, xbox, pbr | Identical; absent in sphere |
| WVP via `pipeGetComposedTransformMatrix` | all | Identical upload; sphere overwrites c0-c3 with the world LTM |
| `bldDedupReset` | all | Same call, different position (2236 / 2657 / 2856 / 3665) |
| `BuildingRenderState` save/restore | all | Same helper, different save position (see 2.3) |
| `matS0Entry` stage-0 sampler bracket | all | Identical |
| `savedVtxAlpha` bracket | all | Identical |
| TreeAlpha CPU ref bracket | all | Identical |
| Per-mesh prefix: dedupe baseline, stage-0 `bldSetTexture` + skip receipt, UV transform, `meshHasAlpha`, `setVertexAlpha` | all | Identical shape; `meshHasAlpha` arg differs (sphere passes true) |
| Draw gate `vsOk && stage0Ok && bldDrawPSOk` | all | Identical shape |
| `TagRenderCB` branch + texture invalidation | ps2, iv, xbox, pbr | Identical; absent in sphere |
| `buildingPipe_restoreVertexAlpha` → `TreeAlpha_RestoreAlphaRef` → `buildingPipe_restoreRenderState` → sampler restore | all | Identical order (2620-2626, 2830-2836, 2964-2970, 4576-4582) |
| `bldDedupLog` at exit | all | Identical |
| matCol / surfProps policy | ps2, sphere always; xbox, pbr LIGHT-gated | Divergent (3 spellings of the same registers) |
| Env reflection | ps2/iv additive draw; xbox PS swap; pbr c47 weight; sphere none | Divergent in mechanism, shared in intent |
| Wind sway | ps2 per-mesh VS; xbox per-atomic VS; pbr CPU tilt; sphere none | Divergent |
| IV swap | ps2 only | Divergent |
| TAC, alpha-test policy, depth prepass, PipeChain, IBL, c47 env, BRDF, fallback pair | pbr only | Divergent today, capability machinery tomorrow |
| `ps2ModulateBuilding` | ps2 (PS c0 + VS c29), pbr (PS c0 only), xbox fixed 1.0, sphere none | Divergent |
| Sphere pass | sphere only | Divergent (different PS pair and constant layout) |

## 4. Descriptor design

### 4.1 Shape

One static table with the requested fields. A variant's unique work is one
small function (`setupFn`); the shared envelope is entered/exited from inside
it so each variant keeps its exact save position.

```cpp
enum BldVariantId { BLD_V_PS2 = 0, BLD_V_XBOX, BLD_V_SPHERE, BLD_V_PBR, BLD_V_COUNT };

// Capabilities: everything the parity matrix's rows encode as behaviour.
enum BldVariantCaps : unsigned {
	BLD_CAP_PS_ENV          = 1u << 0,   // selectPS may return the env PS family
	BLD_CAP_SELECT_PS       = 1u << 1,   // callback uses buildingPipe_selectPS
	BLD_CAP_IV_SWAP         = 1u << 2,
	BLD_CAP_PS2_MODULATE    = 1u << 3,
	BLD_CAP_ENV_ADDITIVE    = 1u << 4,   // reflection = extra additive draw
	BLD_CAP_ENV_C47         = 1u << 5,   // reflection = c47 weight in the main draw
	BLD_CAP_WIND_VS_MESH    = 1u << 6,
	BLD_CAP_WIND_VS_ATOMIC  = 1u << 7,
	BLD_CAP_WIND_CPU_TILT   = 1u << 8,
	BLD_CAP_TREE_PS         = 1u << 9,
	BLD_CAP_TREE_CPU_ONLY   = 1u << 10,
	BLD_CAP_TAC             = 1u << 11,
	BLD_CAP_ALPHA_POLICY    = 1u << 12,
	BLD_CAP_DUAL_PASS       = 1u << 13,
	BLD_CAP_TAG             = 1u << 14,
	BLD_CAP_FORWARD_PLUS    = 1u << 15,
	BLD_CAP_IBL             = 1u << 16,
	BLD_CAP_DEPTH_PREPASS   = 1u << 17,
	BLD_CAP_PIPECHAIN       = 1u << 18,
	BLD_CAP_TERRAIN_SPLAT   = 1u << 19,
	BLD_CAP_BLDPS_PROBE     = 1u << 20,
	BLD_CAP_FLOOR_AMBIENT   = 1u << 21,  // PS c24 / VS c4 use the floored value
	BLD_CAP_AMBIENT_C24     = 1u << 22,
	BLD_CAP_SURF_BY_NAME    = 1u << 23,
	BLD_CAP_MATCOL_ALWAYS   = 1u << 24,
	BLD_CAP_SPHERE_PASS     = 1u << 25,
	BLD_CAP_NULL_HANDOFF    = 1u << 26,  // no buildingPipe_cleanup at exit
};

// Constant groups a variant uploads beyond the common block (c0-c3, c4, c19,
// c20, c30/c31, c32-c35).
enum BldConstGroup : unsigned {
	BLD_CG_EYE           = 1u << 0,
	BLD_CG_LIGHTS_VS     = 1u << 1,
	BLD_CG_LIGHTS_PS     = 1u << 2,
	BLD_CG_ENVMAT        = 1u << 3,
	BLD_CG_DN            = 1u << 4,
	BLD_CG_TEXMAT        = 1u << 5,
	BLD_CG_SHADER_PARAMS = 1u << 6,
	BLD_CG_AMBIENT_PS    = 1u << 7,
	BLD_CG_IBL_S3        = 1u << 8,
	BLD_CG_SCREEN_C29    = 1u << 9,
	BLD_CG_SPHERE_FOG    = 1u << 10,
	BLD_CG_WORLD_MAT     = 1u << 11,
	BLD_CG_FX_PARAMS     = 1u << 12,
};

struct BldVariantCtx;   // POD carrier, stack, per callback invocation

struct BldVariantDesc {
	BldVariantId id;
	const char  *name;              // receipt name: "ps2" / "xbox" / "sphere" / "pbr"
	void       **vsHandle;          // primary VS handle slot (NULL: PS owns it)
	void       **psHandle;          // fixed PS slot, NULL when selectPS owns it
	void       (*setupFn)(BldVariantCtx *);
	unsigned    extraConstants;    // BldConstGroup mask
	unsigned    caps;              // BldVariantCaps mask
};

static const BldVariantDesc s_bldVariants[BLD_V_COUNT] = {
	// id            name      vsHandle           psHandle         setupFn       extraConstants                                                                                                                 caps
	{ BLD_V_PS2,    "ps2",    &ps2BuildingVS,     NULL,            bldSetupPS2,   BLD_CG_DN|BLD_CG_ENVMAT|BLD_CG_EYE|BLD_CG_LIGHTS_VS|BLD_CG_SHADER_PARAMS|BLD_CG_TEXMAT,
	  BLD_CAP_SELECT_PS|BLD_CAP_IV_SWAP|BLD_CAP_PS2_MODULATE|BLD_CAP_ENV_ADDITIVE|BLD_CAP_WIND_VS_MESH|BLD_CAP_TREE_PS|BLD_CAP_DUAL_PASS|BLD_CAP_TAG|BLD_CAP_FORWARD_PLUS|BLD_CAP_BLDPS_PROBE|BLD_CAP_MATCOL_ALWAYS|BLD_CAP_SURF_BY_NAME },
	{ BLD_V_XBOX,   "xbox",   &xboxBuildingVS,    NULL,            bldSetupXbox,  BLD_CG_DN|BLD_CG_ENVMAT|BLD_CG_TEXMAT|BLD_CG_FX_PARAMS,
	  BLD_CAP_SELECT_PS|BLD_CAP_PS_ENV|BLD_CAP_WIND_VS_ATOMIC|BLD_CAP_TREE_PS|BLD_CAP_DUAL_PASS|BLD_CAP_TAG },
	{ BLD_V_SPHERE, "sphere", &sphereBuildingVS,  &simpleFogPS,    bldSetupSphere,BLD_CG_DN|BLD_CG_TEXMAT|BLD_CG_SPHERE_FOG,
	  BLD_CAP_SPHERE_PASS|BLD_CAP_TREE_CPU_ONLY|BLD_CAP_NULL_HANDOFF },
	{ BLD_V_PBR,    "pbr",    &buildingPBRVS,     &buildingPBRPS,  bldSetupPBR,   BLD_CG_DN|BLD_CG_ENVMAT|BLD_CG_EYE|BLD_CG_LIGHTS_VS|BLD_CG_LIGHTS_PS|BLD_CG_WORLD_MAT|BLD_CG_AMBIENT_PS|BLD_CG_IBL_S3|BLD_CG_SCREEN_C29|BLD_CG_SHADER_PARAMS|BLD_CG_TEXMAT|BLD_CG_FX_PARAMS,
	  BLD_CAP_SELECT_PS|BLD_CAP_TAC|BLD_CAP_ALPHA_POLICY|BLD_CAP_IBL|BLD_CAP_DEPTH_PREPASS|BLD_CAP_PIPECHAIN|BLD_CAP_ENV_C47|BLD_CAP_TERRAIN_SPLAT|BLD_CAP_WIND_CPU_TILT|BLD_CAP_TREE_PS|BLD_CAP_DUAL_PASS|BLD_CAP_TAG|BLD_CAP_FORWARD_PLUS|BLD_CAP_BLDPS_PROBE|BLD_CAP_FLOOR_AMBIENT|BLD_CAP_AMBIENT_C24 },
};
```

`iv` is deliberately not a table row: it is a runtime sub-state of the `ps2`
row (`IV_Sub(IV_BUILDING)` plus loaded handles), so a static row would have to
lie about `gtaivBuildingVS` being always available (2420-2440 falls back to
PS2 shaders when the handles are NULL - the "floating white squares" repair).

### 4.2 Dispatch

```cpp
static BldVariantId
bldResolveVariant(void)
{
	if(gRenderingSpheremap)
		return BLD_V_SPHERE;          // any configured pipe (4940-4941)
	switch(config->buildingPipe){
	case BUILDING_XBOX: return BLD_V_XBOX;
	case BUILDING_PBR:  return BLD_V_PBR;
	case BUILDING_PS2:
	case BUILDING_GTAIV:
	default:            return BLD_V_PS2;
	}
}

void
CCustomBuildingDNPipeline__CustomPipeRenderCB_Switch(RwResEntry *repEntry, void *object,
                                                     RwUInt8 type, RwUInt32 flags)
{
	BldShield shield;
	bldShieldEnter(&shield);                       // 4884-4939 verbatim
	bldVariantRun(&s_bldVariants[bldResolveVariant()], repEntry, object, type, flags);
	bldInteriorReceipt(repEntry, object, flags);   // 4955-4961
	bldShieldExit(&shield);                        // 4962-4988 verbatim
	fixSAMP();
}
```

### 4.3 Envelope and variant body

The save position is not a descriptor flag: each `setupFn` calls the paired
envelope explicitly, so the bracket is identical by construction to today.

```cpp
// Shared, in the dispatcher:
static void bldVariantRun(const BldVariantDesc *v, RwResEntry *repEntry, void *object,
                          RwUInt8 type, RwUInt32 flags)
{
	BldVariantCtx ctx;
	bldCtxBegin(&ctx, v, repEntry, object, type, flags);  // dedupe reset, atomic/frame,
	                                                     // clip, WVP, setupResEntry, DN
	v->setupFn(&ctx);
	bldCtxEnd(&ctx);                                     // dedupe log; nothing else
}

// Shared bracket (pair, called from setupFn at the variant's position):
static void bldStateEnter(BldVariantCtx *c);   // rs + matS0Entry + vtxAlpha + TreeAlpha
static void bldStateExit(BldVariantCtx *c);    // reverse order, exactly 2620-2626 etc.

// Shared per-mesh envelope:
typedef void (*BldMeshBody)(BldVariantCtx *, BldMeshCtx *);
static void bldMeshLoop(BldVariantCtx *c, BldMeshBody body);
//   prefix: dedupe baseline, stage0 bind+skip receipt, UV transform, hasAlpha,
//           setVertexAlpha, matCol/surfProps policy from caps, ambient c4
//   body(...) : variant-specific middle
//   suffix: receipt, tag branch (caps), draw gate (caps dual-pass), probes

// One variant body = one small function using the shared pieces:
static void bldSetupPS2(BldVariantCtx *c)
{
	// eye (c34/c2), light force-PS, Forward+ (caps) ...
	bldStateEnter(c);
	bldMeshLoop(c, bldPS2Mesh);   // IV swap, wind VS, reflection draw, [BldPS]
	bldStateExit(c);
	buildingPipe_cleanup();
	bldDedupLog();
}
```

### 4.4 `selectPS` driven by the descriptor

Only the env branch is variant-gated today; the detail and simple branches are common
to every caller (`ps2` passes false, `xbox` true on env materials, `pbr` fallback
`envWeight > 0`).

```cpp
void *
buildingPipe_selectPS(TexInfo *texinfo, bool hasEnvMap)
{
	const BldVariantDesc *v = bldCurrentVariant();
	if(hasEnvMap){
		if(!(v->caps & BLD_CAP_PS_ENV))
			return simplePS;
		return (texinfo->stochastic && config->stochastic)
		     ? xboxBuildingStochasticPS : xboxBuildingPS;
	}
	if(config->detailMaps && texinfo->detail){
		float tile = texinfo->detailtile/10.0f;
		RwD3D9SetPixelShaderConstant(1, &tile, 1);
		bldInvalidateTexture(2);
		bldSetTexture(texinfo->detail, 2);
		return (texinfo->stochastic && config->stochastic)
		     ? simpleDetailStochasticPS : simpleDetailPS;
	}
	return simplePS;
}
```

`bldCurrentVariant()` is the descriptor of the callback being dispatched
(thread-local stack slot, render thread only). `sphere` never calls
`selectPS`, so its row needs no PS caps.

### 4.5 Parity-matrix rows → descriptor fields

| Matrix row | Descriptor field |
|---|---|
| VS c4 ambient source | `BLD_CAP_FLOOR_AMBIENT` (all variants floor today - see §7.1) |
| PS c24 ambient base | `BLD_CAP_AMBIENT_C24` |
| meshHasAlpha WIND-aware | `BLD_CAP_WIND_*` (sphere's `true` = no wind caps) |
| VERTEXALPHAENABLE / BuildingRenderState / TreeAlpha ref brackets | envelope `bldStateEnter/Exit` |
| TreeAlpha PS bind | `BLD_CAP_TREE_PS` vs `BLD_CAP_TREE_CPU_ONLY` |
| TAC | `BLD_CAP_TAC` |
| ps2ModulateBuilding | `BLD_CAP_PS2_MODULATE` |
| detailMaps via selectPS | `BLD_CAP_SELECT_PS` |
| dualPassBuilding | `BLD_CAP_DUAL_PASS` |
| TagRenderCB | `BLD_CAP_TAG` |
| Forward+ | `BLD_CAP_FORWARD_PLUS` |
| IV shader swap | `BLD_CAP_IV_SWAP` |
| WIND sway | `BLD_CAP_WIND_VS_MESH` / `_VS_ATOMIC` / `_CPU_TILT` |
| env reflection | `BLD_CAP_ENV_ADDITIVE` / `_ENV_C47` / `BLD_CAP_PS_ENV` |

## 5. What the descriptor deliberately does NOT unify

| Kept per variant | Why |
|---|---|
| Save position of `BuildingRenderState` | PS2 saves after setup constants, Xbox before the frame check, PBR after the IBL re-assert; moving any of them changes the restored tuple and the `[ShadowState]` delta (§7.3) |
| Movie-style `ps2` state restore inside the reflection branch | The reflection pass reads `rs` fields and writes L1/L2/L3; it is PS2-specific by mechanism |
| Sphere's fog constant layout | PS c0/c1 are fog colour/camera position, not colorScale/treeAlpha - the TreeAlpha PS cannot bind there |
| PBR fallback VS/PS family | `buildingPBRVS == NULL` selects the Xbox pair; a descriptor row cannot express a runtime shader availability |
| IV swap | Runtime handle availability, not a static variant |
| Receipt formats | They are the verification instrument; unify last (M6) |

## 6. Migration plan (each step receipt-gated)

Byte-identity criterion per step: for each of the 5 configurations (PS2, GTAIV,
Xbox, PBR, spheremap forced) the full receipt set must match the M0 golden
capture line for line: `[BldDraw]`, `[BldBlack]`, `[Tree]`, `[BldEntity]`,
`[BldPS]`, `[BldIblSamp]`, `[BldMatSamp]`, `[BldTexKey]`, `[BldDedup]`,
`[PBRConst]`, `[TACstat]`, `[BUILDING]`, `[ShadowState] bld_shadow_in/out`
(exit delta `(none)`), plus equal draw counts. No line may appear or vanish.

| Step | Change | Gate |
|---|---|---|
| M0 | Freeze baseline: capture the 5 runs above with `diagLevel=0` and `postfxDumpDebug=1`; archive logs. No code change. | Golden receipts stored |
| M1 | Add `BldVariantId`, caps/const enums, `BldVariantDesc`, `s_bldVariants`, `bldResolveVariant()`. Switch computes the id but still calls the 4 existing callbacks. | Receipts identical; temporary assert `id == old switch target` |
| M2 | `selectPS` reads `bldCurrentVariant()` for the env branch only. | Receipts identical; temporary per-mesh assert `bound == oldSelect(...)` |
| M3 | Hoist the envelope (`bldCtxBegin`, `bldStateEnter/Exit`) out of one callback at a time, in order Sphere → Xbox → PS2 → PBR. Each callback keeps its own `bldStateEnter` call site, so ordering does not move. | After each callback: its receipts identical; other variants untouched |
| M4 | Move each variant's unique per-mesh middle into `bld<Name>Mesh` (pure cut-and-paste), same order Sphere → Xbox → PS2 → PBR. | Same gate; optional `dumpbin /disasm` diff of the callback as a strong check on pure-move steps |
| M5 | Lift PBR-only blocks into cap-gated shared helpers one at a time: TAC, alpha-test policy, depth prepass, PipeChain, IBL bind/restore, c47 env, `[BldPS]` probe. Each becomes `if(caps & BLD_CAP_X) bldDoX(c);` with the body pasted verbatim. | PBR receipts identical after each block; other variants' `[ShadowState]` exit delta still `(none)` |
| M6 | Unify the receipt formatters (legacy `bldLegacyReceipt` + PBR inline) behind one function with cap-gated extra fields (ibl/env/tac/c24). Format strings stay byte-identical. | Full `[BldBlack]` line diff empty for all 5 configs |
| M7 | Delete the four callback bodies (now thin wrappers or gone). Keep the `Switch` symbol - it is the registered callback. | `grep CustomPipeRenderCB_` finds only the Switch; receipts identical |

Every step is revertible independently: the descriptor is additive until M7,
and each capability helper is a pure move behind a cap that only `pbr` sets.

## 7. Findings / risks

1. **The parity matrix's first row is stale vs the code.** It says VS c4 is
   `buildingAmbient` for PS2/Xbox/Sphere and `floor(...)` only for PBR
   (1835), but all four callbacks upload `bldUploadAmbient()` (floored):
   2388-2389, 2752-2753, 2939-2940, 3909/4080. `verify-building.md` §3 also
   describes the old "floor only PBR" contract. The descriptor must encode the
   code, not the comment - decide which one is the contract before M2.
2. **`verify-building.md`'s line anchors are stale.** It cites the matrix at
   1361-1414 (now 1818-1871), sanitize at 479-490 (now 789-800), PBR ambient
   at 2610 (now 3909). Re-anchored TreeAlpha brackets: apply 2346 / 2692 /
   2874 / 4014, restore 2623 / 2833 / 2967 / 4579. The report's conclusions
   still hold; only the coordinates moved.
3. **PBR's `rs` snapshot is post-IBL by design** (3993-3997); the Switch owns
   the true entry restore. In the unified design the PBR `setupFn` must keep
   the IBL block before `bldStateEnter` - a blind envelope hoist would restore
   the wrong tuple and the `[ShadowState]` delta would stop being `(none)`.
4. **Xbox's early return restores before returning** (2679-2684) while PBR's
   (3765-3766) does not; the envelope must not "fix" that asymmetry in M3 - it
   is observable in the `[ShadowState]` delta.
5. **Receipts are the instrument, so they migrate last.** Any reordering of
   probe vs draw (e.g. `[BldBlack]`'s before-draw reads) changes log content
   without changing pixels; M0-M5 must not touch their order.
6. **Sphere bypasses the configured pipe entirely** (4940). `bldResolveVariant`
   must test `gRenderingSpheremap` before the switch, exactly as today.
7. **Line-count estimate** (anchor-range counting, ±10%): callbacks total
   1,719 lines - PS2 396, Xbox 207, Sphere 134, PBR 982 - plus the 109-line
   Switch. Buckets: envelope ~21%, capability-gated ~38%, variant-unique ~41%.
   After M1-M5 the shared path (dispatcher + envelope + cap helpers) covers
   ~60% and the four `setupFn`s keep ~40% (PS2 ~150, Xbox ~50, Sphere ~50,
   PBR ~350 lines).
