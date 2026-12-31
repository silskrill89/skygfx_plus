# Interop contracts - cross-module shared surfaces

Lane: next-lanes row 77. Date: 2026-12-23. Project: `C:\Dev\shaisse_hub\skygfx_plus`.

Single-writer contract note for the surfaces more than one translation unit
touches. Every claim below was re-read from the current tree in this lane; no
line numbers were carried over from older reports. Read-only lane apart from
this file - no build run, so receipt claims are source-verified, not
runtime-verified.

Files read for this note: `src/render/statecontract.{h,cpp}`,
`state_profiles.cpp`, `state_txn.cpp`, `state_sync.cpp`, `state_internal.h`,
`src/render/pipeline_state.{h,cpp}`, `pipelinecommon.cpp`,
`pipeline_lights.{h,cpp}`, `pipeline_ambient.{h,cpp}`, `pipeline_ibl.{h,cpp}`,
`src/render/zstate.{h,cpp}`, `src/render/depthPrepass.{h,cpp}`,
`src/render/postfx.cpp`, `src/render/sunShadow.{h,cpp}`,
`src/render/shadows.{h,cpp}`, `src/render/shadowContract.{h,cpp}`,
`src/render/spriteFlushShield.{h,cpp}`, `spriteflush_state.cpp`,
`spriteflush_consensus.cpp`, `src/render/vehicle_glass.{h,cpp}`,
`src/render/buildingPipe.cpp`, `src/render/bld_material.{h,cpp}`,
`src/render/coronaShield.cpp`, `src/render/treeWind.cpp`,
`src/extras/texdb.cpp`, `texdb_internal.h`, `texdb_lookup.cpp`,
`src/core/main_hooks.cpp`, `src/core/main_scene.cpp`, `src/skygfx.h`.

## 0. The one doctrine all of these share

Render state has three layers (`statecontract.h:16-19`, `pipeline_state.h:6-8`):

| Layer | Api | Owner of the write |
|-------|-----|--------------------|
| L1 rw cache | `RwRenderStateSet` / `RwRenderStateGet` | `pipeline_state.cpp` park helpers, `state_txn.cpp` restore, `state_sync.cpp` resync |
| L2 RW D3D9 driver cache | `RwD3D9SetRenderState` / `RwD3D9GetRenderState` (`pending[]`, flushed by `_rwD3D9RenderStateFlushCache`) | `pipeline_state.cpp` |
| L3 raw device | `IDirect3DDevice9::SetRenderState` / `GetRenderState` | **`pipeL3Set` only** (`pipeline_state.cpp:349`) |

`pipeL3Set` verifies before it writes, bumps the raw-write epoch on every real
device write, and emits a bounded `[PipeState] L3 drift` receipt on a mismatch
(`pipeline_state.cpp:404`). `pipeDeviceStateSet`
(`pipeline_state.cpp:567`) is the single chokepoint for foreign writes: it
mirrors L1 where an rw twin exists, writes L2, then pins L3 through
`pipeL3Set`. `pipeApplyWorldBaseline` (`pipeline_state.cpp:1353`) is the
frame-boundary canonical writer and logs
`[Pipeline] pipeApplyWorldBaseline: %s` (`pipeline_state.cpp:1370`).

Frame-boundary call sites: `main_scene.cpp:528`, `:669`, `:680` (`[Frame]`)
and `postfx.cpp:1968` (`[Final]`), all gated on `config->stateBaselineEnable`.
Device-reset path: `StateContract_ReleaseDeviceBlocks` and
`PipelineState_DropStateBlockCache("device reset")` at `postfx.cpp:1047,1054`,
and `StateContract_CanonicalReset("reset")` at `postfx.cpp:1074`.

## 1. Shared surfaces

### 1.1 State profiles and state transactions (`SP_*`, `ScState`, `StateTxn`)

- **Owner TUs:** `statecontract.h` is the single definition of `StateProfile`
  (`:33-53`), `ShadowProfileId` (`:66-71`), `ScState` (`:73-118`) and
  `StateTxn` (`:120-157`). `statecontract.cpp` owns `kScD3D` (`:85-117`) and
  `kScL1` (`:119-151`), exposed through `stateD3D()` (`:153`) and `stateL1()`
  (`:161`) and declared internal in `state_internal.h:10-11`.
  `state_profiles.cpp` owns `kScProfile` (`:7-169`), `kScExtendedOwned`
  (`:176-185`), `stateProfileValue` (`:202`), `stateProfileApply` (`:215`)
  and the shadow-profile mapping (`:239-264`). `state_txn.cpp` owns
  `scCapture` (`:39`), `stateTxnBeginCapture` (`:74`), `stateTxnBegin`
  (`:81`), `stateTxnBeginBlock` (`:93`), `stateTxnEnd` (`:145`) and the
  receipt writer `stateContractReceipt` (`:227-255`). `state_sync.cpp` owns
  the two-way resyncs (`:34`, `:107`).
