# Hook Inventory — every skygfx install site in `src/`

Date: 2026-12-31 · Lane: documentation sweep (source-coverage-map §8.1) · Read-only on code.
Purpose: address → install site (file:line) → handler/operation → purpose → **Doc** flag
(`✓` = meaning-level doc exists, citation in cell; `GAP` = undocumented as a hook site).

## §0 Method & count reconciliation

- **Literal scan** (this file): every active, non-comment line in `src/` calling
  `InjectHook` / `InterceptCall` / `Nop` / `Patch` (incl. `Patch<T>(`) that contains a hex
  address; `src/rw/MemoryMgr.h` definitions and commented-out calls excluded.
  → **149 call lines → 135 unique install addresses** (first operand = install site;
  jump-target operands such as `0x553AE5` are not counted as sites).
- **Table/constant-driven sites** (§H): installs where the address lives in an array or
  `k*` constant (`site` variables) and the literal scan cannot see them → **+56**.
- **Other install mechanisms** (§I, outside the source-coverage-map grep): trampolines,
  `injector::MakeCALL`, WndProc imm32, pointer-slot hooks → **+23**.
- **Total unique addresses enumerated here: ≈214.**
- `source-coverage-map.md` §2 headline says *138 calls → 107 unique* and *22 documented / 85
  undocumented*. That count was produced by a looser grep + dedupe (it does not enumerate
  table-driven sites, and merges some rows). Treat its 107/85 as approximate; **this file is
  the enumeration of record.** Documented set below matches its §2 "Documented" table.
- Line numbers are as of this scan. Other lanes edit concurrently — re-grep before relying
  on a line number.

**Risk note (carried from §2):** the PostFX-frame cluster and the shadow stencil cluster have
no hook-table documentation outside this file and in-code comments. SilentPatch conflict
sites are called out in §J.

---

## §A Documented hooks (22 rows — the pre-existing documented set)

| Addr | Install site | Handler | Purpose | Doc |
|---|---|---|---|---|
| 0x53C15E | buildingPipe.cpp:5862 | CustomBuildingPipeline__Update | intercept building-pipe per-frame update | SrcRef:81 |
| 0x5D7100 | buildingPipe.cpp:5863 | CCustomBuildingDNPipeline__CreateCustomObjPipe_PS2 | redirect building obj-pipe creation to our PS2 pipe | SrcRef:82, AGENTS §Hooks |
| 0x5D7D90 | buildingPipe.cpp:5864 | CCustomBuildingPipeline__CreateCustomObjPipe_PS2 | second building pipe-creation redirect | SrcRef:83 |
| 0x5D7F40 | buildingPipe.cpp:5868, normalmap.cpp:267 | IsCBPCPipelineAttached | predicate swap: report our building pipe as attached | SrcRef:84 |
| 0x5D7200 | buildingPipe.cpp:5865 | Patch `0xC3` (ret) | disable building-pipe interpolation | SrcRef:85 |
| 0x5DA610 | normalmap.cpp:189 (jump retargeted from main.cpp:677 via 0x4C88F0) | CustomPipeAtomicSetup_hook | atomic setup → normal-map/PBR material path | SrcRef:91,123 |
| 0x5DAE61 | main_hooks.cpp:527 | saveIntensity | save light intensity before our material cb | SrcRef:92 |
| 0x5DAEC8 | main_hooks.cpp:529 | Patch → setTextureAndColor | replace material callback pointer at 0x5DAEC7 | SrcRef:93 |
| 0x5D9EEB / 0x5D9EFB | main.cpp:673-674 | D3D9RenderDefault_DUAL / D3D9RenderBlack_DUAL | dual-pass render callbacks | SrcRef:94-95 |
| 0x4C88F0 | main.cpp:677 | jump → 0x5DA610 | give upgrade/weapon vehicle parts the car pipe | SrcRef:96 |
| 0x704D1E | main.cpp:726 | CPostEffects::ColourFilter_switch | colour-filter dispatch → our filter chain | SrcRef:102, AGENTS |
| 0x704D5D / 0x704FB3 | main.cpp:727-728 | CPostEffects::Radiosity | radiosity call sites (2) | SrcRef:103-104 |
| 0x704D48 | main.cpp:729 | DarknessFilter_fix | darkness filter fix | SrcRef:105 |
| 0x704F4B / 0x704F59 | main.cpp:732-733 | InfraredVision_PS2 / Grain_PS2 | infrared vision + grain | SrcRef:106-107 |
| 0x5BCF14 | main.cpp:646 | afterStreamIni_LoadTime | post-stream-INI load timing receipt | SrcRef:113 |
| 0x7491C0 | main.cpp:651, chars_render.cpp:1298,1315 | myDefaultCallback / chars_pedHookCb (chain, + restore) | default atomic render cb → ped span contract | SrcRef:114 |
| 0x5BF8EA | main.cpp:659 | CPlantMgr_Initialise | grass/plant manager init hook | SrcRef:115 |
| 0x756DFE | main.cpp:660 | rxD3D9DefaultRenderCallback_Hook | default render callback → pipe dispatch | SrcRef:116 |
| 0x5DADB7 | main_hooks.cpp:525 | fixSeed | fixed plant placement seed (byte-verified) | SrcRef:117 |
| 0x53EBE9 | main.cpp:742 | CPostEffects::DrawFinalEffects | final-effects pass entry | AGENTS §Hooks |
| 0x5D9FE9 | vehiclePipe.cpp:5378 | setVehiclePipeCB | vehicle pipe callback install | AGENTS §Hooks |

