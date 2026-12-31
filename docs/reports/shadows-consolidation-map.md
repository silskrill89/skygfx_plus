# Shadows consolidation map (SD-A1 inventory)

**Tree:** `C:\Dev\shaisse_hub\skygfx_plus` (GTA SA ASI plugin, RW 3.6 / D3D9).
**Scope:** every shadow-related symbol in `src/` and the shadow-relevant shaders in `shaders/`.
**Target TU:** `src/render/shadows.{h,cpp}` (currently the SD-F1 skeleton: API only, no callers).

> **Snapshot caveat.** Other SD lanes are editing this tree while this scan runs
> (`interiorShadows.h`, `buildingPipe.cpp`, `skygfx.h` and `main.cpp` all changed
> between reads in this session). Every `file:line` below is from the scan
> snapshot, not from git HEAD. Re-run the map before executing a move.
> `premake5.lua:53-61` globs `src/render/*.*`, so adding/moving files inside
> `src/render` needs no project-file change.

**Legend.** *Owns today* = TU that defines the symbol. *Proposed home*:
**move** = into `shadows.cpp`; **stay** = leave where it is (possibly with a
thin accessor in `shadows.h`).

---

## 1. `src/render/shadowContract.cpp` + `.h`

The whole contract module is the largest single shadow body in the tree.
Depends on `statecontract.h` (StateTxn, ScState, stateL1/stateD3D), `pipelinecommon`
(`pipeL3Set`, `pipeDeviceStateSet`), `rw/gta.h` (`d3d9device`), `InterceptCall`/`InjectHook`,
`config`, `dbglog`.

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `ShadowContract_SetAutoEnable` | shadowContract.h:43, shadowContract.cpp:66 | Arms self-enable when the INI key is absent | shadowContract.cpp | **move** | Called from main before install; needs a shadows.h entry point |
| 2 | `ShadowContract_Run` | shadowContract.h:50, shadowContract.cpp:454 | Runs one pass under the contract | shadowContract.cpp | **move** | Public API used by hooks only |
| 3 | `ShadowContract_RunEx` | shadowContract.cpp:393 | Capture/apply/restore span + SEH containment | shadowContract.cpp | **move** | Core; uses StateTxn + exit-state re-assert |
| 4 | `ShadowContract_InstallHooks` | shadowContract.h:56, shadowContract.cpp:622 | Byte-verified install of 4 CShadows call sites + stencil pass | shadowContract.cpp | **move** | Called from `installDeferredHooks` (main.cpp:3155); becomes `Shadows_InstallHooks` |
| 5 | `StencilBlock`, `StencilDir`, `StencilBlock_Transfer` | shadowContract.cpp:88-164 | L1/L2/L3 save-restore of stencil/shade-mode/texture tail | shadowContract.cpp | **move** | Uses `stateL1`/`stateD3D`, `pipeL3Set`, `RwD3D9*` |
| 6 | `StencilBlock_Release` | shadowContract.cpp:171 | Drops the `GetTexture` reference | shadowContract.cpp | **move** | Backlog leak fix lives here (MASTER-TODO:115) |
| 7 | `ShadowContract_StencilBits` | shadowContract.cpp:184 | Format → stencil-bit count | shadowContract.cpp | **move** | Pure |
| 8 | `ShadowContract_DepthStencilProbe` | shadowContract.cpp:202 | Queries bound DS surface/format | shadowContract.cpp | **move** | Device-dependent; also consumed by auto-enable |
| 9 | `ShadowContract_SessionEnabled` + `s_autoEnable`/`s_installVerified`/`s_sessionEnable`/`s_probeTried`/`s_lastProbeMs` | shadowContract.cpp:52-59, 234 | Runtime gate; first-use DS probe latch | shadowContract.cpp | **move** | Reads `config->shadowContractEnable`; retries 1/s |
| 10 | `ShadowContract_ProbeReceipt` + `s_receiptTried`/`s_lastReceiptMs` | shadowContract.cpp:61-63, 276 | `[ShadowContract] probe ... baseDrift/extDrift` receipt | shadowContract.cpp | **move** | 1 s private gate; reads StateTxn + StencilBlock |
| 11 | `ShadowContract_Enter` + `s_depth` | shadowContract.cpp:44, 312 | Re-entrancy depth + gate | shadowContract.cpp | **move** | Render-thread only |
| 12 | `ShadowContract_Restore` | shadowContract.cpp:326 | SEH-guarded stencil restore + txn end | shadowContract.cpp | **move** | Nested-`__except` constraint (C2702) is why it is a separate function |
| 13 | `ShadowStatic_ExitState` | shadowContract.cpp:367 | Re-asserts vanilla exit (vertex alpha FALSE, ZWRITE TRUE) | shadowContract.cpp | **move** | Anchored to gta-reversed Shadows.cpp:644-645 |
| 14 | `ShadowContract_ApplyExitState` | shadowContract.cpp:377 | SEH wrapper for the exit re-assert | shadowContract.cpp | **move** | Called from `__finally` |
| 15 | `ShadowStatic_hook`, `ShadowStored_hook`, `s_origStatic`, `s_origStored` | shadowContract.cpp:39-40, 463, 470 | Hook bodies for 0x708300 / 0x70A960 | shadowContract.cpp | **move** | `SP_ShadowDecal` profile; stored pass has no exit re-assert by design |
| 16 | `StencilPass_hook` + `kStencilPassAddr`/`kStencilHead`/`kStencilCopied`/`kStencilPrologueLen`/`s_stencilTrampoline` | shadowContract.cpp:518-583 | Trampoline hook at 0x7113B0 (CStencilShadows::RenderStencilShadows) | shadowContract.cpp | **move** | Capture-only txn; prologue byte-verified |
| 17 | `ShadowContract_InstallStencilPass` | shadowContract.cpp:586 | VirtualAlloc trampoline + `InjectHook` | shadowContract.cpp | **move** | Independent of the 4 call sites |