- **Single-writer rule:** only `stateProfileApply` / `stateTxn*` write the
  profile columns; `state_txn.cpp` is the only caller of the L1/L2 restore
  legs and of `_rwD3D9RenderStateFlushCache` (`:166`), followed by the L3 pin
  loop (`:177-191`) and the optional state-block leg (`:198-208`). External
  TUs read profiles **only** through `stateProfileValue()`; no local copy of
  `SP_*`/`kScProfile` may exist (`statecontract.h:24-30`). Column order is
  fixed by `ScState`; the `SC_BASE_COUNT` hole at index 14 in both tables is
  load-bearing (`statecontract.cpp:79-84`, `state_profiles.cpp:156-161`).
  Extended columns are opt-in per profile via `kScExtendedOwned`
  (`state_profiles.cpp:171-185`).
- **Consumers:** `shadowContract.cpp` (`stateTxnBegin` `:577`, `stateTxnEnd`
  `:456`/`:595`, `stateTxnBeginCapture` `:1291`,
  `StateContract_ApplyShadowProfile(SPID_VOLUME, ...)` `:1298`),
  `coronaShield.cpp` (`:415-424`), `corona_draw.cpp` (`:229-248`),
  `corona_state.cpp` (`:253-254`), `corona_window.cpp` (`:259-262`,
  `:572-579`), `particles_gpu.cpp` (`:879`), `spriteFlushShield.cpp`
  (`:51`, `:465-478`). `postfx.cpp:16` includes the header for the reset half.
- **Receipts (all via `stateContractReceipt`, throttled per tag):**
  `[state_apply]` (`state_profiles.cpp:234`), `[state_capture]`
  (`state_txn.cpp:77`), `[state_block_capture]` (`:107`), `[state_release]` /
  `[state_restore]` / `[state_block_restore]` (`:221-223`),
  `[state_sync_dev]` (`state_sync.cpp:59`), `[state_sync_cache]` (`:140`),
  `[state_canonical_reset]` (`statecontract.cpp:203`). Format:
  `[<tag>] producer=%s profile=%s applied=%d divergence=%d [pass=%s]`
  (`state_txn.cpp:249-254`). Supporting tags: `[StateSync] fn=%s key=%u
  l2=%u l3=%u` (`state_sync.cpp:52`, `:125`), `[StateTxn] rollback=%d
  keys=%d` (`state_txn.cpp:219`), `[StateTxn] l3 pin from l2 ...` (`:187`),
  `[StateContract] released %d live state block(s) before device Reset`
  (`:136`), `[StateContract] stateTxnBeginBlock: block registry full ...`
  (`:24`).

### 1.2 PBR PS c22/c23 (`pipeUploadPBR`)

- **Owner TU:** `pipelinecommon.cpp:60-67`; single declaration at
  `skygfx.h:1503-1504`. Layout comment at `pipelinecommon.cpp:45-59`.
- **Single-writer rule:** `pipeUploadPBR` is the **only** legitimate writer of
  PS c22/c23, uploaded as one 8-float block (`:65-66`). Never issue
  `SetPixelShaderConstant(22|23, ...)` by hand: order is
  `{glossiness, specular, ...}`. Vehicle layout:
  `c22={glossiness, specular, specTint, metallicness}`, `c23={wheelFlag,
  noiseScale, edgeBlend, 0}`; building layout: `c22={glossiness, specular,
  clearcoat, subsurface}`, `c23={specularTintR, specularTintG,
  specularTintB, 0}`.
- **Consumers:** `buildingPipe.cpp:3693` (dedupe comment `:139`),
  `vehiclePipe.cpp:2581`, `:2936` (chrome rides the same upload), and the
  shared helper `vehicle_state.cpp:453`. `treeWind.h:77` and
  `pipeline_veg.h:35` record that PS c22/c23 stay owned by `pipeUploadPBR`
  (tree wind touches VS c22/c23 only).
- **Receipt:** no dedicated `pipeUploadPBR` receipt. Indirect evidence:
  `[TaxiGlass] stage=final ... c22=(...) c23=(...)` (`vehicle_glass.cpp:494`,
  readback via `GetPixelShaderConstantF(22/23)` at `:484-485`) and the
  building material readback of c4/c24 in `bld_material.cpp:511-532`.

### 1.3 Light constant block c5-c18 (`pipeline_lights.cpp`)

- **Owner TU:** `pipeline_lights.cpp`; role contract `pipeline_lights.h:4-19`.
  Owns `pipeUploadZero*`, `pipeUploadMatCol`,
  `pipeUploadLightColor*`, `pipeUploadLightDirection*`; public declarations
  stay in `skygfx.h`.