---

## §B PostFX / frame cluster (render-critical, fuller treatment)

All were `GAP` before this file. Purposes derived from the call-site comments in
`main.cpp:683-750` and the hook bodies.

| Addr | Install site | Handler | Purpose | Doc |
|---|---|---|---|---|
| **0x53EAD3** | main.cpp:703 | RenderEffects_hook | **Call to `RenderEffects` (0x53E170)** — the effects phase: `CCoronas::Render`, particle FX, glass, weapon FX. Runs the three-layer alpha/Im2D resync (`effectsForceAlphaBlock`) around the phase and **closes the corona producer window** (`CoronaWindow_Close`) at exit so a latched window can never suppress the next frame's sweep. Always installed (frame-boundary owner) even when `coronaBlendShield=0`. | GAP → this file |
| **0x53E227** | main.cpp:711 | CPostEffects__Render_hook | **Tail jmp `RenderEffects → CPostEffects::Render` (0x7046E0)** — stale-Im2D sweep + alpha repair on postfx exit; pairs with 0x53EAD3 as the frame's effects enter/exit bracket. | GAP → this file |
| **0x53EABF** | main.cpp:644 (LoadTime receipt), main_hooks.cpp:185 (frame hook) | RenderScene_LoadTime / RenderScene_hook | **Call inside `CMain::Render` to `RenderScene`** — double-wrapped: main_hooks installs the frame-hygiene hook first, main.cpp then wraps *its* current target with a pass-through timer. Two owners must not be merged: `InterceptCall` extracts the current target. | GAP → this file |
| 0x7FB824 | postfx.cpp:320 | Im2dSetPixelShader_hook | capture/force Im2D pixel shader during postfx (stale-state repair) | GAP → this file |
| 0x7FB885 | postfx.cpp:321 | Im2DColorModulationHook | Im2D colour-modulation latch | GAP → this file |
| 0x7FB8A6 | postfx.cpp:322 | Im2DAlphaModulationHook | Im2D alpha-modulation latch | GAP → this file |
| 0x53E175 | main.cpp:681 | CSkidmarks__Render | skidmark render intercept (ordering vs effects alpha block) | GAP → this file |
| 0x5BD779 | main_hooks.cpp:445 | CPostEffects::Initialise | init-time wrapper (`Initialise_skygfx`); skipped when Underground-Core provides `EVENT_INITPOSTEFFECTS` | GAP → this file |
| 0x748CFB | main.cpp:643 (LoadTime receipt), main_hooks.cpp:451 | InitialiseGame_LoadTime / InitialiseGame_hook | game-init boundary: deferred hooks + config; **skipped when MoonLoader is present** (MoonLoader drives it) | GAP → this file |
| 0x53DCAC / 0x53DFD8 | main.cpp:705-706 | CCoronas__RenderReflections_hook | both call sites of `CCoronas::RenderReflections` (0x6FB630) — corona reflection state repair; gated on `coronaBlendShield` | GAP → this file |
| 0x53E12B | main.cpp:707 | CCoronas__RenderSunReflection_hook | `CCoronas::RenderSunReflection` (0x6FBAA0); gated on `coronaBlendShield` | GAP → this file |
| 0x700B6B | main.cpp:748 | CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect | point-light glow sprite wrapper (PARITY-5 `pointLightSpriteFix`); coronaShield extends it — target mismatch ⇒ extension skipped | GAP → this file |
| 0x704EDA / 0x704EE8 | main.cpp:735-736 | NightVision_PS2 / Grain_PS2 | night vision + grain | GAP → this file |
| 0x705078 / 0x705091 | main.cpp:738,740 | Grain_PS2 | rain grain + unused grain call | GAP → this file |

