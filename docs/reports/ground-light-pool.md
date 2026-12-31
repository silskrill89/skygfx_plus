# Ground light pool - call trace, state table, suppression analysis

Lane: read-only recon (Explorer). Date: 2026-12-22.
Target: `E:\games\gtasa_skygfx_plus\gta_sa.exe` (shipped exe, v1.0 US layout; disassembled
with capstone, base 0x400000). SDK cross-check: `E:/SDKs/gta-reversed/source/game_sa/`
(`Shadows.cpp/.h`, `PointLights.cpp/.h`, `RenderBuffer.cpp`, `Sprite.cpp`, `Glass.cpp`,
`Entity/Vehicle/Vehicle.cpp`) and `E:/SDKs/plugin-sdk-sa`.

Evidence classes: **[V-EXE]** read from the shipped exe in this session, **[V-SDK]** named
function/global in gta-reversed/plugin-sdk, **[V-SRC]** our tree, **[V-LOG]** current
`skygfx_dbg.log` (58 MB, 371 943 lines, last write 03:28), **[INF]** inference, not yet
probed.

---

## 0. Verdict

1. **The lane's premise is only half right, and the texture mapping is off by one.**
   `headlight` / `headlight1` are **vehicle headlight beam textures**
   (`gpShadowHeadLightsTex` / `...Tex2`), queued by `CVehicle::DoHeadLightReflection*` ->
   `CShadows::StoreCarLightShadow`. Street lamps never use them. The street-lamp ground
   pool is the **CPointLights sprite batch** (`cloud1` texture) flushed at `0x700BCD`
   through the buffered-sprite flush `0x70CF20`. The only CShadows texture tied to street
   lamps is `gpPostShadowTex` (`lamp_shad_64`), and that is the dark **pole shadow**, not
   the glow. [V-EXE][V-SDK]

2. **Our code does not suppress either pool outright in the shipped configuration.**
   `shadowContractEnable = 0` in the live INI (`skygfx.ini:223`) and the log confirms
   `[ShadowContract] install SKIPPED` (`skygfx_dbg.log:53`), so the CShadows decal contract
   is not even installed. The most direct mechanism in our tree that can *remove* the
   lamp pool (rather than discolour it) is the **depth-contract pin to `ZFUNC =
   LESSEQUAL`** in the corona/sprite shield: the log shows the device holding `ZFUNC =
   ALWAYS (8)` at `CCoronas_exit` and our code rewriting it to `LESSEQUAL (4)` before
   `CPointLights` draws. The window-close resync (blend back to normal alpha, ZWRITE
   TRUE) is the second: if it fires mid-body, later pool slices lose additive blending
   and start writing depth. [V-SRC][V-LOG]

3. **The documented lamp defect is "too much", not "missing"**: additive ONE/ONE over a
   non-premultiplied cone texture and a consumed corona window. "Ground pool missing" is
   not reproducible from the current log; the discriminating receipt does not exist yet.

---

## 1. Texture init and every consumer of the headlight textures

### 1.1 Init (CShadows::Init, 0x706CD0)

| Global | Texture | Exe store | Note |
|---|---|---|---|
| 0xC403F0 | shad_rcbaron | 0x706D39 | |
| **0xC403F4** | **shad_exp** | **0x706D49** | the lane attributed `headlight` here - wrong slot |
| **0xC403F8** | **headlight** | **0x706D5C** | string pushed at `0x706D44` |
| **0xC403FC** | **headlight1** | **0x706D6C** | string pushed at `0x706D57` |
| 0xC40400 | bloodpool_64 | 0x706D7C | |
| 0xC40404 | handman | 0x706D8C | |
| 0xC40408 | wincrack_32 | 0x706D9C | |
| **0xC4040C** | **lamp_shad_64** | **0x706DA9** | street-lamp pole shadow |

(0xC403E0-0xC403EC, the car/ped/heli/bike textures, load earlier in the same block;
their stores were not re-read in this session.)

The store is *after* the next `push` in the compiler's schedule, so reading 0x706D44 as
"headlight -> 0xC403F4" is a one-slot error. Confirmed independently by
`gta-reversed Shadows.h:249-260` and `plugin-sdk-sa CShadows.h`. [V-EXE][V-SDK]