- **Single-writer rule:** all light colour/direction uploads route through
  `pipeUploadLightCore()` / `pipeUploadZeroCore()` (`pipeline_lights.cpp:99`,
  `:108`); sanitize (NaN -> 0, colour clamp `[0,16]`, direction `[-16,16]`) is
  inside the core (`:65-93`). No other TU re-implements a light upload.
- **Consumers:** building, vehicle, specular and neo pipe paths
  (`pipeline_lights.h:17-19`).
- **Receipts:** `[PipeLights] n=%d dir0=... col0=... anyNaN=%d anyZero=%d`
  once per 1 s window (`pipeline_lights.cpp:38`, window `:19-49`);
  `[PipeLightsFix] nan=%d` once on first sanitize (`:167`).

### 1.4 Shared ambient chain and PS c24

- **Owner TU:** `pipeline_ambient.cpp`; role contract
  `pipeline_ambient.h:4-16` names the single implementation per stage
  (TimecycleRead, ZeroGuard, NightCeiling, BaseFloor, VanillaGuard, PbrFloor)
  and the game-ambient frame cache. Public entry points stay in `skygfx.h`:
  `GetTimecycleAmbient`, `GetTimecycleAmbientRaw`, `GetTimecycleAmbientPBR`,
  `GetLightsMult`, `UpdateTimecycleLighting`.
- **Single-writer rule:** no other TU may re-implement a stage
  (`pipeline_ambient.h:15-16`). The building ambient floor is owned by
  `bld_material.cpp`: `bldUploadAmbient` (`:608`, declared
  `bld_material.h:24`) and `bldAmbientBelowFloor` (`bld_material.h:25`); it is
  the value every building callback uploads to VS c4 (and PS c24 on PBR).
- **PS c24 upload sites:** `buildingPipe.cpp:3148` (re-assert after TreeAlpha),
  `:3376` (PBR ambient term, same value feeds VS c4 below so c4/c24 cannot
  disagree), `treeWind.cpp:501` (TreeAlpha), `vehiclePipe.cpp:2637`, `:3106`.
- **Receipts:** `[PBR-Ambient] src world=... obj=... lightsMult=...
  interior=... pAmbient=... -> ...` (`pipeline_ambient.cpp:404`),
  `[PBR-Ambient] raw=... final=... game=... floor=...` (`:509`),
  `[PBR-Ambient] night ceiling ...` (`:186`), `[AmbChain] frame=...` (`:453`)
  and `[AmbChain] vanillaGuard 4b/5 ...` (`:469`, `:475`).

### 1.5 Depth triple: ZENABLE / ZFUNC / ZWRITEENABLE (`ZState_*`)

- **Owner TU:** `zstate.h:1-38` is the contract; `zstate.cpp` implements
  `ZState_Save` (`:46`), `ZState_Force` (`:83`), `ZState_Restore` (`:121`),
  `ZState_ForceDepthTest` (`:172`), `ZState_DisableDepth` (`:180`),
  `ZState_ForceZWrite` (`:188`).
- **Single-writer rule:** zstate.h:5-10 - the ONLY sanctioned writer of
  `D3DRS_ZENABLE`, `D3DRS_ZFUNC`, `D3DRS_ZWRITEENABLE` outside game code; the
  game's own renderer is the baseline it captures. Every write goes through
  `pipeL3Set` (`zstate.h:12-15`, `zstate.cpp:4-6`), and writes only on a real
  device diff; every real write bumps the raw-write epoch. `legacyFaithful`
  turns every `ZState_*` writer into a no-op
  (`zstate.cpp:10-18`, `:48-49`).
- **Consumers:** `chars_contract.cpp` (`:100`, `:208-209`, `:326`, `:387-388`,
  `:450`), `chars_render.cpp` (`:317-329`, `:532-537`), `coronaShield.cpp`
  (`:160-163`, `:366`, `:421`, `:609`), `corona_draw.cpp` (`:245`, `:352`),
  `corona_state.cpp` (`:191`, `:211`, `:251`), `corona_window.cpp` (`:176`,
  `:201`, `:293`, `:596`), `particles_gpu.cpp` (`:879`),
  `spriteFlushShield.cpp` (`:478`), `spriteflush_camera.cpp` (`:143`),
  `postfx_newfx.cpp` (`:265-276`), `postfx_utils.cpp` (`:394-397`),
  `vehiclePipe.cpp` (`:1343-1378`, `:2412-2531`, `:3917-3936`),
  `vehicle_state.cpp` (`:502-532`).
- **Receipts:** `[ZState] force why=%s zen=%u zfunc=%u (was %u/%u)`
  (`zstate.cpp:115`), `[ZState] restore why=%s zen=%u zfunc=%u zwrite=%u
  (was %u/%u/%u)` (`:148`), `[ZState] zwrite why=%s on=%u (was %u)` (`:203`),
  `[ZStateAudit] save mismatch ...` (`:76`), `[ZStateAudit] restore mismatch
  ...` (`:165`). All throttled; restore never trusts a cached value after a
  Reset (`zstate.h:27-34`).