---

## §C Shadow cluster (render-critical, fuller treatment)

| Addr | Install site | Handler | Purpose | Doc |
|---|---|---|---|---|
| 0x53DDD6 | shadows.cpp:1360 | ShadowBeginA_hook | call to `CShadows` begin (0x707F40) from the **mirror pass** — refresh dynamic shadow bias/`0x8CD4F0` near-mult before the pass; per-site continuation (shared orig ptr would be clobbered by the 2nd install) | GAP → this file |
| 0x53E0BE | shadows.cpp:1361 | ShadowBeginB_hook | same from the **main pass** | GAP → this file |
| **0x7113B0** (`kStencilPassAddr`) | shadowContract.cpp:1593 (contract mode), :3100 (legacy-sync mode) | StencilPass_hook / ShadowLegacySync_hook | **Entry of the shadow stencil-volume pass** (`jmp 0x7113B0` reached from 0x53E159). Contract mode wraps the entry with the StateTxn span; legacy mode (`shadowContractEnable=0`) trampolines the entry for state reconciliation. One address, two mutually exclusive owners — install order decides. | GAP → this file |
| **0x71167F** (`kCompositeCallAddr`) | shadowContract.cpp:1613, :2117 (DrawRectProbe) | DrawRect_hook / DrawRectProbe_hook | `E8` call to `CSprite2d::DrawRect` (0x727B60) inside the stencil pass — the **mask composite**; contract repairs/verifies the composite's inherited state (alpha latch, z-state). Probe variant only reads. | GAP → this file |
| **0x708300** (`kStaticPassAddr`) | shadowContract.cpp:3300 | ShadowStaticEntry_hook | entry of `CShadows::RenderStaticShadows` — decal-static pass span / legacy sync | GAP → this file |
| **0x70A960** (`kStoredPassAddr`) | shadowContract.cpp:3526 (site table) | ShadowStored_hook | entry of `CShadows::RenderStoredShadows` — decal-stored pass | GAP → this file |
| 0x53E0C3 / 0x53DDE4 | shadowContract.cpp:3480-3481 (site table) | ShadowStatic_hook (diagnostic) | call sites into 0x708300 (A/B); **diagnostic-only** (not patched — callee entry hook covers them) | GAP → this file |
| 0x53E0C8 / 0x53DDF2 | shadowContract.cpp:3482-3483 (site table) | ShadowStored_hook (intercept) | call sites into 0x70A960 (A/B); intercepted | GAP → this file |
| 13× decal z-offset sites: 0x709B2D, 0x709B8C, 0x709BC5, 0x709BF4, 0x709C91, 0x709E9C, 0x709EBA, 0x709ED5, 0x70B21F, 0x70B371, 0x70B4CF, 0x70B633, 0x7085A7 | shadows.cpp:1327-1342 (`kShadowDecalSites`) | Patch disp32 → `g_shadowZOffset` | redirect `fadd dword ptr [0x859934]` operand per decal (legacy shadow z-fix, byte-verified per site) | GAP → this file |
| 0x8CD4F0 (data, not code) | shadows.cpp:1364-1376 | direct float write | z-hack near-plane multiplier 2.0 → 256.0 for the decal near-clip block (0x53E02B-0x53E0AD) | GAP → this file |

---

## §D Water / clouds / scene hygiene