## 2. `src/render/interiorShadows.{h,cpp}`

No hooks; a frame bracket over `CTimeCycle::m_VectorToSun` (0xB7CA50). Depends on
`rw/gta.h` (`CGame__currArea`) and `neoWaterdrops.cpp` (`CCullZones::PlayerNoRain`).

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `InteriorShadows_FrameEnter` | interiorShadows.h:52, interiorShadows.cpp:116 | Saves + overrides 16 sun vectors when indoors/sheltered | interiorShadows.cpp | **move** | Called from `RenderScene_before` (main.cpp:2094) |
| 2 | `InteriorShadows_FrameLeave` | interiorShadows.h:56, interiorShadows.cpp:155 | Restores saved vectors | interiorShadows.cpp | **move** | Called from `RenderScene_after` (main.cpp:3075) |
| 3 | `InteriorShadows_SetEnabled` + `s_enabled` | interiorShadows.h:62, interiorShadows.cpp:64, 94 | Master switch (default true) | interiorShadows.cpp | **move** | New in this snapshot; no menu row yet |
| 4 | `InteriorShadows_IsEnabled` | interiorShadows.h:63, interiorShadows.cpp:100 | Reads the switch | interiorShadows.cpp | **move** | |
| 5 | `InteriorShadows_InstallHooks` | interiorShadows.h:67, interiorShadows.cpp:178 | Retired no-op (kept for linking) | interiorShadows.cpp | **move** | Remove the call when the module moves |
| 6 | `InteriorShadowsFrameScope` | interiorShadows.h:71 | RAII bracket | interiorShadows.h | **move** | Normal unwinding only |
| 7 | `SunVectorsReadable` | interiorShadows.cpp:75 | VirtualQuery guard on the 192-byte span | interiorShadows.cpp | **move** | Safety for detach/teardown |
| 8 | `kSunVectors`, `s_savedSun`, `s_savedValid` | interiorShadows.cpp:55-60 | Game pointer + saved copy | interiorShadows.cpp | **move** | Static POD |
| 9 | `Shadows_InteriorSunEnter/Leave`, `Shadows_InteriorSetEnabled`, `Shadows_InteriorEnabled`, `ShadowsInteriorFrameScope` | interiorShadows.h:80-84 | Inline alias layer already sketched for the merge | interiorShadows.h | **move** (becomes canonical in shadows.h) | Alias table at interiorShadows.h:31-48 documents the mapping |

## 3. `src/render/shadows.{h,cpp}` (the target)

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `ShadowMode` enum | shadows.h:32-37 | Off / Legacy / Contract / Map | shadows.cpp | **stay** | |
| 2 | `Shadows_Init` | shadows.h:40, shadows.cpp:50 | One-time reset | shadows.cpp | **stay** | TODO(hook) body |
| 3 | `Shadows_Shutdown` | shadows.h:44, shadows.cpp:61 | Releases state | shadows.cpp | **stay** | |
| 4 | `Shadows_InstallHooks` | shadows.h:48, shadows.cpp:74 | Hook-install latch | shadows.cpp | **stay** | No caller yet; the consolidation's install entry |
| 5 | `Shadows_FrameBegin` | shadows.h:52, shadows.cpp:89 | Scene bracket begin | shadows.cpp | **stay** | No caller yet |
| 6 | `Shadows_FrameEnd` | shadows.h:53, shadows.cpp:98 | Scene bracket end | shadows.cpp | **stay** | No caller yet |
| 7 | `Shadows_SetMode` / `Shadows_GetMode` + `s_mode` | shadows.h:58-59, shadows.cpp:32, 111, 122 | Mode accessors | shadows.cpp | **stay** | `config->shadowMode` exists but is not wired here |
| 8 | `Shadows_Log` | shadows.h:64, shadows.cpp:132 | `[Shadows/<tag>]` receipt | shadows.cpp | **stay** | Uses `dbglog` |
| 9 | `s_inited`, `s_hooksInstalled`, `s_frameActive` | shadows.cpp:35-43 | POD latches | shadows.cpp | **stay** | `/Zc:threadSafeInit-` doctrine |