### 1.2 Consumers

| Address | Function | What it does with the texture |
|---|---|---|
| 0x6E1600 | `CVehicle::DoHeadLightReflectionTwin` | queues `gpShadowHeadLightsTex` (0xC403F8) via `StoreCarLightShadow` (0x70C500) |
| 0x6E1440 | `CVehicle::DoHeadLightReflectionSingle` | queues `gpShadowHeadLightsTex2` (0xC403FC) via 0x70C500 (call at 0x6E15E2) |
| 0x707A1D / 0x707ABA | `CShadows::StoreShadowToBeRendered` type switch | `SHADOW_INVCOLOR` -> shad_exp, `SHADOW_OIL_2` -> headlight (rare, oil fire) |
| 0x71ADA0 | `CGlass::RenderHiLightPolys` | binds headlight/shad_exp rasters directly as stage-0 texture for glass highlights |
| 0x6C64E5, 0x50F878, 0x536289, 0x536423, 0x53B66E | explosion/fire/pickup/camera code | shad_exp only |
| 0x70C92A (in 0x70C750) | `CShadows::StoreShadowForPole` | `gpPostShadowTex` -> `StoreStaticShadow` (0x70BA00, call at 0x70C93E) |

Queue gates for the vehicle pool (`gta-reversed Shadows.cpp:1128-1195`): not cutscene,
not top-down camera, camera-to-pool 2D distance < 27 m, camera outside the forward
`maxViewAngleCosine = 7.0` cone, colour fades from 18 m. Stored path
(`StoreShadowToBeRendered`) only when `isPlyrVeh || speed*dt >= 0.4`, otherwise
`StoreStaticShadow`. Stored array cap is 48 entries (`MAX_STORED_SHADOWS`,
`ShadowsStoredToBeRendered` at 0xC403DC). Street-light pole shadows are queued from
`CEntity::PreRender` (`gta-reversed Entity.cpp:601-604` plus the model switch
`:606-640`) and return early when `GraphicsHighQuality()` or
`CTimeCycle::m_CurrentColours.m_nPoleShadowStrength == 0` (`Shadows.cpp:1199-1201`).

---

## 2. Draw path and state

### 2.1 Frame order (single function, calls in program order)

| Address | Call |
|---|---|
| 0x53E0BE | `CShadows::UpdateStaticShadows` (0x707F40) |
| **0x53E0C3** | **`CShadows::RenderStaticShadows` (0x708300)** |
| **0x53E0C8** | **`CShadows::RenderStoredShadows` (0x70A960)** |
| 0x53DDE4 / 0x53DDF2 | same pair on the second caller path (gated by 0xC7C728) |
| **0x53E21D** | **`CPointLights` render body (0x7002D0)** |
| 0x53E222 / 0x53E227 | `0x553D00`, then tail jump `0x7046E0` |

So the shadow decals and the point-light cone/pool are back-to-back in the same frame;
whatever state one leaves is inherited by the next. [V-EXE]

### 2.2 CShadows passes - authored state

`RenderStoredShadows` entry (0x70A960, states via `[RwEngineInstance+0x20]`):

| Address | RW state | Value |
|---|---|---|
| 0x70A978-0x70A986 | 8 `ZWRITEENABLE` | FALSE |
| 0x70A98F-0x70A993 | 6 `ZTESTENABLE` | TRUE |
| 0x70A99C-0x70A9A0 | 12 `VERTEXALPHAENABLE` | TRUE |
| 0x70A9A8-0x70A9AB | 14 `FOGENABLE` | FALSE |
| 0x70A9B4-0x70A9B8 | 2 `TEXTUREADDRESS` | 3 (CLAMP) |
| 0x70A9C1-0x70A9C5 | 20 `CULLMODE` | 1 (NONE) |
| 0x70A9CD-0x70A9D0 | 30 `ALPHATESTFUNCTIONREF` | 0 |
| 0x70A9D9-0x70A9DD | 9 `TEXTUREFILTER` | 2 (LINEAR) |