### 1.6 `g_iblTex` (raw `IDirect3DTexture9*`, not `RwTexture*`)

- **Owner TU:** `postfx.cpp` defines and owns the pointer
  (`g_iblTex` at `postfx.cpp:2071`), creates it in `GetIBLTexture` (`:3597`,
  creation `:3674`, surface `:3683`), and releases it on device reset
  (`:2212`). Contents are drawn by `RenderIBLBuffer` (`postfx.cpp:3698`).
  **It is not declared in `skygfx.h`** - consumers carry a local
  `extern IDirect3DTexture9 *g_iblTex;` (`pipeline_ibl.cpp:33,83`,
  `buildingPipe.cpp:3418`, `vehiclePipe.cpp:1706,2379,2593,2948`,
  `debugmenu_ui.cpp:53`, `menu_internal.h:305`).
- **Single-writer rule:** only `postfx.cpp` assigns/releases the pointer and
  the private `g_iblSurf`. Consumers may only read the pointer and bind it raw
  on s3 (`dev->SetTexture(3, g_iblTex)`); they never `AddRef`/`Release` it.
  The once-per-frame render gate is owned by `pipeline_ibl.cpp`:
  `pipeEnsureIBLBuffer` (`:120`), frame stamp `:123-127`, camera gate
  `:132-138`. Both pipes call the gate, never `RenderIBLBuffer` directly
  (`buildingPipe.cpp:3196`, `vehiclePipe.cpp:1903`).
- **Consumers:** PBR building cb (`buildingPipe.cpp:3424`), vehicle Env cb
  (`vehiclePipe.cpp:2387`, `:2608`, `:3001`), `pipeline_ibl.cpp` probes, debug
  menu.
- **Receipts:** `[PipeIbl] capture anomaly frame=...` (`pipeline_ibl.cpp:57`)
  and `[PipeIbl] s3 leftover bind frame=...` (`:89`); `postfx.cpp:3693`
  `GetIBLTexture: OK %dx%d fmt=%s` (untagged). No lifetime receipt on reset.

### 1.7 `g_ssaoDepthTex` depth alias (prepass-owned surface)

- **Owner TUs:** two-part ownership, one pointer:
  - `depthPrepass.cpp` owns the actual quarter-res RT/DS pair
    (`s_depthTex` / `s_depthSurf` / `s_depthStencil`), its lifetime
    (`QuarterDepth_ReleaseResources` `:126`; clears the alias first at
    `:130`), and publishes through `SSAO_PublishDepthAlias` from
    `QuarterDepth_PublishToSSAO` (`:118-120`) and `QuarterDepth_Begin`
    (`:288-306`).
  - `postfx.cpp` owns the alias pointer `g_ssaoDepthTex` (`:1971`), the
    private `g_ssaoDepthSurf`, the borrowed-alias flag `s_ssaoDepthAliased`
    (`:1977`), the publish sink `SSAO_PublishDepthAlias` (`:1992-2005`) and
    the per-consumer refresh `RefreshSSAODepthAlias` (`:2222`). The sink
    never `Release`s a borrowed pair (`:1996-2001`).
- **Single-writer rule:** only `depthPrepass.cpp` (via the publish sink)
  publishes the surface while `depthPrepassEnable` is on; the INTZ branch in
  `RefreshSSAODepthAlias` returns early (`postfx.cpp:2229-2234`). The depth
  hook is removed/stubbed (`depthhook.h:1-11`, all accessors report
  unavailable), so the prepass is the live depth source. Reset order:
  `QuarterDepth_ReleaseResources()` runs before the alias clear in postfx
  (`postfx.cpp:2159-2175`). Consumers must treat `g_ssaoDepthTex == NULL` as
  "fail closed / degrade effect to off" (`depthPrepass.cpp:16-22`).
- **Consumers:** SSAO and postfx passes (`postfx.cpp:2850`, `:3116`, `:4157`,
  `:4570`, `:6142`), DOF (`:613`), temporal (`postfx_temporal.cpp:249`,
  `:479`), SSS (`chars_render.cpp:345-347`), sun-shadow composite
  (`sunShadow.cpp:728`, bound s0 at `:837`). `sunShadow.cpp:46` and
  `postfx_temporal.cpp:27` carry local externs.
- **Receipts:** `[PrepassConst] fallback=1 reason=%s` (`depthPrepass.cpp:437-438`,
  throttled tag `PrepassConst`); `[SunShadow] skip reason=%s (n=%u)`
  (`sunShadow.cpp:142`, includes `SUNSHADOW_SKIP_DEPTHTEX_NULL` at `:728`),
  `[SunShadow] on (M1): map=...` (`:320`), `[SunShadow] composite ok ...`
  (`:905`) / `composite skipped (draw faulted)` (`:910`). Untagged postfx
  evidence: `[PostFX] RefreshSSAODepthAlias: ...` (`postfx.cpp:2353`, `:2391`).