| Addr | Install site | Handler | Purpose | Doc |
|---|---|---|---|---|
| 0x6E8790 / 0x6E8EF1 / 0x6E91E4 / 0x6E9963 | main_hooks.cpp:646-649 | CWaterLevel__RenderAndEmptyRenderBuffer_hook | all 4 call sites → custom water rendering; skipped under `legacyFaithful` (vanilla 0x6E7680) | GAP → this file |
| 0x53DCA2 / 0x53DFA0 | main_hooks.cpp:581-582 | CClouds__Render_hygiene | both `CClouds::Render` call sites — render-state hygiene (inherited-state repair); `cloudRenderFix=0` ⇒ pass-through | GAP → this file |
| 0x53E121 | main_hooks.cpp:588 | CClouds__RenderBottomFromHeight_hygiene | 28-quad Im3D cloud layer: restore canonical stage-0 combine before draw (flat pale-blue rects fix) | GAP → this file |
| 0x714145 → 0x71422A | main_hooks.cpp:575 | jump patch (disableClouds) | skip cloud rendering entirely (lever) | GAP → this file |
| 0x713C4C | main_hooks.cpp:662 | renderMoonMask | moon-mask alpha lever (gated on `moonMaskAlpha`, must install after INI read) | GAP → this file |
| 0x6ABCFD | main_hooks.cpp:592 | doglare | `CVehicle::DoSunGlare` call-site fix (`iCanHasSunGlare`) | GAP → this file |
| 0x6E716B / 0x6E7176 | main.cpp:811-812 | Nop ×2 | disable high-detail water colour multiplier | GAP → this file |
| 0x553C78 / 0x553C7D / 0x553C9A / 0x553CD1 / 0x553CEC | main.cpp:816-820 | Nop + Patch(zoffset=0) | camera planes in `CRenderer::RenderEverythingBarRoads` (vanilla z-offset removed) | GAP → this file |

---

## §E Pipes / env / skin / texdb

| Addr | Install site | Handler | Purpose | Doc |
|---|---|---|---|---|
| 0x5D5B10 | vehiclePipe.cpp:5380 | CCustomCarEnvMapPipeline__PreRenderUpdate | env-map pre-render update intercept | GAP → this file |
| 0x5D5B80 | vehiclePipe.cpp:5385, normalmap.cpp:325 | CCarFXRenderer__IsCCPCPipelineAttached / IsCCPCPipelineAttached_hook | predicate swap: car FX pipe attached? (dual install, both owners) | GAP → this file |
| 0x7323C0 | vehiclePipe.cpp:5381 | CVisibilityPlugins__RenderWheelAtomicCB | wheel atomic render cb (wheels DFF/LOD path) | GAP → this file |
| 0x80483C | vehiclePipe.cpp:5393 | RwTextureRead_HACK | texture-read hack (env/normal map read path) | GAP → this file |
| 0x4C8907 | vehiclePipe.cpp:5386 | Nop ×5 | don't auto-assign env coefficient on vehicles | GAP → this file |
| 0x4C982F | vehiclePipe.cpp:5389 | Nop ×5 | don't update env coefficient for lighting | GAP → this file |
| 0x536BCE | envmap.cpp:1604 | CEntity::GetIsOnScreen | `CEntity::IsVisible` — env-map visibility family | GAP → this file |
| 0x5540AD / 0x554174 | envmap.cpp:1605-1606 | CEntity::GetIsOnScreen | `CRenderer::SetupMapEntityVisibility` (2 sites) | GAP → this file |
| 0x5543C2 / 0x554504 | envmap.cpp:1607-1608 | CEntity::GetIsOnScreen | `CRenderer::SetupEntityVisibility` (2 sites) | GAP → this file |
| 0x55495E | envmap.cpp:1609 | CEntity::GetIsOnScreen | `CRenderer::ScanSectorList` | GAP → this file |
| 0x409870 | envmap.cpp:1610 | CEntity::GetIsOnScreen_Streaming | `CStreaming::DeleteLeastUsedEntityRwObject` — keep reflection-worthy entities | GAP → this file |
| 0x53E9F9 | envmap.cpp:1613 | RenderSphereReflections | after `CRenderer::ConstructRenderList` — sphere reflection pass | GAP → this file |
| 0x53D903 | main.cpp:775 (LoadTime), normalmap.cpp:645 (attach) | myPluginAttach_LoadTime / normalmap_pluginAttachHook | `PipelinePluginAttach` call — timing receipt + normal-map plugin attach (two chained owners) | GAP → this file |
| 0x534E90 | main_hooks.cpp:654 | TreeWind_ModifyMatrixForTreeInWind | tree wind matrix (lever `treeWind`) | GAP → this file |
| 0x731CCB / 0x7319EB | texdb.cpp:201-202 | addTxdSlot_hook / setCurrentTxd_hook | TXD slot lifecycle → texdb overrides | GAP → this file |
| 0x731FD5 | texdb_lookup.cpp:485 | Patch → TexDbFindCB | current-Txd find callback → texdb lookup | GAP → this file |
| 0x5D9EEB/EFB see §A; skin pointer-slot hook see §I | | | | |