## 4. `src/render/statecontract.{h,cpp}` - shadow profiles (shared registry)

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `SP_ShadowDecal` + kScProfile row | statecontract.h:45; statecontract.cpp:213-237 | Decal-composite profile (blend SRCALPHA/INVSRCALPHA, ZFUNC ALWAYS, AT off, cull NONE) | statecontract.cpp | **stay** | Consumed by shadowContract hooks |
| 2 | `SP_ShadowVolume` + kScProfile row | statecontract.h:51; statecontract.cpp:250-289, name :312 | Two-sided stencil-volume profile | statecontract.cpp | **stay** | Appended after `SP_Multiply`; ordinal stability matters |
| 3 | `ShadowProfileId` (`SPID_DECAL`, `SPID_VOLUME`) | statecontract.h:66-71 | Id → StateProfile mapping | statecontract.h | **stay** | shadows.cpp should consume this, not ordinals |
| 4 | `SC_Stencil*`, `SC_ShadeMode`, `SC_TextureRaster`, `SC_BASE_COUNT` | statecontract.h:100-117 | Extended state columns | statecontract.h | **stay** | StateTxn still owns base block only |
| 5 | `kScExtendedOwned` | statecontract.cpp:297-306 | Which extended columns a profile owns | statecontract.cpp | **stay** | Zero for all pre-SP_ShadowVolume profiles |
| 6 | `StateContract_ShadowProfile` / `StateContract_ApplyShadowProfile` | statecontract.h:163-164 | Shadow-profile accessors/apply leg | statecontract.cpp | **stay** | shadows.cpp becomes the caller |
| 7 | `stateTxnBeginCapture` | statecontract.h:167 | Capture-only txn for the stencil pass | statecontract.cpp | **stay** | shadowContract.cpp:543 is the only caller |
| 8 | `StateTxn` (`captured`, `l3Valid`, `captureOnly`) | statecontract.h:120-145 | Txn payload used by the contract | statecontract.h | **stay** | Shared with every profile |
| 9 | Shadow ownership notes | statecontract.cpp:49, 54-68, 361-363 | Document the stencil tail split with StencilBlock | statecontract.cpp | **stay** | Update comments when shadowContract moves |

## 5. `src/render/pipelinecommon.cpp`

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `pipeProbeShadowState` + `[ShadowState]` receipt + comment block | pipelinecommon.cpp:2315-2369 | Throttled stencil/depth L2-vs-L3 probe | pipelinecommon.cpp | **move** | Only caller is `FX::GetFxQuality_stencil` (main.cpp:1568); declared `extern` locally there |
| 2 | `pipeL3Set`, `pipeDeviceStateSet` | pipelinecommon.cpp (chokepoints) | L1/L2/L3 state writes | pipelinecommon.cpp | **stay** | shadowContract restore depends on them |

## 6. `src/render/buildingPipe.cpp` - extended shadow receipt + depth prepass

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `BLDSH_*` enum | buildingPipe.cpp:3238-3244 | 23-field receipt column ids | buildingPipe.cpp | **move** | Local enum; shadows.h cannot see it today |
| 2 | `g_bldShadowIds` | buildingPipe.cpp:3250 | D3D state id table (extern linkage) | buildingPipe.cpp | **move** | Comment says shadows.cpp is the extraction target |
| 3 | `g_bldShadowNames` | buildingPipe.cpp:3261 | Column names | buildingPipe.cpp | **move** | |
| 4 | `g_bldShadowCount` | buildingPipe.cpp:3269 | Table length for other TUs | buildingPipe.cpp | **move** | Added for consumers that cannot see the enum |
| 5 | `BldShadowSnapshot` | buildingPipe.cpp:3273 | L3/L2/L1 snapshot POD | buildingPipe.cpp | **move** | Needs a shadows.h declaration |
| 6 | `BldShadowReceiptFn`, `g_bldShadowReceiptFn` | buildingPipe.cpp:3285, 3306 | Receipt sink function pointer | buildingPipe.cpp | **move** | shadows.cpp is meant to assign it; no assignment exists yet |
| 7 | `bldShadowDriftMask` | buildingPipe.cpp:3291 | L2-vs-L3 mask | buildingPipe.cpp | **move** | |
| 8 | `bldShadowCapture` | buildingPipe.cpp:3311 | Reads 23 device/driver states + 5 L1 values | buildingPipe.cpp | **move** | Hot path; called only when the throttle fires |
| 9 | `bldShadowAppendDelta` | buildingPipe.cpp:3329 | Entry→exit delta formatting | buildingPipe.cpp | **move** | |
| 10 | `bldShadowReceiptDefault` | buildingPipe.cpp:3349 | Default `[ShadowState]` formatter | buildingPipe.cpp | **move** | Replacing it must not change capture |
| 11 | `bldShadowLog` | buildingPipe.cpp:3402 | Calls the sink | buildingPipe.cpp | **move** | |
| 12 | `bld_shadow_in` / `bld_shadow_out` call sites | buildingPipe.cpp:3430-3435, 3502-3504 | Throttled capture points in the Switch | buildingPipe.cpp | **stay** (call into shadows) | Entry snapshot must stay *before* the shield writes |
| 13 | Depth prepass draw + `#include "depthPrepass.h"` | buildingPipe.cpp:10, 3056-3072 | Draws PBR meshes into the quarter-res depth RT | buildingPipe.cpp | **stay** | Depends on `depthPrepassEnable`, `QuarterDepth_*`; runs inside the building callback |