### 1.8 Shadows - legacy facade vs contract split

- **Two different owners, one shared receipt sink:**
  - `shadows.cpp` is the facade/policy owner (header contract
    `shadows.h:5-38`): mode model `SHADOW_MODE_*` and pass table
    (`shadows.h:55-80`), config resolution
    ([Shadow] mode receipts `shadows.cpp:391`, `:399`, `:717`),
    `Shadows_ContractActive` (`:409`), `Shadows_DecalOpacity` /
    `Shadows_ShadowDarkness` (`shadows.h:298-301`), `Shadows_InstallLegacyFixes`
    (`:1125`), `Shadows_InstallHooks` (`:256`), `Shadows_Init` (`:218`).
    It is a policy owner, not a renderer (`shadows.cpp:3-6`).
  - `shadowContract.cpp` is the W1 three-layer contract consumer: hooks the
    static decal entry (`0x708300`), stored call sites, the stencil pass
    (`0x7113B0`) and the composite probe (hook map `shadowContract.cpp:17-24`,
    contract summary `shadowContract.h:6-64`). It drives `StateTxn`
    (`shadowContract.cpp:456`, `:577`, `:595`, `:1291`) and
    `StateContract_ApplyShadowProfile(SPID_VOLUME, ...)` (`:1298`).
    Install entry is called from `main_hooks.cpp:167`; offline key path
    `ShadowContract_SetAutoEnable` is documented `shadowContract.h:78-88`.
  - `Shadows_Receiptf` (`shadows.cpp:925`) is the **one receipt writer** for
    both TUs (`shadows.h:21-22`, `shadows.cpp:921`). Contract TU tags are
    not renamed by the facade.
- **Single-writer rule:** legacy patches live behind
  `Shadows_InstallLegacyFixes()` only; contract state spans live only in
  `shadowContract.cpp`. `legacyFaithful` skips every StateTxn capture/apply/
  restore and the static exit re-assert (`shadowContract.cpp:69-72`). The
  `[CMP2]` probe is strictly read-only and is not installed when the contract
  is on (`shadowContract.h:66-76`, `shadowContract.cpp:1852-1863`).
- **Receipts:** `[SV-IN] #%d f=%u d=%d enter=%d sess=%d cfg=%d active=%d
  auto=%d ver=%d latch=%d | <cols>` (`shadowContract.cpp:919`),
  `[SV-PROF] #%d applied=%d base=0x%04X ext=0x%04X dev/want: ...` (`:931`),
  `[SV-OUT] #%d f=%u ret=%d applied=1 | ...` (`:940`), `[SV-CMP] ...`
  (`:1122`), `[SV-SUM] ...` (`:761`), `[ShadowDark] frame=%u composites=%d
  alphaSum=%u ...` (`:778`), `[DecalOpacity] ...` (`:1018`), `[CMP2]
  site=71167F ...` (`:1592`), `[HookChain] site=... expected=... found=...
  owner=... callthrough=...` (`:1757`), `[ShadowContract] ...` install/skip/
  fault receipts (`:326`, `:385`, `:1857`, `:1711`, `:1390`, etc.),
  `[Shadow] stats ...` / `[Shadow] %s pass=%s action=%s ...` in the facade
  (`shadows.cpp:970`, `:976`), `[ShadowAlpha] formula=...` (`shadows.cpp:206`).

### 1.9 Sprite flush shield and state-profile reads

- **Owner TUs (split of one subsystem, whole functions verbatim):**
  `spriteFlushShield.cpp` owns the contracts (`:3-42`), `Close` (`:72`),
  the hook entries (`:639-684`) and `SpriteFlushShield_InstallHooks` (`:697`);
  `spriteflush_state.cpp` owns `SpriteFlushShield_Capture` (`:43`);
  `spriteflush_consensus.cpp` owns the divergence re-apply and receipts
  (`:1-41`); `spriteflush_internal.h` / `spriteFlushShield.h` hold shared
  types. Window depth is owned by `spriteWindow.h` (`SPRITE_WIN_FLUSH`).
- **Single-writer rule:** capture runs BEFORE the flush force writes any
  state; close runs on every exit path; POD-only, no allocation
  (`spriteFlushShield.cpp:24-32`). On layer disagreement the **caches are the
  single source** and a split is never re-published
  (`spriteFlushShield.cpp:36-37`, `spriteflush_consensus.cpp:10-21`); each
  repair goes through the drifted layer's own setter, never a direct device
  write (`spriteflush_consensus.cpp:22-29`). Blend profile values are read via
  `stateProfileValue(SP_AdditiveGlow, ...)` and the z-write via
  `ZState_ForceZWrite` (`spriteFlushShield.cpp:465-478`).