`RenderStaticShadows` entry (0x70830E-0x70835B) is the same block minus CULLMODE and
TEXTUREADDRESS. Per shadow: `0x70AA2A` / `0x7083A4` call `SetRenderModeForShadowType`
(0x707460), then the entry texture raster is bound at `0x70AA39-0x70AA3C` /
`0x7083A9-0x7083B6` (RW state 1). [V-EXE], matches `gta-reversed Shadows.cpp:557-563,
770-777`.

`SetRenderModeForShadowType` (`gta-reversed :221-243`): DEFAULT/OIL -> SRCALPHA /
INVSRCALPHA; **ADDITIVE (headlight pool) -> ONE/ONE**; INVCOLOR -> ZERO/INVSRCCOLOR.

### 2.3 CPointLights body - authored state (0x7002E7-0x700343)

| Address | RW state | Value |
|---|---|---|
| 0x7002EF-0x7002F1 | 14 `FOGENABLE` | FALSE |
| 0x7002FA-0x7002FD | 8 `ZWRITEENABLE` | FALSE |
| 0x700306-0x70030A | 6 `ZTESTENABLE` | TRUE |
| 0x700312-0x700316 | 12 `VERTEXALPHAENABLE` | TRUE |
| 0x70031F-0x700323 | 10 `SRCBLEND` | 2 (ONE) |
| 0x70032C-0x700330 | 11 `DESTBLEND` | 2 (ONE) |
| 0x700333-0x700343 | 1 `TEXTURERASTER` | `cloud1` raster (`*0xC6AA78`) |

Draws: `0x700817` (types-1 branch, the project's "cone" receipt) and `0x700B6B` (glow
dots) both call `CSprite::RenderBufferedOneXLUSprite_Rotate_Aspect` (0x70E780). The
function tail-jumps to the buffered-sprite flush `0x70CF20` at `0x700BCD`. There is no
separate ground-pool draw: the pool is the ground-level cells of this grid plus the glow
card, all in one sprite batch. [V-EXE]

### 2.4 What neither pass authors

- **ZFUNC**: no RW renderstate exists for it in RW 3.6 (`external/d3d9/rwplcore.h:5066-5221`),
  and neither exe path writes `D3DRS_ZFUNC`. Both passes inherit the device compare.
- **Texture stage 0 ops/args**: never set by either pass; `RenderBuffer::RenderStuffInBuffer`
  (`gta-reversed RenderBuffer.cpp:78-80`) is a bare `RwIm3DTransform` +
  `RwIm3DRenderIndexedPrimitive`, so the FFP combine is whatever the previous 3D draw left.
- **ALPHABLENDENABLE**: not written by either pass. RW enables it only through the
  `VERTEXALPHAENABLE` coupling when the bound texture has *no* alpha
  (`gta-reversed`/librw `setVertexAlpha`). `headlight`/`headlight1` are 64x64 X8
  (palette alpha) and `lamp_shad_64` is 64x64 A8 (`docs/reports/oe-assets.md:85,95`),
  so the blend enable is inherited, not implied.

---

## 3. Suppression analysis of our code

| Mechanism | Street-lamp pool (CPointLights) | Vehicle headlight pool (CShadows) | Why |
|---|---|---|---|
| `shadowContract` hook on 0x70A960 | **no** | **yes, when enabled** | it only wraps CShadows static/stored calls (`shadowContract.cpp:1434-1437`, hook body `:596-600`) |
| `SP_ShadowDecal` profile | **no** | **yes** | applied by `stateTxnBegin` inside the CShadows span (`statecontract.cpp:214-238`) |
| Corona window depth forcing | **yes** | no | runs around CCoronas and CPointLights only (`coronaShield.cpp:1264-1270`, `:1569-1593`, `:727-753`) |
| Interior bracket | **no** (state); projection basis only | no | touches only `m_VectorToSun` + six shadow basis arrays (`interior_shadows.h:16-50`, `interior_shadows.cpp:66-120`) |
| Vehicle-pipe stage-0 / blend hand-back | **indirect** (FFP leak) | **indirect** (FFP leak) | both passes read inherited stage-0 (see 2.4); receipts at `vehiclePipe.cpp:5220-5233`, `5439-5460`, `5599-5609` |
| Sprite flush shield / window resync | **yes** | no | owns the 0x70CF20 flush bracket and the close-time canonical push (`spriteFlushShield.cpp:660-707`) |