## 7. `src/render/depthPrepass.{h,cpp}` - depth/D3D shadow parts

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `QuarterDepth_Begin` | depthPrepass.h:20, depthPrepass.cpp:206 | Saves RT/DS/viewport/z/stencil/scissor and binds the quarter-res target | depthPrepass.cpp | **stay** | Re-binds the depth-stencil; must not run inside a shadow contract span |
| 2 | `QuarterDepth_End` | depthPrepass.h:23, depthPrepass.cpp:324 | Restores everything saved by Begin | depthPrepass.cpp | **stay** | `s_saved.ds` restore at :331 |
| 3 | `QuarterDepth_GetPS` | depthPrepass.h:27, depthPrepass.cpp:78 | Lazy loads `DepthPrepass.cso` | depthPrepass.cpp | **stay** | `IDR_DEPTHPREPASSPS` (resources/resource.h:25, Resource.rc:45) |
| 4 | `QuarterDepth_PublishToSSAO` | depthPrepass.h:31, depthPrepass.cpp:90 | Publishes the SSAO depth alias | depthPrepass.cpp | **stay** | postfx.cpp:6249 consumes it |
| 5 | `QuarterDepth_ReleaseResources` | depthPrepass.h:36, depthPrepass.cpp:98 | Device-reset release | depthPrepass.cpp | **stay** | |
| 6 | `s_depthStencil`, `QuarterDepth_TargetCreate`, `SetDepthStencilSurface` | depthPrepass.cpp:39, 128-186, 253 | Owns the non-MSAA D24S8 (D16 fallback) DS | depthPrepass.cpp | **stay** | This DS is what shadowContract's depth-stencil probe inspects when both are live |
| 7 | `depthPrepassEnable` consumer | depthPrepass.cpp:208; main.cpp:4301, 5271 | INI → config → gate | Config/main | **stay** | Also in `MENUSETTINGS` (main.cpp:5683) but has no debug-menu row |

## 8. `src/render/mirrorPass.cpp` - MirrorDepth receipt

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `MirrorDepthSnap` | mirrorPass.cpp:956 | L1/L2/L3 depth trio snapshot | mirrorPass.cpp | **stay** | Per-invocation local, never static |
| 2 | `MirrorPass_DepthScopeBegin` | mirrorPass.cpp:963 | Captures pre-span depth | mirrorPass.cpp | **stay** | |
| 3 | `MirrorPass_DepthScopeEnd` + `[MirrorDepth]` receipt | mirrorPass.cpp:989, 1027 | Device-first repair of the depth trio | mirrorPass.cpp | **stay** | If a second consumer appears, extract the span into shadows.cpp |
| 4 | `MirrorPass_SpanExit` call + hook snapshot | mirrorPass.cpp:1045-1053, 1079 | Pairs Begin/End on every exit path | mirrorPass.cpp | **stay** | Mirror-owned; shadow passes re-enter RenderScene (see ragdoll re-entry note) |

## 9. `src/render/postfx.cpp` - shadow receipts / consumers

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `PostFX_ShadowLumaReceipt` + `tonemap_pre`/`tonemap_post` calls | postfx.cpp:604, 3169, 3172 | Readback receipt proving real shadow darkening across tonemap | postfx.cpp | **stay** | PostFX diagnostic, not shadow state |
| 2 | Tonemap shadow terms (`shadowNorm`, toe, contrast) | postfx.cpp:2829, 2908-2925, 3047-3049 | Timecycle-driven shadow lift | postfx.cpp | **stay** | Shading, not the shadow subsystem |
| 3 | SSAO depth alias consumer | postfx.cpp:6245-6249, 7967 | Reads `g_ssaoDepthTex` from depthPrepass | postfx.cpp | **stay** | Dependency edge depthPrepass → postfx |