- **Consumers:** the 0x70CF20 draw sites and 0x701FE9 post-fx flush, plus
  `coronaShield.cpp` and `spriteflush_camera.cpp`.
- **Receipts:** `[SfConsensus] leak state=%s why=%s mask=%u rw=%u drv=%u
  dev=%u` (`spriteflush_consensus.cpp:383-385`), `[FlushShieldReapply]
  state=%s layer=%s %u->%u why=%s` (`:379-380`), both under the
  `flushshield_reapply` throttle gate and `SPRITE_REAPPLY_MAX` cap (`:41-44`).

### 1.10 texdb and the runtime TexDbMiss receipts

- **Owner TUs:** split per `texdb_internal.h:6-17`:
  `texdb.cpp` core (plugin offset, `texdb` map `:20`/`texdbOffset` `:22`/
  `faketexinfo` `:18`/`texdbAlive` `:29`, init/teardown, TXD name tracking,
  `initTexDB` `:32`, `TexDBPluginAttach` `:100`),
  `texdb_parse.cpp` (`readTxt`, classify),
  `texdb_lookup.cpp` (`FindTexInfo` `:151`, `texdbBumpEpoch` `:139`,
  `TexDbFindCB` `:378`, `logMissOnce` `:44`, `logPedTexMissOnce` `:279`,
  `installTexDbFindCB` `:454`),
  `texdb_detail.cpp` (detail pool, affiliate chain, stochastic views).
  Role boundary: cross-TU symbols declared once in `texdb_internal.h:31-66`.
- **Single-writer rule:** the `texdb` map is mutated only in `texdb.cpp`
  (`:86`) and teardown; every mutation must be followed by
  `texdbBumpEpoch()` (`texdb_lookup.cpp:74-75` correctness rule). The plugin
  slot is written only in `TexDbFindCB` and only while
  `texdbOffset > 0 && texdbAlive` (`texdb_lookup.cpp:401`); accessors hand
  out `fakeTexInfo()` after teardown (`:321`). Surface enum fits the uint8
  field and `TexInfo` layout is append-only (static asserts `texdb.cpp:7-13`).
- **Drawing-side receipt owner:** `buildingPipe.cpp` owns `[TexDbMiss]`
  (`bldTexDbMissReceipt` `:409`, receipt `:459`, cap line `:446`), called from
  the ps2 (`:1851`), xbox (`:2290`), sphere (`:2482`) and pbr (`:3720`)
  callbacks. `texdb_lookup.cpp` owns the lookup-side receipts
  (`texdb: %s '%s' missed (%s)` `:66`, ped variant `:298`).
- **Receipts:** `[TexDbMiss] site=%s tex='%s' ctx=%s -> fallback=%s`
  (`buildingPipe.cpp:459`), `[TexDbMiss] cap reached ...` (`:446`),
  `texdb: <kind> '<name>' missed (<why>)` (`texdb_lookup.cpp:66`),
  `texdb: ped texture '%s' from TXD '%s' has no TexInfo entry (default info)`
  (`texdb_lookup.cpp:298`), `texdb: miss log full ...` (`:57`) and ped cap
  (`:291`).

## 2. Do not touch from another TU

- **Never** call `IDirect3DDevice9::SetRenderState` / `RwD3D9SetRenderState`
  for a state another module owns; route through `pipeDeviceStateSet` or the
  owning module (zstate for ZENABLE/ZFUNC/ZWRITEENABLE; `stateProfileApply` /
  `stateTxn*` for profile columns). Only `pipeline_state.cpp` writes raw L3
  and bumps the epoch.
- **Never** write `pipeL3Set`'s epoch or shadow slot from elsewhere; never
  add a second raw-writer path (pipeline_state.cpp:60-73).
- **Never** hand-upload PS c22/c23 (`SetPixelShaderConstant(22|23)`); call
  `pipeUploadPBR` (pipelinecommon.cpp:48-50).
- **Never** re-implement a light upload or bypass the sanitize core
  (pipeline_lights.h:4-19).
- **Never** re-implement an ambient stage in another TU
  (pipeline_ambient.h:15-16); consume `GetTimecycleAmbient*` /
  `buildingAmbient` / `bldUploadAmbient` instead.
- **Never** keep a local copy of `StateProfile` / `SP_*` / `kScProfile`
  (statecontract.h:24-30); read via `stateProfileValue()` /
  `StateContract_ShadowProfile()`. Do not read `kScD3D` / `kScL1` directly
  (use `stateD3D()` / `stateL1()`; state_internal.h:8-9). Do not renumber the
  `SC_BASE_COUNT` hole.
