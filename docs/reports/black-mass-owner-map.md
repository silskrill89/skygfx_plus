# Black-mass owner map - classes A / B / F

Snapshot: 2026-12-23. Scope: docs only (this file written; tree read-only otherwise).
Project: `C:\Dev\shaisse_hub\skygfx_plus`.

Question answered: for each black-mass screenshot class - **A** black building
silhouettes, **B** black ground blobs with dithered edges (= shadow composite),
**F** black point-light cones under streetlamps - which code path and files own it,
what do the Dec 22-23 logs show, which mechanism ranks first, and what single
probe discriminates it.

Evidence tags: **[SRC]** current tree source, **[LOG]** Dec 22-23 log census,
**[DOC]** prior report, **[EXE]** exe fact carried in a prior report, **[INF]**
inference. Log counts are **raw lines** and include both the timestamped line and
its `[SEQ ...]` mirror (the logging path emits both); halve for approximate events.

Sources: `docs/reports/black-mass-consolidation.md` (hereafter **BMC**),
`docs/reports/black-mass-log-reconciliation.md` (**BMLR**),
`docs/reports/shadow-black-analysis.md` (Dec 23 B analysis),
`docs/reports/corona-master.md` (F chain, facts, §5 bisect),
`docs/reports/screenshot-issues-register.md` §B/§F,
`docs/reports/dec-survey-class-map.md`, `docs/plans/next-lanes.md` rows 41-45/53-54,
`docs/plans/m1-discriminator-runsheet.md`.
**`docs/reports/light-cone-black-analysis.md` is not present in the tree** (searched
`docs/reports/` and `docs/`; the F owner documents are `corona-master.md` and
`screenshot-issues-register.md` §F). `docs/reports/black-mass-light-projection.md`
is also absent (noted in `m1-discriminator-runsheet.md:6`).

## 0. TL;DR - class -> owner table

| Class | Symptom | Primary owner path (file:line) | Secondary / alternative | Queue rows |
|---|---|---|---|---|
| **A** | flat black building silhouettes/skyline | Building draw dispatch `src/render/buildingPipe.cpp:3763-3846`; legacy GTAIV callback `:1512-1693`; PBR callback `:3042-3116`, per-mesh draw `:3168-3181`, `:3388`, `:3502-3564`, `:3590`; material bind/ambient `src/render/bld_material.cpp:217-330`, `:513-565`; receipts `src/render/bld_receipts.cpp:800-812`, `:820-861`, `:922-1011`; PBR shader `shaders/ps/VehiclePBR_Modern.hlsl:968-972`, `:1036-1039`, `:1097-1105` | Opaque stencil-volume/mask composite over geometry: `src/render/shadowContract.cpp:1183-1356`, `src/render/state_profiles.cpp:105-155`; legacy IV shader `shaders/ps/GTAIVBuilding_ps.cso` (prebuilt, no HLSL in tree) | 41, 42, 43 (also 10) |
| **B** | black ground blobs with dithered edges = shadow composite | Mask composite `shadowContract.cpp:981-1125` (`DrawRect_hook`, call site `0x71167F -> 0x727B60` installed `:1354-1356`); stencil pass span `:1183-1300`; decal spans `:529-631`; profiles `state_profiles.cpp:68-92` (`SP_ShadowDecal`), `:105-155` (`SP_ShadowVolume`), `:201-222`; opacity policy `src/render/shadows.cpp:550-565`, `:589-639`; building-side state receipt `src/render/bld_shadow.cpp:69-87`, `:110-157` | Vanilla composite with device state drift (contract off); stale stage-0 / Im2D override (`shadow-black-analysis.md` §4 c1/b1/a1/a2) | 44, 45 (also 13, 22, 24, 27) |
| **F** | black point-light cones under streetlamps | Exe call graph `0x7002D0 -> 0x700817` (cone, direct) / `0x700B6B` (glow): installs `src/render/coronaShield.cpp:961-1037`, body hook `:211-428`; cone receipt/shield `src/render/corona_draw.cpp:715-792`; raw shield/stage-0 repair `:54-131`, `:133-273`; colour wrapper `src/core/main_lights.cpp:111-112`, `:222-346`; flush state `src/render/spriteFlushShield.cpp:124-185`, `:376-521`; depth `src/render/corona_state.cpp:154-251` | Stage-0 `SELECTARG2/TFACTOR` leak; depth/prepass; unwrapped `0x700817` has no CSprite wrapper | 53, 54 (also 28, 29) |

Shared Dec 22-23 log state **[LOG]**: all 12 dated `skygfx_dbg_2026-12-2[23]*.log`
sessions are build `DrawSMAA-hoist d0886dd+1`, `pipeline=0 buildingPipe=3 (PBR)
vehiclePipe=10 colorFilter=8` (e.g. `skygfx_dbg_2026-12-23_060424.log:1-3`), with
`[ShadowContract] install SKIPPED (shadowContractEnable=0)` in every session
(24 raw lines = 12 sessions x 2 mirror; e.g. `05:07:27.253`, `06:14:07.423`,
`06:26:25.626`). Live INI at snapshot: `buildingPipe=PBR`, `shadowContractEnable=0`,
`depthPrepassEnable=0`, `stencilShadows=1`.

Dec 22-23 tag census (all 12 logs) **[LOG]**:

| Tag | Raw lines | Tag | Raw lines |
|---|---:|---|---:|
| `[BldBlack]` | 886,509 | `[FlushDraw3L]` | 1,140 |
| `[ShadowState]` | 8,015 | `[CoronaShield]` | 384 |
| `[PtLightWin]` | 3,808 | `[SpriteDepthFix]` | 374 |
| `[CoronaDepthExit]` | 1,908 | `[pointlights_install]` | 48 |
| `[CoronaBlend]` | 1,904 | `[sprite_install]` / `[cone_install]` | 24 / 24 |
| `[PtLightBody]` | 1,848 | `[ShadowContract]` | 24 |
| `[BldEntity]` | 1,835 | `[BldDraw]` | 18 |
| `[FlushDraw]` | 1,140 | `[BldTex]`, `[BldShadow]` | **0**, **0** |