### 3.1 shadowContract (0x70A960)

- Sites: `0x53E0C8` and `0x53DDF2` intercepted (`shadowContract.cpp:1436-1437`); the
  static pass is entry-hooked at 0x708300 (`:1217-1281`). Installed only when
  `shadowContractEnable=1` or the key is absent (`:1413-1418`).
- It **wraps**, not skips: `ShadowContract_Run(SP_ShadowDecal, "CShadows::RenderStoredShadows", s_origStored)`
  (`:596-600`). On exit it restores the pre-pass block and re-asserts vanilla's
  `VERTEXALPHAENABLE FALSE` / `ZWRITE TRUE` (`:423-438`).
- Under the contract the pass runs with `ZFUNC = ALWAYS` (profile), which can only *add*
  pixels for the decals. The per-type ONE/ONE for headlight entries is still applied by
  the pass itself after the profile. So this mechanism is not a suppression of the pool;
  if anything it is the designed repair for the opaque-black decals.
- Current install: **off** (`skygfx.ini:223`; `skygfx_dbg.log:53`, `"install SKIPPED
  (shadowContractEnable=0)"`). So none of this is active in the log session.

### 3.2 SP_ShadowDecal

Row at `statecontract.cpp:214-238`: blend TRUE, SRCALPHA/INVSRCALPHA, ZWRITE FALSE,
ZENABLE TRUE, **ZFUNC ALWAYS**, ALPHAFUNC GREATEREQUAL, ref 1, alpha test FALSE, ADD,
colour write ALL, CULL NONE, fog FALSE. The comment block (`:214-233`) documents that
the per-type overrides (ONE/ONE additive, ZERO/INVSRCCOLOR oil) are set by the pass
itself. No street-lamp involvement.

### 3.3 Corona window depth forcing

`coronaForceDepthTest` (`coronaShield.cpp:281-345`) parks L2 ZFUNC and pins L3 to
`D3DCMP_LESSEQUAL`; it is called per cone draw (`:1269`) and once at point-light body
entry (`:1583`). `SpriteEnforceDepthContract` (`spriteFlushShield.cpp:250-261`) does the
same at the flush boundary, and the window-close resync completes the depth contract
(`spriteFlushShield.cpp:700-702`).

This is the only our-code mechanism that changes whether ground-level additive quads are
rasterised. Vanilla inherits `ZFUNC = ALWAYS` (see 4.1), so our "fix" is a behaviour
change exactly for geometry that lies on or slightly behind the ground plane.

### 3.4 Interior bracket

`InteriorShadows_FrameEnter/Leave` (`interior_shadows.cpp:14-55`) save and rewrite
`m_VectorToSun` and the six `m_fShadow*` arrays when `*CGame::currArea != 0` or
`CCullZones::PlayerNoRain()`. No render state is touched. `StoreShadowForPole` reads
`CTimeCycle::GetVectorToSun()` / `GetShadowSide()` directly, and the headlight pool
carries its own front/side from the light matrix - so the bracket does not suppress
either pool. It only skews real-time contact decals (and pole shadows while indoors,
through the sun vector).

### 3.5 Vehicle-pipe hand-back and stage-0

The stored/static decal pass never authors stage-0. The receipts at
`vehiclePipe.cpp:5599-5609` explicitly say the decal runs after the vehicle switch and
that stage-0 is "the FFP state the decal pass never authors itself". Live receipts show
`colorop=3` (`SELECTARG2` = diffuse only) in one sample and `colorop=4` (`MODULATE`) in
another (`skygfx_dbg.log:364989`, `:370086`). With `SELECTARG2` the pool loses its
texture gradient and becomes a flat vertex-colour quad; with a stage-0 `DISABLE` or a
black `TEXTUREFACTOR` arg it would be black. This is a "drawn but wrong" class, not a
suppression.

---

## 4. Why the ground pool may be missing

### 4.1 Street-lamp pool - ranked