- **Never** `Release` `g_iblTex`, `g_ssaoDepthTex`, or the alias surface from
  a consumer; they are owned/released by `postfx.cpp` (and `depthPrepass.cpp`
  for the prepass RT). Bind raw and treat NULL as feature-off. Do not add a
  declaration of these globals to `skygfx.h` without updating every local
  extern.
- **Never** assign `g_ssaoDepthTex` directly; publish through
  `SSAO_PublishDepthAlias` (`QuarterDepth_PublishToSSAO`). Never call
  `RenderIBLBuffer` directly; call `pipeEnsureIBLBuffer`.
- **Never** emit a shadow receipt with a second writer; both shadow TUs go
  through `Shadows_Receiptf` (`shadows.h:361`, `shadows.cpp:925`). Never
  install the `[CMP2]` probe while the contract is on, and keep it read-only.
- **Never** bypass the flush shield's capture/close pairing or re-publish a
  three-layer split from consensus repair (spriteFlushShield.cpp:22-42).
- **Never** write the `texdb` plugin slot or map directly; use
  `FindTexInfo` / `RwTextureGetTexDBInfo` and `texdbBumpEpoch` in the
  `texdb_*.cpp` owner TUs.
- **Never** leave a default-pool `IDirect3DStateBlock9` alive across device
  `Reset`; the block registry (`state_txn.cpp:12-34`) and
  `StateContract_ReleaseDeviceBlocks` exist for that.

## 3. Contracts table

| Surface | Owner TU (definition) | Single-writer rule | Read consumers | Receipt tag (file:line) |
|---|---|---|---|---|
| `StateProfile` / `ScState` / `StateTxn` | `statecontract.h:33-157`, `statecontract.cpp:85,119`, `state_profiles.cpp:7,176` | profile tables owned in `state_profiles.cpp`; txn lifecycle in `state_txn.cpp` | `shadowContract.cpp`, `corona*.cpp`, `particles_gpu.cpp`, `spriteFlushShield.cpp`, `postfx.cpp` | `[state_apply]` `state_profiles.cpp:234`; `[state_capture]`/`[state_restore]`/`[state_release]`/`[state_block_*]` `state_txn.cpp:77,107,221-223`; `[state_sync_dev]`/`[state_sync_cache]` `state_sync.cpp:59,140`; `[state_canonical_reset]` `statecontract.cpp:203` |
| L1/L2/L3 primitives + baseline | `pipeline_state.cpp` (`pipeL3Set:349`, `pipeDeviceStateSet:567`, `pipeApplyWorldBaseline:1353`) | `pipeL3Set` only L3 writer; epoch file-local | all pipes, `statecontract.cpp`, `spriteFlushShield.cpp` | `[PipeState] L3 drift` `pipeline_state.cpp:404`; `[Pipeline] pipeApplyWorldBaseline` `:1370`; `[StateBlock] cache dropped` `:345` |
| PS c22/c23 | `pipelinecommon.cpp:60` | `pipeUploadPBR` only | `buildingPipe.cpp:3693`, `vehiclePipe.cpp:2581,2936`, `vehicle_state.cpp:453` | none dedicated; indirect `[TaxiGlass] ... c22/c23` `vehicle_glass.cpp:494` |
| Light constants c5-c18 | `pipeline_lights.cpp` | `pipeUploadLightCore` / `pipeUploadZeroCore` | building, vehicle, specular, neo pipes | `[PipeLights]` `pipeline_lights.cpp:38`; `[PipeLightsFix]` `:167` |
| Ambient chain + PS c24 | `pipeline_ambient.cpp`; building floor `bld_material.cpp:608` | one impl per stage; `bldUploadAmbient` only floor | `buildingPipe.cpp:3148,3376`, `treeWind.cpp:501`, `vehiclePipe.cpp:2637,3106` | `[PBR-Ambient]` `pipeline_ambient.cpp:404,509`; `[AmbChain]` `:453,469,475` |
| ZENABLE/ZFUNC/ZWRITEENABLE | `zstate.h`, `zstate.cpp:46,83,121,188` | `ZState_*` only; writes via `pipeL3Set` | chars, corona, particles, spriteflush, postfx, vehicle | `[ZState]` `zstate.cpp:115,148,203`; `[ZStateAudit]` `:76,165` |
| `g_iblTex` | `postfx.cpp:2071,3597` (pointer + create/release) | only `postfx.cpp` mutates; gate `pipeEnsureIBLBuffer` `pipeline_ibl.cpp:120` | `buildingPipe.cpp:3424`, `vehiclePipe.cpp:2387,2608,3001`, `pipeline_ibl.cpp` | `[PipeIbl] capture anomaly` `pipeline_ibl.cpp:57`; `[PipeIbl] s3 leftover bind` `:89` |
| `g_ssaoDepthTex` alias | `depthPrepass.cpp` (RT/DS), `postfx.cpp:1971,1992` (pointer/sink) | publish via `SSAO_PublishDepthAlias`; consumer never releases | SSAO/DOF/temporal/SSS (`postfx.cpp`, `postfx_temporal.cpp:249`, `chars_render.cpp:345`), `sunShadow.cpp:728` | `[PrepassConst]` `depthPrepass.cpp:437`; `[SunShadow] skip/composite` `sunShadow.cpp:142,905,910` |
| Shadow legacy vs contract | `shadows.cpp` (facade/policy), `shadowContract.cpp` (hooks + txn) | one receipt writer `Shadows_Receiptf` `shadows.cpp:925`; `[CMP2]` read-only | `main_hooks.cpp:167`, `main_hooks.cpp:528` | `[SV-IN]` `shadowContract.cpp:919`; `[SV-PROF]` `:931`; `[SV-OUT]` `:940`; `[SV-CMP]` `:1122`; `[SV-SUM]` `:761`; `[ShadowDark]` `:778`; `[DecalOpacity]` `:1018`; `[CMP2]` `:1592`; `[HookChain]` `:1757`; `[Shadow] mode/stats` `shadows.cpp:391,399,717,970,976` |
| Sprite flush shield | `spriteFlushShield.cpp`, `spriteflush_state.cpp:43`, `spriteflush_consensus.cpp` | capture before force, close on every exit; caches = consensus | `coronaShield.cpp`, `spriteflush_camera.cpp`, 0x70CF20/0x701FE9 hooks | `[SfConsensus] leak` `spriteflush_consensus.cpp:383`; `[FlushShieldReapply]` `:379` |
| texdb + `[TexDbMiss]` | `texdb.cpp` system; lookup `texdb_lookup.cpp`; build-side `buildingPipe.cpp:409` | map/slot only in texdb TUs; `texdbBumpEpoch` after mutation | building/vehicle/ped texture paths via `TexInfo` getters | `[TexDbMiss]` `buildingPipe.cpp:459`; `texdb: ... missed` `texdb_lookup.cpp:66`; ped receipt `:298` |