Zero across the same logs **[LOG]**: `[SV-SUM]`, `[SV-CMP]`, `[SV-IN]`,
`[SV-PROF]`, `[ShadowDark]`, `[DecalOpacity]`, `[ShadowAlpha]`, `[CoronaSrc]`,
`[CoronaDraw]`, `[CoronaDrawPost]`, `[ConeReceipt]`, `[PtLightCol]`, `[ConeCol]`,
`[CoronaDepth]`, `[SpriteQuad]`, `[CoronaFlush]`, `[PoolDepth]`, `[HaloDraw]`,
`[HaloMult]`, `[CoronaStage0]`. Related non-zero receipts in the same logs:
`[CoronaExit]` 32, `[FlushShield]` 14, `[FlushShieldReapply]` 4,096,
`[SpriteWin]` 1,614.

---

## A - black building silhouettes

### A.1 Owning code path

1. **Dispatch / Switch.** `CCustomBuildingDNPipeline__CustomPipeRenderCB_Switch`
   (`src/render/buildingPipe.cpp:3763-3875`) enters the cull/alpha/ZWRITE shield,
   snapshots `bld_shadow_in` (`:3787-3797`), forces ZWRITE TRUE on all three
   layers (`:3810-3813`), then dispatches: `BUILDING_PS2`/`BUILDING_GTAIV` ->
   PS2 callback, `BUILDING_XBOX` -> Xbox, `BUILDING_PBR` -> PBR
   (`:3827-3838`). `[BldBlack]` interior probe runs after dispatch (`:3840-3846`)
   and `bld_shadow_out` after hand-back (`:3868-3872`).
2. **Legacy GTAIV / PS2 callback.** `buildingPipe.cpp:1512-1693`: IV shader swap
   decision `wantIVBuilding`/`ivBound` (`:1520-1525`), `[BldDraw] ps2_cb`
   one-shot (`:1540-1549`), per-mesh `bldSetTexture(...,0)` gate
   (`:1603-1608`), ambient upload `bldUploadAmbient()` (`:1624-1628`), per-mesh
   PS bind `buildingPipe_selectPS` / IV shader pair (`:1663-1693`).
3. **PBR callback.** `buildingPipe.cpp:3042-3116`: bind `buildingPBRPS`
   (`:3042-3043`), upload sanitised+floored ambient to PS c24 (`:3049-3052`),
   `[BldDraw] pbr_cb` (`:3060-3066`), IBL ambient weight c20 (`:3068-3070`),
   bind `g_iblTex` / bisect white to stage 3 and `[BldIblSamp]` (`:3082-3116`).
   Per-mesh loop `:3168-3181` (`bldSetTexture(...,0)`, `bldProbeStage0`),
   PS select `:3388`, `[BldBlack] pipe=pbr` fields `:3502-3564`, draw gate
   `:3590`.
4. **Material / ambient helpers.** `src/render/bld_material.cpp`:
   `bldSetTexture` (`:217-330`, null/white fallback, dedupe guard, stage-0
   first-bind pin `:294-310`, returns false if stage 0 unsampleable `:328-329`);
   `bldSanitizeAmbient` (`:513-524`); `bldFloorAmbient` with `0.02` floor
   (`:531-545`); `bldUploadAmbient` (`:553-557`); `bldAmbientBelowFloor`
   (`:561-565`). `buildingAmbient` source at `buildingPipe.cpp:437`.
   `bld_variants.cpp:32`, `:90-91` bind detail/env stages.
5. **Receipts.** `src/render/bld_receipts.cpp`: `bldReceiptWhy` returns
   `mat/notex/amb/starved/vs` or NULL (`:800-812`); `[BldBlack]` legacy receipt
   (`:922-1011`, prints `why=%s probe=%d`, effective tex, matCol, c4, rawAmb,
   tcAmb, floored, vsLum, ps, zw/blend, atomic); probe budget 4/pipe/process
   then throttled (`:820-861`); `[BldTex]` once per distinct texture
   (`:864-920`). PBR receipt is `buildingPipe.cpp:3523-3564`.
6. **PBR shader.** `shaders/ps/VehiclePBR_Modern.hlsl`: `main_building` starts
   `:968`; `diff = tex2D(diffuseTex, IN.texcoord0); baseColor = diff.rgb *
   IN.color.rgb` (`:971-972`); comment that ambient is already baked into
   `IN.color.rgb` (`:1036-1039`); `SkySample`/`SkyElevationSample` (`:194-196`);
   `SkyHemisphereTint` (`:243-267`) returns `float3(1,1,1)` for a black/undefined
   s3 sample (`:247`) and for zero ambient (`:252-253`), and otherwise a bounded
   unit-luma hue tint (`:254-266`); final `color = baseColor * ibl + specTotal +
   clusterDiffuse` (`:1097-1105`). **Consequence [SRC]:** a black IBL capture
   cannot itself zero `main_building` through `SkyHemisphereTint`; a zero must
   come from `baseColor` (`diff.rgb` / `IN.color.rgb`), a later term, or a
   different pipe (legacy IV shader).
7. **Alternative owner (overlay).** `shadowContract.cpp` stencil span
   (`:1183-1300`, `SP_ShadowVolume` apply `:1245`) + composite
   (`:981-1125`); `state_profiles.cpp:105-155`. Contract is off in Dec 22-23
   logs, so these hooks did not run; the engine's vanilla stencil pass still can.

### A.2 Dec 22-23 log evidence

- **Callback liveness / dispatch [LOG].** `[BldDraw] pbr_cb` one-shot per run:
  `[05:09:24.986] pbr_cb meshes=1 fallback=0 vsOk=1 ps=0CDB5628
  amb=(0.202,0.202,0.202) floored=0 atomic=195E3F54`
  (`060424.log`, covers the Dec 23 05:09-05:17 capture run);
  `[06:15:01.482] pbr_cb ... ps=0CFA6808 amb=(0.202,...) floored=0`
  (`062625.log`); `[06:26:58.213] pbr_cb meshes=3 ... amb=(0.250,0.250,0.200)
  floored=0` and `[06:27:01.783] ps2_cb iv=0 meshes=3` (`163638.log`).
  `[BldDraw]` total 18 raw lines over the 12 logs (9 events).