---

## §F Sprites / corona / transparency / mirror

| Addr | Install site | Handler | Purpose | Doc |
|---|---|---|---|---|
| 0x6FAEC0 (`coronaEntry`) | coronaShield.cpp:1381 | CCoronas__Render_blendprobe_hook | entry of `CCoronas::Render` — blend probe/state shield (byte-verified prologue) | GAP → this file |
| 0x53E21D / 0x53DE6B | coronaShield.cpp:1394,1408 (`s_pointLightSites`) | CPointLights__Render intercept | the 2 `CPointLights::Render` call sites — point-light colour/state shield | GAP → this file |
| 0x700817 | coronaShield.cpp:1443-1454 | cone intercept (`RenderBufferedOneXLUSprite_Rotate_Aspect`) | fog-cone draw site — per-site policy (by-value args, capped) | GAP → this file |
| 0x6FB621 / 0x700BCD | coronaShield.cpp:1488-1514 (`s_flushTailSites`, `hooks[]`) | coronaFlushTailHook_Corona / _PointLights | tail-jmp sites into shared flush `0x70CF20` — per-producer flush attribution; `PATCH_NOTHING` (rel32 only), skipped if foreign op (E9 target mismatch / RET) | GAP → this file |
| 0x70CF62 / 0x70CF9B | spriteFlushShield.cpp:1954-1976 | SpriteFlushIndexedDraw_hook | the 2 draw call sites inside `0x70CF20` → `0x734EA0` — sprite flush shield (both must verify) | GAP → this file |
| 0x701FE9 | spriteFlushShield.cpp:1987-1999 | PostFxFlush_701FE9_hook | postfx TempBuffer draw site → `0x734EA0` — screen-space flush accounting | GAP → this file |
| 0x553213 | transparency.cpp:388,427 | Transparency_RenderEntityList_hook | tail-jmp site (rebased via `DynBaseAddress`) — entity-list transparency park/restore window (lever `transparencyEnable`) | GAP → this file |
| 0x53EABA | mirrorPass.cpp:802-817 | MirrorPass_RenderMirrorBuffer | call to `CMirrors::RenderMirrorBuffer` inside `CMain::Render` — mirror composite install + FFP force | GAP → this file |
| 0x53C0DA | main_scene.cpp:471,486 | CTimeCycleUpdate_InteriorSunHook | call after `CTimeCycle::Update` returns — interior sun hook (`[IntSun]`) | GAP → this file |

---

## §G ps2rand / ps2srand / normalize cluster

Deterministic PS2-style RNG replacement + operand patches (skygfx classic parity).

| Addr | Install site | Op | Purpose | Doc |
|---|---|---|---|---|
| 0x42453B / 0x42454D | main.cpp:770-771 | InjectHook → ps2rand | PS2 RNG | GAP → this file |
| 0x44E82E / 0x44ECEE | main.cpp:757-768 (`ps2randSites[]`) | InjectHook → ps2rand | **SilentPatch-shared sites** — retarget only while the call still points into `gta_sa.exe`; foreign owner ⇒ skip + one-shot receipt | GAP → this file |
| 0x5A3C7D / 0x5A3DFB | main.cpp:778-779 | InjectHook → ps2srand | procobj placement seed | GAP → this file |
| 0x5A3C75/CB9/CDB/CF2, 0x5A3476/34AB/34E0/3515 | main.cpp:780-790 | InjectHook → ps2rand | procobj placement RNG (8 sites) | GAP → this file |
| 0x5A3CC8/CEA/D05, 0x5A348D/34C2/34FB/352F | main.cpp:784-794 | Patch → ps2randnormalize | normalize operand patches (7 sites) | GAP → this file |

## §G2 Visibility / misc byte patches (main.cpp)