1. **Depth-rejected after our ZFUNC pin** [V-LOG][INF]. The log shows the device holding
   `zf=8 (ALWAYS)` when `CCoronas` exits, and our code rewriting it to `zf=4
   (LESSEQUAL)` (`skygfx_dbg.log:363856` `[CoronaDepthExit] ... capture zen=1 zf=8
   replayed=0 OK`; `:368298` `[SpriteDepthFix] CCoronas_exit depth drift (dev zen=1
   zfunc=8) - enforcing ZTEST=1 ZFUNC=LESSEQUAL`; `:368393` `[PtLightBody] ... zf=4` at
   body entry). The pool cells sit on the ground; if their z is equal-or-behind the
   depth already written by the ground, `LESSEQUAL` keeps only the equal case and
   `ALWAYS` kept everything. This is the only candidate that makes the pool *disappear*
   rather than change colour.
2. **Over-additive blend** [V-SRC][V-LOG]. `ONE/ONE` over a non-premultiplied cloud1
   alpha gradient renders the cone/pool solid (the documented "solid yellow cone").
   This is "broken appearance", not missing.
3. **Window consumed mid-body** [V-LOG][INF]. `[FlushDraw] ... win(corona=0 pl=0 body=0
   flush=0)` at `skygfx_dbg.log:368699` with `[FlushDraw3L] src(rw=2 drv=2 dev=7)`
   (`:368700`) shows a flush where the window flags are already clear and the three
   layers disagree on SRCBLEND (device DESTCOLOR vs caches ONE). If an auto-flush fires
   inside the point-light body, later pool cells lose the shield and inherit whatever
   blend the batch had.
4. **Stage-0 leak** [V-LOG][INF]. Same `[FlushDraw]` line: `s0(cop=4 ca1=2 ca2=0 aop=4
   aa1=2 aa2=0)`; a prior batch can leave `SELECTARG2`/`DISABLE` and the pool is drawn
   with vertex colour only or black.

### 4.2 Vehicle headlight pool - ranked

1. **Never queued** [V-SDK]. Gates: headlights on (`flags & 1` in
   `DoHeadLightReflection`), no cutscene, not top-down camera, < 27 m, camera outside
   the forward cone, and the 48-slot stored array not full. A night scene with the
   camera in front of the car legitimately shows no pool.
2. **Drawn but wrong** [V-SDK][V-LOG]. Inherited `ALPHABLENDENABLE` + inherited stage-0
   (X8 textures mean RW will not enable blend by itself), and, when the contract is on,
   `ZFUNC = ALWAYS` during the pass. The known opaque-black-skirt captures belong here.
3. **Queued but not drawn**: not supported - the pass iterates every stored entry and
   the static pass every static entry; no distance cull at draw time beyond `zDistance`.

### 4.3 No shadow config currently skips the decal draw

`shadowDecalPass` (`main.cpp:4778`), `shadowStatic` (`:4794`), `shadowDarkness`
(`:4769`), `shadowBlendMode` (`:4772`) and `shadowFilterQuality` (`:4766`) are parsed and
persisted but have no render consumer outside the debug menu - a grep of `src` finds only
config plumbing. The only config that can change the CShadows pass today is
`shadowContractEnable` (hook install) and the FX-quality overrides
(`shadowPed`/`shadowVehicle`/`stencilShadows`), which gate stencil volumes, not stored
decals.

### 4.4 What the log can and cannot decide

- It can decide that `shadowContract` is off in this session, and that the depth
  contract is actively rewriting `ALWAYS -> LESSEQUAL`.
- It cannot decide the pool's z or whether the ground already wrote depth there: no
  receipt prints the ground cell's z or the compare outcome. That is the missing probe.

---

## 5. Recommendation

### 5.1 Minimal receipts (read-only, one line each, throttled)

1. **`[PoolDraw]` at the point-light flush tail** (`0x700BCD` site, or inside the
   existing flush hook at `spriteFlushShield.cpp:629-658`): per batch log
   `nSprites`, first/last ground-cell `z`, `w/h`, `ZFUNC/ZENABLE/ZWRITE`,
   `SRCBLEND/DESTBLEND/BLENDENABLE`, stage-0 (`COLOROP/ARG1/ARG2`, `ALPHAOP/ARG1/ARG2`),
   and `g_inCoronasRender` at each of the two draw sites. A z value plus camera near/far
   is enough to say "in front of / behind the ground" in the next capture.