- **`[BldBlack]` is all probe, no verdict [LOG].** Across all Dec 22-23 logs:
  `why=probe probe=1` = **869,229** parsed lines; by pipe: `sphere` 755,376,
  `interior` 84,960, `iv` 28,381, `pbr` 512. **Zero** lines with
  `why=amb|mat|notex|vs|starved`; `[BldBlack]` also emitted 0 `[BldTex]` and 0
  `[BldShadow]` lines. This confirms row 41 of `next-lanes.md`: the receipt emits
  a sample, not a classification (`bld_receipts.cpp:842-861` cadence changed after
  these logs; the Dec 23 logs flooded on `why=probe`).
- **Inputs at the class-A windows are clean [LOG].** PBR example
  `[05:09:24.987] [BldBlack] pipe=pbr why=probe probe=1 tex='CJ_AIR_1'
  d3d=1BA1E7D0 matCol=255,255,255,255 surfA=1.000 surfD=1.000
  c24=(0.2020,0.2020,0.2020) rawAmb=(0.2020,0.2020,0.2020)
  tcAmb=(0.000,0.000,0.000) floored=0 vsLum=0.2020..0.8879 n=72 tac=1
  vs=0CBCE090 ps=0CDB5628 ibl=1 env=(1.00,0.000,0.150) ... zw(rw=1 dev=1)
  blend(dev=0 src=5 dst=6)` (`060424.log`). Same pattern at `05:09:24.986`
  (PBR cb) and `06:15:01.356+` (`062625.log`: `tcAmb=(0.044,0.044,0.044)`,
  textures valid, `why=probe`). So at the 05:12 class-A captures the PBR draw
  inputs the receipt reads are not zero: ambient floored value 0.202, rawAmb
  0.202, matCol white, texture/raster/d3d non-null, vertex-light floor >= 0.12,
  `ps`/`vs` non-null, `ibl=1`; the only visibly suspicious draw state is
  `blend(dev=0 src=5 dst=6)`.
- **Legacy IV path also emitted [LOG].** `pipe=iv` lines exist in the same runs
  (28,381 raw across logs): e.g. `[05:17:24.370] pipe=iv why=probe ...
  tex='sjmhoodlawn41' c4=(0.2228,0.1966,0.1937) rawAmb=(0.2228,...) floored=0
  vsLum=0.253..0.842 ps=0CBCEF68` (`060424.log`); `06:19:20.507` (`062625.log`).
  Class-A captures at 05:12 predate the first `pipe=iv` line at 05:17:24 in that
  log; `pbr` is the active callback in the 05:12 window. The 06:18-06:19 window
  has `pbr` one-shot at 06:15 plus sphere lines and first `pipe=iv` at 06:19:20.
- **Captures tied to the window [DOC/LOG].** `dec-survey-class-map.md:66,86-89`
  records three Dec 23 class-A captures at ~05:12:02/06/07 (timestamp-rounded to
  `X8I3siUPK6` 05:12:01, `2QIjYzdzN9` 05:12:04, `Kegd67t7uJ` 05:12:08; A/C
  overlap unresolved). `060424.log` covers 05:07:27-05:17:27.
- **Shared shadow state at the same time [LOG].** `[BUILDING] ZWRITE
  off/desynced` lines: 432 raw across Dec 22-23 logs (74, 110, 34, 6, 4, 130,
  46, 28 per run); e.g. `[05:15:02.691] ... cb camRas=... != screen ...` and
  `[ShadowState] bld_shadow_in` at `05:14:00.797` `drift=0x200000`. This is
  building-entry state, not proof of a stencil draw (BMC §1.6).

### A.3 Ranked mechanisms (A)