| Addr | Install site | Op | Purpose | Doc |
|---|---|---|---|---|
| 0x553AD1 → 0x553AE5 | main.cpp:680 | jump | skip code that sets alpha-ref to 140 (not on PS2) | GAP → this file |
| 0x73290A | main.cpp:798 | Patch<float*>(+2) | multipass distance ×1000 | GAP → this file |
| 0x733313 / 0x733403 / 0x73405A / 0x73431A / 0x73444A | main.cpp:801-805 | Nop ×5 | remove dot-product check in visibility renderCBs | GAP → this file |
| 0x5DDB3D | main.cpp:808 | Patch<float>(+1, 78.0) | grass close/far distance → PS2 value | GAP → this file |
| 0x726516 / 0x726534 / 0x726552 / 0x726570 | main.cpp:823-826 | Patch<float>(+6, 216.1f) | mirror distance fix (4 sites) | GAP → this file |
| 0x6FB17C | main_config.cpp:172,177-179 | Nop ×3 / Patch `FF 51 20` | `coronaZtest`: 0 = disable forced z-test (PS2), 1 = enable (PC), -1 = untouched; never written under `legacyFaithful` | GAP → this file |
| 0x5BBF6F / 0x5BBF83 | main_hooks.cpp:497,501 | Nop ×2 (byte-verified) | NOP the `fadd st(0),st(0)` pair — timecycle postfx alpha ×1/×2 toggle (restores vanilla bytes in menu cmd, currently commented out in debugmenu_ui.cpp:333-345) | GAP → this file |
| 0x5901BD | main_hooks.cpp:620 | Patch(+1 → `loadsc0`) | `privateHooks`: retarget `push 0x866CD8` loadscreen operand (byte-verified) | GAP → this file |
| 0x748AA8 → 0x748AE7 | main_hooks.cpp:624 | Nop ×63 bytes | `privateHooks`: NOP the vanilla private-hook block (byte-verified; foreign bytes ⇒ skip) | GAP → this file |
| 0x742E33 → 0x742EC1, 0x742FE0 → 0x743085 | main_hooks.cpp:595-596 | jump ×2 | `transparentLockon>0`: lock-on targeting transparency jumps | GAP → this file |
| 0x74721C → 0x7472F3 | main_hooks.cpp:590 | jump | `disableGamma`: skip gamma path | GAP → this file |
| 0x5D88D1/DB/E5, 0x5D88F9/903/90D | main_hooks.cpp:557-571 (`kMuteQuarterSites`/`kMuteThreeQuarterSites`) | Patch<uint>(+6, 0) | `fixPcCarLight`: zero the 0.25/0.75 light-mute immediates (byte-verified, 6 sites) | GAP → this file |

## §G3 FX quality overrides

| Addr | Install site | Handler | Purpose | Doc |
|---|---|---|---|---|
| 0x5E675E / 0x5E676D / 0x706BC4 / 0x706BD3 | main_hooks.cpp:544-547 | FX::GetFxQuality_ped | force ped FX quality (4 call sites) | GAP → this file |
| 0x7113B8 / 0x711D95 / 0x70F9B8 | main_hooks.cpp:548-550 | FX::GetFxQuality_stencil | force stencil FX quality (3 sites; 0x7113B8 sits adjacent to the stencil pass entry) | GAP → this file |

---

## §H Guards / diagnostics

| Addr | Install site | Handler | Purpose | Doc |
|---|---|---|---|---|
| 0x7480D6 | main_guards.cpp:112 | MediaControl_GetStateNullGuard | WM_ACTIVATEAPP media-control NULL guard (G1) | GAP → this file |
| 0x746924 | main_guards.cpp:183 | AlreadyRunning_FocusWindowNullGuard | already-running focus window NULL guard | GAP → this file |
| 0x746960 | main_guards.cpp:274 | WindowStruct_746960_NullGuard | window-struct NULL guard | GAP → this file |
| 0x748E87 | main_guards.cpp:330 | WindowDestroy_748E87_NullGuard | window-destroy NULL guard | GAP → this file |
| 0x7FAD30 / 0x7FAD90 | main.cpp:661-662 | FrustumTestSphere_Guard / FrustumTestBox_Guard | frustum test NULL/NaN guards | GAP → this file |
| 0x7618B0 | main.cpp:663 | PSSetCameraConstantD_Guard | pixel-shader camera constant guard | GAP → this file |
| 0x7646E0 | main.cpp:620 | _rwD3D9VSGetComposedTransformMatrix | fix VS composed-transform multiply order | GAP → this file |

---

## §I Other install mechanisms (outside the source-coverage-map grep)

Not counted in its 107/138. Listed for completeness — they are still live hook sites.