## 10. `src/core/main.cpp`

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `fixShadows` global (+ `main_exports.h:27`, `debugmenu_ui.cpp:820`) | main.cpp:54 | Legacy master switch | main.cpp | **move** | Two externs must follow it |
| 2 | `fixShadowDecalBias` | main.cpp:58 | Decal z-offset sub-lever (-1 follow, 0/1, 2 dynamic) | main.cpp | **move** | Startup-only |
| 3 | `fixShadowNearPlane` | main.cpp:59 | z-hack near-plane sub-lever | main.cpp | **move** | Startup-only |
| 4 | `parseShadowToggle` lambda + ped/stencil parse | main.cpp:4014-4038 | Bool/num INI parse with clamp | main.cpp (`readIniFile`) | **move** (helper to shadows.cpp) | Keeps `[Config]` clamp warning |
| 5 | fixShadow INI reads | main.cpp:4046-4054 | Reads + clamps the three globals | main.cpp | **stay** (phase 1) | Calls the moved helper; moving all INI I/O is phase 2 |
| 6 | `shadowContractEnable` INI read | main.cpp:4578-4580 | Reads + clamps contract toggle | main.cpp | **stay** | Feeds `shadowMode` compat mapping |
| 7 | `[Shadows]` surface parse | main.cpp:4679-4721 | 9 keys, clamped, legacy-key compat | main.cpp | **stay** | Fields are inert; no render consumer |
| 8 | `[Shadows]` default INI writer | main.cpp:4872-4883 | Fresh-INI defaults | main.cpp | **stay** | One INI home in main |
| 9 | `ADD_IF_MISSING` fixShadow keys | main.cpp:4990-4991 | Migration for old INIs | main.cpp | **stay** | |
| 10 | `ADD_IF_MISSING` `[Shadows]` keys | main.cpp:5002-5014 | Persists effective values | main.cpp | **stay** | Comment documents legacy-key migration |
| 11 | `saveConfigTo` shadow writes | main.cpp:5164-5165, 5271, 5467-5469, 5521 | Round-trip of all shadow keys | main.cpp | **stay** | Config I/O stays in main |
| 12 | `FX::GetFxQuality_ped` | main.cpp:1545 | ped-shadow quality override | main.cpp | **move** | Hooked at 0x5E675E/6D, 0x706BC4/D3 |
| 13 | `FX::GetFxQuality_stencil` | main.cpp:1553 | stencil quality override + probe call | main.cpp (`:1567-1568`) | **move** | Hooked at 0x7113B8, 0x711D95, 0x70F9B8; moving it drags `pipeProbeShadowState` |
| 14 | `InteriorShadows_FrameEnter/Leave` bracket calls + include | main.cpp:10, 2094, 3075 | Frame bracket around RenderScene | main.cpp | **stay** (call sites) | Functions move; calls become aliases |
| 15 | `ShadowContract_InstallHooks` call | main.cpp:3155 | Install entry in `installDeferredHooks` | main.cpp | **stay** (call becomes `Shadows_InstallHooks`) | Ordering with mirrorPass/envmap matters |
| 16 | `g_shadowZOffset`, `UpdateDynamicShadowBias`, `ShadowBegin_hook`, `s_origShadowBegin` | main.cpp:5785, 5791, 5793-5818 | Slope-scaled dynamic decal bias, refreshed per shadow pass | main.cpp | **move** | Uses `GetSunDirection` |
| 17 | 13 × `Patch(0x709B2D…0x7085A7 + 2, &g_shadowZOffset)`, `0x8CD4F0` z-hack, `InterceptCall` 0x53DDD6/0x53E0BE | main.cpp:5965-6001 | PS2 shadow constants install | main.cpp (`InjectDelayedPatches`) | **move** | Startup-only; hardcoded v1.0-US addresses |
| 18 | Quality getter `InjectHook` sites | main.cpp:5927-5933 | 4 ped + 3 stencil hooks | main.cpp | **move** | Must stay in the same install phase |
| 19 | `MENUSETTINGS` macro shadow entries | main.cpp:5644-5645, 5683 | X-macro config binding list | main.cpp | **stay** | Defined but never expanded in main.cpp (dead); debugmenu_ui has the live copy |

## 11. Presets and mode tables

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `PresetConfig` ped/stencil columns | presets.cpp:26 (format), 76-77, 97-98, 121-122; apply :416-417; reset :212-213 | Per-preset shadow quality | presets.cpp | **stay** | `PresetConfig` fields in skygfx.h:303-304 |
| 2 | Mode-default tables | custom_mode.cpp:56-57; xbox_mode.cpp:49-50; ps2_mode.cpp:52-53; pc_patched_mode.cpp:50-51; mobile.cpp:49-50; iv_mode.cpp:51-52 | Per-pipeline defaults | each mode TU | **stay** | All are `-1` except custom (1/1) |