1. **Building material/PS output zero downstream of clean inputs** [SRC/LOG/INF].
   PBR `main_building` `baseColor = diff.rgb * IN.color.rgb` (`VehiclePBR_Modern.hlsl:971-972`)
   can be black if the stage-0 sample/UV/texture content or a PS constant is
   zero even when `[BldBlack]` reports tex non-null, matCol white, ambient 0.202,
   vsLum >= 0.12. BMC best-fit (a) and BMLR (a') keep this family; the Dec 23 PBR
   callback is live at the class-A window. The code now also weakens the
   "black IBL content" sub-case: `SkyHemisphereTint` returns 1 for a black sky
   sample (`VehiclePBR_Modern.hlsl:247`).
   **Discriminating probe (one):** render the first black building mesh to a
   **1x1 RT and log the PS output pixel** for that atomic (PS-output readback).
   Black -> material/PS output; non-black -> something else is painting over the
   silhouette. Pair it with a per-atomic `[BldBlack]` verdict (screen bbox +
   material) so the mesh is identified.
2. **Opaque stencil volume / mask composite covering the building silhouette**
   [SRC/LOG/INF]. `StencilPass_hook`/`DrawRect_hook` own the composite when the
   contract is on (`shadowContract.cpp:1183-1356`), but every Dec 22-23 log has
   `[ShadowContract] install SKIPPED (shadowContractEnable=0)` and zero
   `[SV-*]`, so our span did not run; the vanilla stencil pass can still draw a
   black masked volume/mask if device blend/state is drifted (BMLR ranks (b)
   leading; BMC (b) alternative; `shadow-black-analysis.md` §4 c1/c2).
   **Discriminating probe:** same camera with **`stencilShadows=0`** (one INI
   run); mass gone -> stencil family; mass stays -> building path. The 1x1 PS
   readback above also separates overlay from material in one launch.
3. **Legacy GTAIV building shader output zero** [SRC/LOG/INF]. When `ivBound`
   (`buildingPipe.cpp:1520-1525`, `:1663-1684`), the prebuilt
   `shaders/ps/GTAIVBuilding_ps.cso` runs under PS2 callback with its own c0/s0
   contract; logs contain 28,381 `pipe=iv why=probe` lines. In the 05:12 class-A
   window the callback reported `pbr`, so this is second for those frames and
   first only for frames logged `pipe=iv`/`ps2_cb iv=1`.
   **Discriminating probe:** `buildingPipe=BUILDING_PS2` A/B at the same corner
   (BMC §4 run A) plus the same 1x1 output readback on the IV mesh.
4. **PBR ambient/IBL collapse** [SRC/LOG]. Downgraded: Dec 23 `[BldBlack]` shows
   `rawAmb`/`c24` = 0.202 and `floored=0`; `SkyHemisphereTint` returns white for
   zero sky/zero ambient (`VehiclePBR_Modern.hlsl:247-253`); `[BldIblSamp]` and
   `[BldTex]` did not fire in these logs, so a bad bind/sampler is unobserved.
   **Discriminating probe:** `[BldIblSamp]` sampler tuple + s3 bind identity per
   building draw; `bldEnvReflect=0` / `pbrIblAmbientWeight=0` A/B (m1 runsheet
   R4). If `[BldBlack]` ever prints `why=amb` or `floored=1`, revisit rank 1.

**Top mechanism for A:** building draw output zero downstream of clean receipt
inputs (rank 1), with opaque stencil/mask composite as the sole untested
alternative. **One probe:** first-black-atomic PS-output readback to a 1x1 RT
(non-black output convicts the overlay; black output convicts the building
material path).

---

## B - black ground blobs with dithered edges (shadow composite)

### B.1 Owning code path

1. **Decal pass spans (contract on).** Hook map `shadowContract.cpp:15-21`:
   `0x708300` (`CShadows::RenderStaticShadows`) entry trampoline, stored call
   sites `0x53E0C8`/`0x53DDF2` -> `0x70A960`. Bodies:
   `ShadowStatic_hook`/`ShadowStaticEntry_hook`/`ShadowStored_hook`
   (`:609-631`) wrap the pass in `ShadowContract_RunEx` (`:529-597`) with
   `SP_ShadowDecal`; gate `ShadowContract_EnterGate` (`:384-403`, re-entrancy
   `s_depth`); profile apply/readback `stateProfileApply` (`state_profiles.cpp:201-222`).
2. **Stencil pass span.** `StencilPass_hook` at `0x7113B0`
   (`shadowContract.cpp:1196-1300`): opens gate (`:1202-1214`), captures base
   `StateTxn` + `StencilBlock` (`:1237-1241`), applies `SP_ShadowVolume`
   (`:1245`), entry drift check (`:1274`, `:1286`), brackets `s_svInPass++`
   around the trampoline (`:1281-1296`), restores both blocks (`:1295`).
   Install/trampoline/`0x71167F` composite interception `:1303-1372`.
3. **Mask composite.** `DrawRect_hook` (`shadowContract.cpp:981-1125`): clamps
   stencil mask to `mask & writemask` and ref into it, skips if
   `STENCILFUNC==NEVER`, clears two-sided for the composite (`:1000-1028`);
   per-frame composite accounting (`:1031-1057`); `[SV-CMP]` line with
   `cw/blend/z/stencil/col/rgba/tex` (`:1059-1096`); decal opacity policy
   `ShadowContract_CompositeDecalColor` (`:956-978`) and call-through
   (`:1099-1115`). Composite is `CSprite2d::DrawRect` `0x727B60` called from
   `0x71167F` (`:1189-1194`, `:1340-1356`).
4. **Profiles.** `state_profiles.cpp:68-92` `SP_ShadowDecal`: blend
   SRCALPHA/INVSRCALPHA, ZWRITE off, ZENABLE on, ZFUNC ALWAYS, alpha test off,
   cull NONE, fog off, color write ALL. `:105-155` `SP_ShadowVolume`: blend
   ZERO/ONE, color write ALL, ZWRITE off, ZTEST LESSEQUAL, two-sided stencil
   ALWAYS/INCR/DECR, masks 0xFFFFFFFF, flat shade. `:163-172` extended-column
   ownership; `:224-236` shadow profile table.
5. **Opacity / strength policy.** `shadows.cpp`: `Shadows_DecalOpacity`
   (`:550-565`), distance/edge fades (`:518-548`), `Shadows_DecalDrawAlpha`
   (`:567-573`), legacy composite alpha mirror of exe `0x711642-0x71165B`
   (`:589-639`), `[ShadowAlpha]` boot probe (`:641-658`). Note default
   `shadowDarkness=50` leaves the exe alpha byte-identical (`:620-624`).
6. **Building-side state receipt.** `bld_shadow.cpp:69-87` captures 23
   device+driver states plus rw tuple; formatter `:110-157` prints
   stencil/z, blend/atest/cwr and delta in->out.

### B.2 Dec 22-23 log evidence

- **Contract was off in every Dec 22-23 session [LOG].** `[ShadowContract]`
  24 raw lines = one `install SKIPPED (shadowContractEnable=0)` per session
  (mirrored): `05:07:27.253` (`060424.log`), `06:14:07.423` (`062625.log`),
  `06:26:25.626` (`163638.log`), plus all other dated logs. Zero `[SV-IN]`,
  `[SV-PROF]`, `[SV-SUM]`, `[SV-CMP]`, `[ShadowDark]`, `[DecalOpacity]`,
  `[ShadowAlpha]`: the contract hooks (`DrawRect_hook`, `StencilPass_hook`,
  decal spans) did **not** run in these logs. Any class-B blob in these runs is
  vanilla stencil/composite + device state drift, not our span (`shadow-black-analysis.md`
  §0 gating fact, §5 rank f).
- **Shadow state churn is present [LOG].** `[ShadowState]` = `bld_shadow_in`
  3,780, `bld_shadow_out` 3,828, `shadow_state` 407 raw lines. Examples at the
  class-B capture window (`060424.log`):
  `05:14:00.797 bld_shadow_in ... drift=0x200000`;
  `05:14:02.990 bld_shadow_in ... drift=0x000400`;
  `05:15:01.331 shadow_state ... z(en=1 func=4 write=0) ... drv z(... write=1)
  drift=0x400`; `05:14:00.797` `[BUILDING] cb camRas=... 1024x1024 != screen
  1920x1080`; `05:15:02.691` same. `[BUILDING] ZWRITE off/desynced` = 432 raw
  across the logs (130 in `060424.log`).
- **Flush bind evidence [LOG].** `[FlushDraw]` 1,140 / `[FlushDraw3L]` 1,140 raw.
  In `163638.log` the distinct `[FlushDraw3L]` states are 46x
  `blend(1/1/1) src(5/5/5) dst(6/6/6) zw(0/0/0) zen(1/1/1)`, 20x
  `src(2/2/5) dst(2/2/6) zw(0/0/0) zen(0/0/0)`, and **10x
  `blend(rw=1 drv=1 dev=0) src(5/5/5) dst(6/6/6)`** (first at `06:28:36.044`);
  `062625.log` has 96x normal-alpha 5/6 and 14x `dev blend=0` (first
  `06:15:21.931`); `060424.log` has `dev blend=0` at `05:09:43.812`. Device
  blend-off on a normal-alpha batch is direct support for the c1 family in
  `shadow-black-analysis.md` §4, though `[FlushDraw]` covers sprite/Im2D
  batches, not the stencil composite itself (BMLR §2.4).
- **Captures tied to the window [DOC/LOG].** `F6b0wktRxK.jpg` 05:14:13 and
  `5RmHEJUrmz.jpg` 05:15:12 (`dec-survey-class-map.md:67`) sit inside
  `060424.log` (05:07:27-05:17:27). Caveat: `F6b0wktRxK` is also classed
  BLACK-MASS in `issue-ranking.md` §4.1 (`screenshot-issues-register.md:138-139`).
  The measured artifact B exemplar `1VEU6nIZkK` (12-20) shows concrete visible
  through stipple holes and a noisy dither fringe, i.e. a blended/dithered pass
  rather than an opaque surface (`docs/reports/screenshots/gta_sa_1VEU6nIZkK.md:44-63`).
- **No receipt at the draw [LOG].** Zero `[SV-CMP]`, zero `[DecalOpacity]`,
  zero `[ShadowAlpha]`. Therefore the Dec 23 logs cannot name the state at the
  composite; mechanism ranking is carried by `shadow-black-analysis.md` §4-§5.

### B.3 Ranked mechanisms (B)

1. **c1 - device `ALPHABLENDENABLE` disabled (or c2 wrong factors) at the composite**
   [EXE/DOC/LOG/INF]. `shadow-black-analysis.md` §4 c1/c2 ranks this #1: the
   composite's only alpha is the vertex-colour alpha `(50 * [0xB7C4E8]) >> 8`
   (`shadows.cpp:589-618`; exe `0x711642-0x71165B`), and if the device blend is
   off while L1/L2 think `VERTEXALPHAENABLE=TRUE`, the black quad replaces the
   destination -> exact black stencil-shaped silhouette. Logs prove the
   ZFUNC/ZWRITE/ZENABLE L2-vs-L3 drift at the shadow sites (`0x200/0x400/0x300`)
   and `[FlushDraw3L] dev blend=0` exists; the contract is off so our hook did
   not alter anything.
   **Discriminating probe (one):** the **P1 `[CMP2]` composite-state probe** at
   `0x71167F`/`DrawRect_hook`, installed unconditionally (independent of
   `shadowContractEnable`) so it also works in the contract-off configuration:
   one line = `dev abl/src/dst/bop/cw`, `rw va`, `l2 abl/src/dst`, stage-0
   `tex/aop/args`, `ps/ovrPS`, `rgba` (`shadow-black-analysis.md` §5 P1 lines
   380-413). If `rw va=1 & dev abl=0` -> c1; `abl=1 src=6 dst=5` or
   `src=2 dst=1` -> c2. If the contract is forced on, existing `[SV-CMP]` is the
   same read-out (`shadowContract.cpp:1077-1093`).
2. **b1 - stale stage-0 texture + `ALPHAOP` selecting texture (alpha -> 255)**
   [SRC/DOC/INF]. The composite authors no stage state; `TEXTURERASTER(NULL)` is
   cached (`shadow-black-analysis.md` §4 b1); a raw stage-0 bind from a 3D pass
   or stale `ALPHAOP` makes source alpha 1. Dec 23 `[FlushDraw]` lines show
   stage-0 `s0(cop=4 ca1=2 ca2=0 ...)` consistently, proving non-canonical
   stage-0 state is common. **Discriminating probe:** same P1 line reads
   `tex != NULL`, `aop/arg` selects texture.
3. **a1/a2 - vertex colour unused (`COLORVERTEX`/`DIFFUSEMATERIALSOURCE`) or
   stale Im2D pixel-shader override** [DOC/INF]. Both replace vertex alpha 50
   with 1/opaque output; `postfx` owns global Im2D override hooks
   (`shadow-black-analysis.md` §4 a1/a2, `:330-331`). **Discriminating probe:**
   same P1 line reads `cvtx/dms/ps/ovrPS/colMod/aMod`; `rgba` alpha also
   separates.
4. **d - shadow strength global saturating** [DOC/INF]. `alpha=(50*s)>>8 & 0xFF`
   saturates to 255 at low16 `s >= 1306`; a dirty timecycle/0xB7C4E8 can do
   this. Logs have `[ShadowAlpha]` 0, so unmeasured. **Discriminating probe:**
   P1 prints `rgba` alpha and raw `[0xB7C4E8]`; healthy low16 60-200 -> alpha
   11-39 (`shadow-black-analysis.md` §5 P3).
5. **e/f - `Shadows_DecalOpacity` / `DrawRect_hook` or contract gating**
   [SRC/DOC/LOG]. `DrawRect_hook` can only lower alpha (`ShadowContract_CompositeDecalColor`,
   `shadowContract.cpp:956-978, 1105-1113`; `shadows.cpp:550-565`), never raise
   it; it did not run (contract off). `Shadows_DecalOpacity` is wired into the
   hook's composite color (`:956-978`) and legacy alpha path
   (`shadows.cpp:625-639`), but with `shadowDarkness=50` default it leaves the
   exe alpha unchanged (`:620-624`), so unwired-opacity is not a 255-alpha
   mechanism; rank last for the black-blob symptom at default INI.

**Top mechanism for B:** c1/c2 composite draw-state drift (blend disabled or
factors wrong on the device at the stencil composite). **One probe:** P1
unconditional composite-state line at `0x71167F` (`[CMP2]`, or `[SV-CMP]` with
contract on); `rw va=1 & dev abl=0` convicts c1, `tex/aop` selects texture
convicts b1, `cvtx/dms/ps` convicts a1/a2.

---

## F - black point-light cones under streetlamps

### F.1 Owning code path

1. **Exe chain / hooks [EXE/SRC].** `CPointLights::Render` at `0x7002D0` calls
   sprite primitive `0x70E780` directly at `0x700817` for `type==1` (fog cone)
   and at `0x700B6B` for types 0/3/4 (glow dots); only `0x700B6B` goes through
   the CSprite wrapper (`coronaShield.cpp:214-223`; `corona_draw.cpp:679-689`;
   `corona-master.md:48-52`). Installs: call sites `0x53E21D`/`0x53DE6B` ->
   `0x7002D0` (`coronaShield.cpp:961-982`); `0x700B6B` extension of the
   main-lights wrapper (`:984-1006`); `0x700817` cone receipt intercept
   (`:1008-1037`); producer tail flushes `0x6FB621`/`0x700BCD` (`:1039-1067`).
2. **Point-light body hook.** `CPointLights__Render_shield_hook`
   (`coronaShield.cpp:211-428`): snapshot `pre` (`:239-255`), open corona +
   point-light windows (`:265-286`), apply `SP_AdditiveGlow` blend/ZWRITE/depth
   at body entry (`:288-366`), `[PtLightWin] enter` (`:379-383`), call original
   body in `__try` (`:390-392`), exit window close + snapshot replay in
   `__finally` (`:393-427`), `[PtLightWin] exit` (`:423-427`).
3. **Cone draw receipt/shield.** `CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect_cone_receipt`
   (`corona_draw.cpp:715-792`): calls `coronaDrawRawShield("cone_0x700817")`
   (`:734`) before site policy `coronaPoolDepthPolicy(0x700817,
   "inherit-vanilla", false)` (`:735`); emits once-per-frame `[ConeReceipt]`
   with `s0` chain, tfactor, texRas, blend/src/dst/zw/zen/zf/depth (`:737-783`);
   `[CoronaDraw]` (`:786-787`); asserts depth (`:788-791`); calls original
   `0x70E780` (`:789-791`). Install chains `haloConeDrawRepair` after the policy
   (`coronaShield.cpp:1024-1035`).
   Raw shield `coronaDrawRawShield` (`corona_draw.cpp:133-273`): default
   additive pair ONE/ONE (`:134-136`), applies `SP_AdditiveGlow` blend/ZWRITE
   via park-and-set + depth force (`:150-179`), per-draw alpha-test/stage-0
   normalization (`:200-216`), BLENDOP ADD (`:219-222`), `[CoronaDrawPost]`
   (`:227-272`). Stage-0 sprite combine repair
   `coronaForceStage0SpriteChain` (`:54-131`): comment states unlit callbacks
   leave `COLOROP=SELECTARG2 COLORARG2=TEXTUREFACTOR` with black TFACTOR, giving
   the class-F black cone/quad (`:57-66`), repair forces MODULATE(TEXTURE,
   DIFFUSE) (`:95-131`). Default additive rationale at `:25-39`: glow textures
   carry a black RGB surround, `SRCALPHA` writes that surround.
4. **Cone-site additive risk.** `corona_draw.cpp:727-733` comment: the
   point-light body block is lost once the first mid-body buffered flush
   consumes the window (`spriteWindowCloseResync` pushes canonical normal-alpha),
   and unlike the glow site this cone site had no per-draw shield:
   `SRCALPHA/INVSRCALPHA over cloud1's black RGB surround paints a black cone
   (class F)`. Current tree adds `coronaDrawRawShield` at `:734` and stage-0
   repair at `:215`, but the Dec 22-23 logs do not prove it fired (see F.2).
5. **Colour wrapper (`0x700B6B`).** `src/core/main_lights.cpp:222-346`:
   `currentLight` offset -> registry index (`:247-268`); additive detect
   (`:275-286`); `pointLightSat` saturation (`:121-126`, used `:295-300`);
   `f` pass-through except negative (`:227-235`); additive premultiply by
   intensity (`:301-317`); `[HaloMult]` (`:325-329`); `[PtLightCol]` (`:330-342`);
   `[SpriteQuad]` (`:343-344`); original `EAXJMP(0x70E780)` (`:111-112`).
6. **Flush state / window close.** `spriteFlushShield.cpp`: window-close
   resync pushes canonical normal-alpha blend + ZWRITE + depth (`:124-185`);
   `SpriteFlushIndexedDraw_hook` 0x70CF20 (`:376-521`) logs `[FlushDraw]`
   (`:464-477`) and `[FlushDraw3L]` (`:478-485`), runs
   `spriteFlushReapplyConsensus` (`:498`), entry depth contract (`:503`),
   capture/orig/close (`:504-517`), then `spriteWindowCloseResync` (`:518-520`).
   Install `0x70CF62`/`0x70CF9B` -> `0x734EA0` (`:572-604`), `0x701FE9`
   (`:606-623`).
7. **Depth.** `corona_state.cpp`: `coronaParkSet` (`:123-131`),
   `coronaForceDepthTest` (`:154-220`, `[CoronaDepth]` at `:179-181`, retry
   `:216-219`), `spriteEnforceDepthContract` (`:229-251`, `[SpriteDepthFix]`
   `:239-243`). `corona_draw.cpp:312-346` `coronaPoolDepthPolicy`
   (`0x700817` inherit-vanilla, only ZENABLE true; `0x700B6B` strict
   LESSEQUAL); `corona_draw.cpp:698-713` cone draw-time depth assertion.
   CCoronas entry additive repair `corona_window.cpp:524-579` (`[CoronaShield]`
   `:568`), body probe `[CoronaBlend]` `:590-597`, exit restore `:603-649`.
   `corona-master.md` §2 facts 1-8 and §4 O1-O13 are the full F reference.

### F.2 Dec 22-23 log evidence

- **Hooks installed OK [LOG].** `[pointlights_install]` 48 raw lines across 12
  logs, both sites `0x53E21D` and `0x53DE6B` -> `0x7002D0OK`; e.g.
  `[05:07:27.444]` (`060424.log`), `[06:14:07.503]` (`062625.log`),
  `[06:26:25.738]` (`163638.log`). `[cone_install]` 24 raw, `0x00700817 op=E8
  orig=0070E780OK` at the same timestamps. `[sprite_install]` 24 raw,
  `0x00700B6B ... OK`.
- **Body and windows ran [LOG].** `[PtLightWin]` 3,808, `[PtLightBody]` 1,848,
  `[CoronaBlend]` 1,904, `[CoronaShield]` 384, `[CoronaDepthExit]` 1,908,
  `[SpriteDepthFix]` 374 raw lines. Samples (`060424.log` around 05:10):
  `05:10:01.772 [PtLightBody] additive block applied at body entry: was blend=0
  src=5 dst=6 op=1 zw=1 zen=1 zf=4 afunc=7 aref=1 sepA=0 cwr=0xF`;
  `05:10:01.823 [PtLightWin] enter corona=1 pl=1 body=1 flush=0 depth=1` then
  `exit corona=1 pl=0 body=1 flush=0 depth=0`;
  `05:10:01.823 [CoronaBlend] dev blend=1 src=2 dst=2`;
  `05:10:03.753 [CoronaShield] additive drift (forced), was src=2 dst=2 blend=0
  op=1 zw=0 atest=1 ztest=1->1`.
- **Flush state is normal-alpha + inherited stage-0 [LOG].** `[FlushDraw]`
  1,140 raw; typical at `05:10:13.907` (`060424.log`):
  `win(corona=0 pl=0 body=0 flush=0) blend=1 src=5 dst=6 op=1 zw=0 zen=1 zf=4
  atest=1 aref=100 s0(cop=4 ca1=2 ca2=0 aop=4 aa1=2 aa2=0) fvf=0x142
  stride=24 diffA=[0..255] n=84`; `05:10:15.916`: `blend=1 src=5 dst=6 ...
  zen=0 zf=8 atest=1 aref=0 ... diffA=[0..255]`; `05:10:11.891`: additive
  `blend=1 src=2 dst=2 ... atest=1 aref=1 ... diffA=[0..196] n=104`. The
  `src=5 dst=6` + `cop=4 ca2=0` state repeats in `06:18` and `06:26` windows
  (e.g. `06:18:00.486`, `06:18:10.520`, `06:27:08.709`), i.e. the exact
  normal-alpha/black-surround and non-canonical stage-0 conditions the F code
  comments name. `[FlushDraw3L]` adds device drift: e.g.
  `06:15:21.931 blend(rw=1 drv=1 dev=0) src(rw=2 drv=2 dev=5)
  dst(rw=2 drv=2 dev=6) zen(1/1/0)` and `06:28:36.044 blend(1/1/0)
  src(5/5/5) dst(6/6/6)`.
- **No cone/draw receipt fired [LOG].** `[ConeReceipt]`, `[CoronaDraw]`,
  `[CoronaDrawPost]`, `[PtLightCol]`, `[CoronaSrc]`, `[ConeCol]`,
  `[CoronaDepth]` = **0 raw lines** across all 12 log sessions (despite hooks
  installed and 1,848 body entries). So these runs do not prove what state a
  `0x700817` cone or `0x700B6B` glow draw actually carried; either no such
  sprite was issued in the sampled frames or those probe sites were not in build
  `d0886dd+1` - unresolved. Absence is not evidence of a clean cone.
- **Named capture [DOC].** Class F has only `gta_sa_5ru2fl4jxI.jpg` (12-10
  03:50:27) in `dec-survey-class-map.md:71`, outside Dec 22-23; no named F
  capture exists in the Dec 22-23 survey. `screenshot-issues-register.md:265-286`
  records F as PROBED, no receipt at the cone draw; 10+ repeat CJ-house/Grove
  cone captures exist in earlier batches (`corona-master.md:26`). `corona-master.md`
  §5 defines the A-F cone variant bisect sheet.

### F.3 Ranked mechanisms (F)

1. **Cone draw runs with normal-alpha `SRCALPHA/INVSRCALPHA` (additive body
   block lost/not applied at the unwrapped `0x700817` site) over `cloud1`'s
   black RGB surround** [SRC/DOC/LOG/INF]. `corona_draw.cpp:727-734` states this
   exact class-F mechanism: after the first mid-body buffered flush,
   `spriteWindowCloseResync` pushes canonical normal-alpha
   (`spriteFlushShield.cpp:124-185`), and unlike `0x700B6B` the cone site was
   not wrapped; `SRCALPHA/INVSRCALPHA` writes the texture's black RGB surround.
   Default additive rationale and premultiply contract are `corona_draw.cpp:25-39`,
   `corona_draw.cpp:150-179`, `main_lights.cpp:301-317`. Logs support the
   surrounding state (`[PtLightBody]` entered from `blend=0 src=5 dst=6`;
   `[FlushDraw]` shows `src=5 dst=6` with `win(corona=0 pl=0 body=0 flush=0)`;
   `[FlushDraw3L]` shows device blend off), but no `[ConeReceipt]` exists to
   prove the draw state. Current tree adds `coronaDrawRawShield("cone_0x700817")`
   at `corona_draw.cpp:734`; unverified in these logs.
   **Discriminating probe (one):** capture one streetlamp frame with a cone on
   screen and read the existing **`[ConeReceipt]`** (`corona_draw.cpp:772-783`)
   plus `[CoronaDrawPost]` (`:267-271`): if `blend=1 src=5 dst=6` at
   `0x700817` -> mechanism confirmed; if `blend=1 src=2 dst=2` -> not this
   mechanism, go to rank 2/3. `[ConeReceipt]` also prints `s0`, `tf`, `texRas`,
   `zw/zen/zf/depth`.
2. **Stale stage-0 combine `SELECTARG2` / black `TFACTOR`** [SRC/LOG/INF].
   `corona_draw.cpp:54-66` names the unlit callbacks' `TEXTUREFACTOR=0xFF000000`,
   `COLOROP=SELECTARG2`, `COLORARG2=TFACTOR`, and says the black TFACTOR gives
   the class-F black cone/quad; repair `:95-131` forces MODULATE(TEXTURE,
   DIFFUSE) when `spriteStateShield` is on (`:200-216`). Every logged
   `[FlushDraw]` shows `s0(cop=4 ca1=2 ca2=0 ...)` (SELECTARG2, inherited
   args). **Discriminating probe:** same `[ConeReceipt]` `s0(cop=?, ca1=?, ca2=?,
   tf=?)` at the cone draw; if `cop=4`/selected arg is black at the cone and the
   repair did not run, this is the painter. (The `[CoronaDrawPost]` line also
   prints `atest/afunc/aref` and stage-0; `[CoronaStage0]` logs the repair when
   it fires.)
3. **Colour wrapper output zero/dark from bad `mult`/colour/index or
   un-premultiplied additive** [SRC/DOC/INF]. `main_lights.cpp:121-126,
   247-317` now saturates, bounds the offset, and premultiplies under additive;
   `corona-master.md` §3 fixes 1-4 (wrap, `f=0`, ONE/ONE premultiply, offset
   range) and §4 O4/O8 leave stack/index/colour untested. Zero `[PtLightCol]`
   in Dec 22-23 logs. **Discriminating probe:** `[PtLightCol] inRange/mult/col/
   raw/sat/additive/out` on the black cone (or `[HaloMult]`); `inRange=0` or
   `mult`/`col` out of range convicts wrapper.
4. **Depth/occlusion or prepass** [SRC/LOG/INF]. Cone site policy
   `corona_draw.cpp:312-346, 695-713, 732-735` only guarantees ZENABLE=TRUE and
   inherits ZFUNC; some `[FlushDraw]` batches show `zen=0 zf=8` and all captures
   have `depthPrepassEnable=0` (shared LOG state). Depth normally culls a cone
   (missing), not paints it black, so rank below blend/alpha; `[CoronaDepth]`
   never fired, `[CoronaDepthExit]` 1,908 and `[SpriteDepthFix]` 374 show depth
   repairs are active elsewhere. **Discriminating probe:** `[CoronaDepth]` /
   `[PoolDepth]` read-back on a streetlamp frame plus `depthPrepassEnable=0`
   A/B (`next-lanes.md` row 54).
5. **Unwrapped `0x700817` / body block skipped** [EXE/DOC]. `0x700817` is
   unwrapped by construction (`coronaShield.cpp:216-223`; `corona-master.md`
   §2 fact 1, O5); if the body block or install is skipped the cone gets no
   shield. `[cone_install]` shows OK in all Dec 22-23 logs and `depthPrepass` is
   off, so this is a gating precondition, not a separate painter.
   **Discriminating probe:** `[cone_install] ... OK` + `[PtLightBody]` at the
   same timestamp as `[ConeReceipt]`; a cone with body block present but no
   `[ConeReceipt]` means the intercept was bypassed (or no `0x700817` draw).

**Top mechanism for F:** normal-alpha `SRCALPHA/INVSRCALPHA` over the black
texture surround at the unwrapped cone draw (additive block lost/not applied),
with stale stage-0 `SELECTARG2`/black TFACTOR as the close second.
**One probe:** the existing `[ConeReceipt]` at `0x700817` on a streetlamp frame
(blend/src/dst + s0/tf/texRas + depth) paired with `[CoronaDrawPost]`.

---

## 1. Completion condition / next actions per class

| Class | Top mechanism | Single discriminating probe | Owner file to touch |
|---|---|---|---|
| A | building material/PS output zero downstream of clean receipt inputs | 1x1 RT PS-output readback of first black atomic (+ per-atomic `[BldBlack]` verdict/bbox) | `src/render/bld_receipts.cpp`, `src/render/buildingPipe.cpp` |
| B | composite draw state c1/c2 (device blend off / wrong factors) | unconditional `[CMP2]` composite-state line at `0x71167F` (`[SV-CMP]` when contract on) | `src/render/shadowContract.cpp` |
| F | cone drawn `SRCALPHA/INVSRCALPHA` over black surround at `0x700817` | `[ConeReceipt]` + `[CoronaDrawPost]` on a streetlamp frame | `src/render/corona_draw.cpp` |

Do not change ambient floor, colour grade, or decal blend before the probes:
each has been tried and can mask the receipt that decides (BMC §4 closing note,
BMLR §5 closing note).

objective | Write `docs/reports/black-mass-owner-map.md` mapping classes A/B/F to owning code paths with file:line citations, Dec 22-23 log evidence and ranked probes | findings: class A owned by building draw (PBR `main_building`/legacy IV callback + `bld_material`/`bld_receipts`) with all 869,229 parsed Dec 22-23 `[BldBlack]` lines `why=probe probe=1` and clean inputs (`c24`/`rawAmb` 0.202, matCol white, tex valid, vsLum>=0.12) at the 05:12/06:15/06:26 windows; class B owned by shadow contract composite (`DrawRect_hook`/`StencilPass_hook`/`SP_ShadowDecal`/`Shadows_DecalOpacity`) with `[ShadowContract] install SKIPPED` in all 12 logs and zero SV-CMP/DecalOpacity/ShadowAlpha receipts, top c1/c2 blend drift per `shadow-black-analysis.md`; class F owned by exe `0x7002D0/0x700817/0x700B6B` chain (`coronaShield` body hook, `corona_draw` cone shield/stage0, `main_lights` colour wrapper, `spriteFlushShield`) with hooks installed OK but zero ConeReceipt/CoronaDraw/PtLightCol across Dec 22-23 and FlushDraw showing `src=5 dst=6`, `cop=4 ca2=0`, `win=0`; `light-cone-black-analysis.md` absent | file:line evidence: `src/render/buildingPipe.cpp:3763-3846,1512-1693,3042-3116,3502-3564`; `src/render/bld_material.cpp:217-330,513-565`; `src/render/bld_receipts.cpp:800-812,820-861,922-1011`; `shaders/ps/VehiclePBR_Modern.hlsl:968-972,1036-1039,1097-1105,243-267`; `src/render/shadowContract.cpp:529-631,981-1125,1183-1372`; `src/render/state_profiles.cpp:68-92,105-155`; `src/render/shadows.cpp:550-565,589-639`; `src/render/coronaShield.cpp:211-428,961-1037`; `src/render/corona_draw.cpp:54-131,133-273,715-792`; `src/core/main_lights.cpp:111-112,222-346`; `src/render/spriteFlushShield.cpp:124-185,376-521`; `docs/reports/shadow-black-analysis.md:328-451`; `docs/reports/corona-master.md:48-52,118-165`; logs `skygfx_dbg_2026-12-23_060424.log`, `_062625.log`, `_163638.log` | status: map written, no code or INI changed

Fix type: docs | Duration: 2026-12-23T18:18:22Z-2026-12-23T19:25:43Z | Files: docs/reports/black-mass-owner-map.md