| Addr(s) | Install site | Mechanism / purpose |
|---|---|---|
| 0x585700, 0x586B00 | radar_hooks.cpp:37,41 (install :48+) | custom RWX trampolines: `CRadar::DrawRadarMask` / `DrawMap` — GTA V-style square radar + interior map (`ui_preset=V`) |
| 0x57BA58 | menu_native.cpp:4784-4791 | manual rel32 `Patch` → `DrawStandardMenus_Hook` (native menu draw) |
| 0x576FE0 / 0x573680 | menu_native.cpp:4800,4808 (`kProcessMenuOptionsSite`/`kSwitchToNewScreenSite`) | `InjectHook` (PATCH_JUMP) → native menu option/screen routing |
| 0x735D90 / 0x735D30 / 0x735C70 | main_lights.cpp:1015,1031,1047 (`kVaSetLightColours`/`kVaSetAmbientColours`/`kVaDeActivateDirectional`) | cutscene light hooks (set/restore light+ambient colours) |
| 0x7486C1 | debugmenu_ui.cpp:535 (`UI_InstallWndProcGuardEarly`) | imm32 operand of `WNDCLASS.lpfnWndProc` — early WndProc guard (runs before device exists) |
| 9× clump sites: 0x53439C, 0x5E7919, 0x67F8FA, 0x6FF9F6, 0x721520, 0x7215A1, 0x723336, 0x733087, 0x733119 | chars_render.cpp:1151-1223 (`s_clumpRenderSites`) | `InterceptCall(site)` → `chars_clumpRenderSpan` — ped span contract around `RpClumpRender` (0x749B20); 8/9 expected, skipped sites logged |
| 19× `injector::MakeCALL` sites: 0x726AD0, 0x4AAE2D/4B/69, 0x4A10C9/1139/11A9, 0x7294A6, 0x6DD6C5/DD589/6C3ABE/6C3939/6AA86F/68ADE2/5E7649/49FEEE/49EC92, 0x61CD73, 0x6A9BE2 | neoWaterdrops.cpp:252-395 | Neo water-drop FX particle/audio event retargets (`hookWaterDrops`, gated `iCanHasNeoDrops`) |
| 0x7C8568 (call site, verified) + `RxPipelineNode::privateData` slot | skinNodeHook.cpp:47-61, :305+ | pointer-slot hook (no exe patch): overwrite skin node `meshRender` fn ptr with `SkinNode_MeshRenderWrapper`; re-acquired after pipeline re-init |
| 0x558EA0 | race_gate.cpp:47,167 (`kMissionPassedSite`) | byte-verified probe of the Mission Passed site (race gate; fail-closed, no patch unless verified) |
| 0x74872D (IsAlreadyRunning) | **NOT hooked** — main.cpp:627 | skygfx applies delayed patches directly from DllMain to avoid the SilentPatch conflict (see §J) |

---

## §J Conflict / risk notes

| Site | Conflict | Mitigation in code |
|---|---|---|
| 0x44E82E, 0x44ECEE | **SilentPatch** also hooks these ps2rand sites | retarget only if `CallSiteOwnedByGameExe`; else keep foreign target + one-shot `[hooksite]` receipt (main.cpp:752-768) |
| 0x74872D | SilentPatch hooks `IsAlreadyRunning` | skygfx never hooks it — calls `InjectDelayedPatches()` directly from DllMain (main.cpp:627-632) |
| 0x7491C0 | dual owners: `myDefaultCallback` (main.cpp) vs `chars_pedHookCb` (chars_render) vs restore path | ordered install + live-byte re-validation; `legacyFaithful` leaves vanilla |
| 0x53EABF | dual owners: `RenderScene_hook` (main_hooks) then `RenderScene_LoadTime` (main.cpp) | intentional chain — second `InterceptCall` wraps the first's current target |
| 0x5DA610 | `normalmap_init` replaces wholesale (PATCH_JUMP); 3 mid-body patches must land first | SI8 #5 coordination block, main_hooks.cpp:509-530 |
| 0x7113B0 | contract mode vs legacy-sync mode | mutually exclusive (`shadowContractEnable`), install order decides owner |
| Foreign-byte sites generally | any site may be pre-patched by another ASI | `VerifySiteBytes` / opcode+target checks skip and receipt on mismatch (guards, corona, flush, shadow, privateHooks, radar) |

---

Footer: `Fix type: documentation sweep (source-coverage §8.1) | Files: docs/reports/hook-inventory.md`