## 12. Debug menu and injected menu

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `MENUSETTINGS` entries `X(pedShadows)`, `X(stencilShadows)` + struct fields + `refreshMenu` | debugmenu_ui.cpp:121-122, 166-183 | Binds rows to config fields | debugmenu_ui.cpp | **stay** | UI only |
| 2 | Legacy `DebugMenuAddVar` rows + `shadStr` | debugmenu_ui.cpp:226, 252-255 | Old menu surface | debugmenu_ui.cpp | **stay** | Duplicate of the ImGui rows below |
| 3 | `s_shadow` StrAssoc | debugmenu_ui.cpp:1036 | Default/PS2/PC labels, base -1 | debugmenu_ui.cpp | **stay** | |
| 4 | Shadows section rows: pedShadows, stencilShadows, fixShadows, shadowContractEnable, shadowStateProbe, interiorShadowBracket | debugmenu_ui.cpp:1836, 1840, 1846, 1854, 1861, 1869 | Help text names every consumer | debugmenu_ui.cpp | **stay** | Must be updated when consumers move |
| 5 | Reset defaults entries | debugmenu_ui.cpp:2847, 2862, 2873 | Reset-to-default table | debugmenu_ui.cpp | **stay** | |
| 6 | Coverage group `CG_SHADOW` + `kShadowKeys` + section list | debugmenu_ui.cpp:3205, 3214, 3224-3229 | Groups shadow keys in coverage view | debugmenu_ui.cpp | **stay** | Key list must follow renames |
| 7 | `RowNeedsRestart` fixShadows | debugmenu_ui.cpp:3618 | Restart pill | debugmenu_ui.cpp | **stay** | Startup-only fact lives in main |
| 8 | `WritePrivateProfileStringA("fixShadows")` | debugmenu_ui.cpp:4834 | Legacy save path | debugmenu_ui.cpp | **stay** | Duplicates saveConfigTo |
| 9 | Section metadata | debugmenu_ui.cpp:4186-4188 | "Shadows" section description | debugmenu_ui.cpp | **stay** | |
| 10 | `OPT_PED_SHADOWS`, `s_shadowNames`, Ped Shadows row | menu_inject.cpp:105, 113, 127 | Native pause-menu injection | menu_inject.cpp | **stay** | Injection disabled in main.cpp (comment at 6016-6018) |

## 13. `src/skygfx.h` - config surface

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `PresetConfig::pedShadows`, `stencilShadows` | skygfx.h:303-304 | Preset columns | skygfx.h | **stay** | |
| 2 | `Config::pedShadows`, `stencilShadows` | skygfx.h:366 | Live toggles (-1/0/1) | skygfx.h | **stay** | Pinned offsets downstream |
| 3 | `Config::depthPrepassEnable` | skygfx.h:436 | Depth prepass toggle | skygfx.h | **stay** | SSAO depth source |
| 4 | `Config::shadowContractEnable` | skygfx.h:852 | Contract toggle | skygfx.h | **stay** | Compat source for `shadowMode` |
| 5 | `Config` `[Shadows]` surface: `shadowMode`, `shadowFilterQuality`, `shadowDarkness`, `shadowBlendMode`, `shadowStencilVolumes`, `shadowDecalPass`, `shadowPed`, `shadowVehicle`, `shadowStatic` | skygfx.h:944-961 | SD-F2 settings, inert by design | skygfx.h | **stay** | APPEND-ONLY because of pinned `offsetof` asserts (skygfx.h:963-965) |

## 14. `src/core/main_exports.h`

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `extern int fixShadows` | main_exports.h:27 | Cross-TU global | main_exports.h | **move** (to shadows.h) | debugmenu_ui.cpp:820 also externs it |
| 2 | `struct FX` + `GetFxQuality_ped/stencil` decls | main_exports.h:80-85 | Class layout used by install code | main_exports.h | **move** (to shadows.h) | `fxQuality` at offset 0x54 is game-layout-pinned |