## 4. Receipt verification (this lane)

| Receipt claim | Status | Evidence |
|---|---|---|
| `[SV-IN]` | verified in source | `shadowContract.cpp:919` |
| `[SV-CMP]`, `[SV-SUM]`, `[ShadowDark]`, `[DecalOpacity]` | verified in source | `:1122`, `:761`, `:778`, `:1018` |
| `[CMP2]` | verified in source | `shadowContract.cpp:1592`; read-only contract `shadowContract.h:66-76` |
| `[StateSync]` | verified in source | `state_sync.cpp:52`, `:125`; contract `state_sync.cpp:4-11` |
| `[PBR-Ambient]`, `[AmbChain]` | verified in source | `pipeline_ambient.cpp:404,509,186`, `:453,469,475` |
| `[PrepassConst]` | verified in source | `depthPrepass.cpp:437-438` |
| `[SunShadow]` | verified in source | `sunShadow.cpp:142,192,320,433,510,905,910,920` |
| `[Glass]` | verified in source | `vehicle_glass.cpp:834` (first 16 draws, `:795-799`) |
| `[SfConsensus]` | verified in source | `spriteflush_consensus.cpp:383` |
| `[TexDbMiss]` | verified in source | `buildingPipe.cpp:459` (comment `:382-393`) |
| `[ZState]` / `[ZStateAudit]` | verified in source | `zstate.cpp:76,115,148,165,203` |
| `[PipeLights]` / `[PipeLightsFix]` | verified in source | `pipeline_lights.cpp:38,167` |
| `pipeUploadPBR` runtime receipt | **not verified - none exists** | no `dbglog` in `pipelinecommon.cpp`; only indirect `[TaxiGlass]` c22/c23 readback `vehicle_glass.cpp:494` |
| `[PipeIbl]` | verified in source | `pipeline_ibl.cpp:57,89` |
| `[StateContract]` block release | verified in source | `state_txn.cpp:136`; contract `statecontract.h:194-197` |
| `[Shadow]` facade receipts | verified in source | `shadows.cpp:391,399,717,970,976` |
| Runtime log presence of any tag above | **not verified** | read-only lane; no game run, no `skygfx_dbg.log` sampled |
| Stale cross-reference: `statecontract.h:159` cites `skygfx.h:1399` for `pipeDeviceStateSet`/`pipeL3Set` | note | current declarations are `skygfx.h:1522` (`pipeL3Set`) and `:1530` (`pipeDeviceStateSet`); comment-only drift |
| Stale include comments: `buildingPipe.cpp:86` and `vehiclePipe.cpp:195` say `pipeEnsureIBLBuffer (pipelinecommon.cpp)` | note | implementation is `pipeline_ibl.cpp:120` (pure move); comment-only drift |