2. **`[ShadowEntry]` once per stored pass** (`0x70A960`): entry count, how many entries
   carry `gpShadowHeadLightsTex/Tex2`, inherited `ALPHABLENDENABLE`, `ZFUNC`, stage-0.
   This separates "never queued" (count 0) from "drawn but wrong" (count > 0).

### 5.2 Minimal fixes (only after 5.1 decides)

- **If depth is the cause of the missing lamp pool**: stop forcing `ZFUNC` at the
  point-light body/cone (`coronaShield.cpp:1269`, `:1583`) or force `ALWAYS` for the
  point-light batch while keeping `ZTEST = TRUE`. The glow is an additive effect;
  occlusion correctness is secondary to it being visible. If occlusion is wanted, use
  `D3DRS_DEPTHBIAS`/slope-scale for the pool quads instead of the compare.
- **If blend is the cause of the solid cone**: bisect with the existing levers
  (`coronaBlendShield`, `spriteStateShield`, `spriteFlushShield`; run sheet
  `docs/artifacts/grove-lamp-bisect.md`) before changing the ONE/ONE force.
- **For the headlight pool**: set `shadowContractEnable = 1` (the `SP_ShadowDecal`
  repair at `shadowContract.cpp:1436-1437`) and add the stored-pass stage-0 receipt.
  Do not add a new hook - the pass is already wrapped.

### 5.3 Lane ownership

- **Street-lamp pool / cone / glow** -> corona-lamp lane (`coronaShield.cpp`,
  `spriteFlushShield.cpp` owners). Not the shadows lane.
- **Vehicle headlight pool and pole shadow** -> shadows lane (`shadowContract.cpp`,
  `statecontract.cpp`, `shadows.cpp`).
- The `lamp_shad_64` pole shadow is a shadows-lane asset path (`StoreShadowForPole` ->
  `StoreStaticShadow` -> `RenderStaticShadows`).

---

## 6. Corrections to the lane's premise

- `0xC403F4` is `shad_exp`, not `headlight`; `0xC403F8` is `headlight`; `0xC403FC` is
  `headlight1`; `0xC4040C` is `lamp_shad_64`.
- `headlight` / `headlight1` are vehicle headlight beam textures, not street-lamp
  ground pools.
- "Our code never hooks" the CShadows path is false when `shadowContractEnable=1`
  (sites 0x53E0C8/0x53DDF2 and entry 0x708300); it is true only in the current INI
  where the contract is off. The queue functions `0x6E1440`/`0x6E1600` are never
  hooked.
- Street-lamp pole shadows (`lamp_shad_64`) are darker-than-ground alpha decals, not
  glow - a missing pole shadow and a missing glow have different owners.

## Appendix - address quick reference

| Address | Symbol |
|---|---|
| 0x706CD0 | CShadows::Init (texture loads 0x706D33-0x706D61) |
| 0x70C500 | CShadows::StoreCarLightShadow |
| 0x70C750 | CShadows::StoreShadowForPole (lamp tex 0x70C92A, store 0x70C93E) |
| 0x70BA00 | CShadows::StoreStaticShadow |
| 0x707390 | CShadows::StoreShadowToBeRendered (texture overload) |
| 0x707460 | CShadows::SetRenderModeForShadowType |
| 0x707F40 | CShadows::UpdateStaticShadows |
| 0x708300 | CShadows::RenderStaticShadows |
| 0x70A960 | CShadows::RenderStoredShadows |
| 0x7002D0 | point-light render body (SDK name: RenderFogEffect; draws cone 0x700817, glow 0x700B6B, flush 0x700BCD) |
| 0x70E780 | CSprite::RenderBufferedOneXLUSprite_Rotate_Aspect |
| 0x70CF20 | buffered-sprite flush |
| 0x53E0C3/C8, 0x53DDE4/DDF2 | CShadows static/stored call sites |
| 0x53E21D | point-light call site |
| 0x6E1440 / 0x6E1600 | CVehicle::DoHeadLightReflectionSingle / Twin |