## 15. Shaders

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `DepthPrepass.hlsl` | shaders/ps/DepthPrepass.hlsl:1-41 | Reconstructs window depth from world pos for the SSAO prepass | shaders | **stay** | `IDR_DEPTHPREPASSPS` (258); no game DS touched |
| 2 | Shadow merge block in `colorSpace.hlsl`: `SHADOW_SOFTNESS`, `CLOUD_SHADOW_STR`, `SUN_SHADOW_STR`, `ComputeCloudShadow`, `ComputeSunShadow`, `ComputeShadowMerge`, use in PS_Occlusion | colorSpace.hlsl:35-38, 234-270, 313 | Shading-time shadow terms | shaders | **stay** | Shading, not shadow-map state |
| 3 | `shadowParams` c5 + `main_occlusion` | unifiedPipe.hlsl:55, 67 | SSAO + shadow merge entry | shaders | **stay** | Register must match postfx upload |
| 4 | Cloud-shadow FBM hash | shaders/include/PBR_Common.hlsl:89 | Cloud shadow noise | shaders | **stay** | Shared with IBL_SkyCloud |
| 5 | Cloud shadow alpha | shaders/ps/IBL_SkyCloud.hlsl:121-125 | Sky cloud shadow factor | shaders | **stay** | |
| 6 | `RAGE_ShadowTerm`, `RAGE_ApplyShadowToMaterial` | shaders/include/gta5/RageLighting.hlsl:424-453 | GTA V-style shadow term | shaders | **stay** | |

There is **no dedicated shadow-map, shadow-volume or shadow-blur shader** in
`shaders/`: the game's stencil-volume draws use the game's own pipelines, and
the shadow decal is a fixed-function composite. `DepthPrepass.hlsl` is the only
shadow-adjacent shader asset.

## 16. Adjacent / not shadow-owned (dependency notes)

| # | Symbol | file:line | What it does | Owns today | Proposed home | Dependency note |
|---|--------|-----------|--------------|------------|---------------|-----------------|
| 1 | `CTimeCycle` shadow fields (`shadowStrength`, `lightShadowStrength`, `poleShadowStrength`) | rw/gta.h:314 | Game timecycle struct | rw/gta.h | **stay** | Tonemap reads `shadowStrength`; do not repurpose |
| 2 | RenderScene re-entry guard | ragdoll_death.cpp:994, 1017 | Prevents multi-step updates from mirror/shadow passes | ragdoll_death.cpp | **stay** | Shadow passes re-enter RenderScene; moving RenderScene calls can interact with this |
| 3 | `#include "Shadows.h"` | PC_PlantsMgr.cpp:60 | Game/RW debug header in a `MASTER`-guarded block | PC_PlantsMgr.cpp | **stay** | Not this project's module; do not confuse with src/render/shadows.h |
| 4 | Vehicle contract-table row + stored-shadow notes | vehiclePipe.cpp:151-152, 1265, 4701 | Documents that shadowContract is not vehicle-owned | vehiclePipe.cpp | **stay** | Stored decals read c19/c22/c23; do not move vehicle uploads |
| 5 | PostFX DS unbind/rebind spans | postfx.cpp:1194-1258, 4591-4714, 6441-6486 (and later passes) | Temporarily unbind the depth-stencil | postfx.cpp | **stay** | A shadow contract span must never nest inside these |

---

## Move order (build-safe)

Each step compiles on its own. Keep the old names as forwarding wrappers until
the final step, then delete them.

| Order | Move | Why first | Build constraint |
|-------|------|-----------|------------------|
| 0 | Freeze other lanes / refresh this map | Line numbers moved 3× during this scan | No code change |
| 1 | `pipeProbeShadowState` → shadows.cpp; declare in shadows.h; update main.cpp:1567 | Leaf: single caller, no state | Keep the `[ShadowState]` tag text identical (log greps) |
| 2 | Receipt tables + formatter (`BLDSH_*` … `bldShadowLog`) → shadows.cpp; keep capture call sites in buildingPipe | Unblocks the sink design already promised at buildingPipe.cpp:3282-3285 | Move `BldShadowSnapshot` + pointer typedef into shadows.h; `g_bldShadowReceiptFn` must remain one definition |
| 3 | `interiorShadows` → shadows.cpp under the alias names; keep `InteriorShadows_*` inline wrappers | No hooks, no state contract | main.cpp:2094/3075 keep linking through the wrappers |
| 4 | `fixShadows`/`fixShadowDecalBias`/`fixShadowNearPlane` globals + `g_shadowZOffset` + `UpdateDynamicShadowBias` + `ShadowBegin_hook` → shadows.cpp; expose `Shadows_InstallLegacyFixes()` | Globals must leave main before the patch block can move | Update main_exports.h:27 and debugmenu extern:820 in the same commit |
| 5 | 13-site patch block + `0x8CD4F0` + `InterceptCall` 0x53DDD6/0x53E0BE → `Shadows_InstallLegacyFixes()` called from `InjectDelayedPatches` | Depends on step 4 | Keep call order inside InjectDelayedPatches (startup-only) |
| 6 | `FX::GetFxQuality_ped/stencil` → shadows.cpp; `FX` decl to shadows.h; `InjectHook` sites (main.cpp:5927-5933) → `Shadows_InstallHooks` | Depends on step 1 (probe) | `fxQuality` offset 0x54 is game-layout-pinned |
| 7 | `shadowContract` whole TU → shadows.cpp; `ShadowContract_*` names become static or wrappers; main install call → `Shadows_InstallHooks` | Largest, depends on steps 1-6 and on statecontract | Keep `statecontract` as the profile owner; do not move `SP_Shadow*` rows |
| 8 | Menu/INI text + coverage/docs cleanup | Only after code moves | No behavior change |

**Do not move early:** `SP_ShadowDecal`/`SP_ShadowVolume` rows and the extended
`SC_Stencil*` columns (shared registry), `Config` fields (pinned offsets),
`QuarterDepth_*` (SSAO, not shadows), `MirrorDepth` (mirror-owned).

---

## Count summary

121 inventory entries across 16 owner groups (entries group one mechanism;
individual functions are named inside the row).

| Owner TU / surface | Entries | → shadows.cpp | Stays |
|---|---:|---:|---:|
| `shadowContract.cpp/.h` | 17 | 17 | 0 |
| `interiorShadows.cpp/.h` | 9 | 9 | 0 |
| `shadows.cpp/.h` (target) | 9 | 0 | 9 |
| `statecontract.cpp/.h` | 9 | 0 | 9 |
| `pipelinecommon.cpp` | 2 | 1 | 1 |
| `buildingPipe.cpp` | 13 | 11 | 2 |
| `depthPrepass.cpp/.h` | 7 | 0 | 7 |
| `mirrorPass.cpp` | 4 | 0 | 4 |
| `postfx.cpp` | 3 | 0 | 3 |
| `main.cpp` | 19 | 8 | 11 |
| `presets.cpp` + 6 mode TUs | 2 | 0 | 2 |
| `debugmenu_ui.cpp` + `menu_inject.cpp` | 10 | 0 | 10 |
| `skygfx.h` | 5 | 0 | 5 |
| `main_exports.h` | 2 | 2 | 0 |
| `shaders/` | 6 | 0 | 6 |
| Adjacent / external | 5 | 0 | 5 |
| **Total** | **121** | **48** | **73** |

By current home, the shadow code is concentrated in: `main.cpp` (19 entries,
plus the only patch sites), `shadowContract.cpp` (17), `buildingPipe.cpp` (13),
`debugmenu_ui/menu_inject` (10), `interiorShadows` + `statecontract` + `shadows`
(9 each).

Receipt inventory (log tags that must survive the move): `[ShadowContract]`,
`[ShadowState]` (`shadow_state`, `bld_shadow_in`, `bld_shadow_out`),
`[ShadowFix]`, `[InteriorShadows]`, `[MirrorDepth]`, `[Receipt] ... shadow luma`,
`[Shadows/<tag>]`, and the `StencilShadowsPass` restore tags.

## The 5 hardest moves

1. **`shadowContract.cpp` (699 lines) → `shadows.cpp`.** Depends on
   `statecontract` (StateTxn + profiles + extended columns), `pipelinecommon`
   (`pipeL3Set`/`pipeDeviceStateSet`), game hooks, `config` and `dbglog`; it also
   has SEH nesting constraints (no `__except` inside a `__finally`, C2702) that
   dictate function boundaries. Moving it means moving the install ordering in
   `installDeferredHooks` and keeping the byte-verified site table intact.
2. **`bld_shadow` receipt split (`buildingPipe.cpp` → `shadows.cpp`).** The
   snapshot type, enum, tables and sink pointer are file-local today; the
   capture stays on the hot render path while the formatting moves, so the
   handshake needs a shadows.h contract and must keep the log text byte-for-byte
   identical (existing artifact greps depend on it).
3. **`fixShadows` patch cluster (`main.cpp` → `shadows.cpp`).** 13 hardcoded
   `fadd` operand patches, the `0x8CD4F0` z-hack, two `InterceptCall`s and the
   dynamic slope bias share `g_shadowZOffset`; all are startup-only inside
   `InjectDelayedPatches`, and `fixShadows` is externed by two TUs.
4. **`FX::GetFxQuality_ped/stencil` (`main.cpp` → `shadows.cpp`).** They are
   methods of a game-layout struct (`fxQuality` at 0x54) declared in
   main_exports.h, hooked at 7 exe sites inside the install function, and the
   stencil getter calls `pipeProbeShadowState` - so it drags the probe move with it.
5. **`interiorShadows` → `shadows.cpp`.** Mechanically simple but semantically
   frame-scoped: it mutates 16 game sun vectors around RenderScene (main.cpp:
   2094/3075), has a new enable switch, and must stay self-healing and
   SEH-safe. The alias table in interiorShadows.h:31-48 is the intended
   contract; dropping the legacy names too early breaks main.cpp links.

Runner-up: `[Shadows]` config surface ownership - 9 inert keys parsed and
written in main while `Config` offsets are pinned; leave in main until the
render lane consumes them.
