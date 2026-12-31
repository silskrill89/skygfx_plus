# Leak / backend hardening audit — core hook/render lifecycle

Lane: leak-hardening wave. Write scope: `src/core/main_scene.cpp`,
`src/core/main_hooks.cpp`, `src/core/main_misc.cpp`, `src/core/main_lights.cpp`,
`src/core/main_grass.cpp` + this report.
Window: 2026-12-24T07:37:15Z – 2026-12-24T07:40:23Z (quiet-window rule).

No game addresses, hook targets, or hook-install byte-verification tables were
changed. Hook-site verification (`VerifySiteBytes` / `HookVerifySite`), receipts,
log caps/throttles, `legacyFaithful` branches and existing guards were preserved.

## Audit matrix

| Area | Verdict |
|------|---------|
| Hook/trampoline buffers (`main_hooks.cpp`) | No heap/trampoline allocations in scope; naked guards kept. Null-guards added for device/Scene derefs in naked hooks; `SafeReadableSpan` readable-protection check tightened. |
| SEH allocations / handlers | `InitialiseGame_hook`, `renderMoonMaskBody`, `CClouds__Render_hygiene` frame-SEH are POD-only; added SEH fences to skidmark/tag/grass/no-fix-cloud paths so forced state restore always runs on fault. One `GetExceptionInformation` static pattern reviewed (left, see below). |
| Plugin/module handles | `ModuleList().Get()` cached module handles are process-lifetime (existing). `OpenThread` handle in FBWP arming was leaked on SEH fault — fixed. VEH registration is debug-only process-lifetime. |
| Callback restore | Original callbacks now null-guarded (`SetLightsWithTimeOfDayColour`, `CSprite` wrapper, `RenderEffects`, corona reflection/sun, `CSkidmarks`, `grassRenderCallback`); restore paths run on fault. |
| Frame state / hook balance | `spriteProducerWindowClouds` closed on fault in both cloud paths; interior-sun bracket pairing unchanged; dual-pass grass/cull/shader restore guaranteed. |
| COM / RT / surface refs | `GetTexture` AddRef/Release paths in `spriteQuadStage0Device` / `CClouds` verified balanced (incl. fault path). Grass pixel shader re-creation leak on re-init fixed. |
| SEH cleanup on fault | Skidmark alpha block, tag alpharef, grass dual-pass ZWRITE/ALPHA, cloud producer window, FBWP thread handle — all restored/closed on fault. |
| Null / finite guards | Device, Scene, config, pipeline and original-callback null guards added; existing finite/clamp guards in point-light sprite path verified (untouched). |
| `main_grass` shader/RS restore | SEH fence + unconditional cull/PS restore; alpha state captured/sanitized before any write; shader reuse guard. |
| Skidmark / roadsign hook state | Skidmark alpha force/restore SEH-fenced; roadsign texture/atomic guards already present and left intact. |

## Fixes applied

| # | File | Finding | Fix |
|---|------|---------|-----|
| 1 | `main_hooks.cpp` | `rxD3D9DefaultRenderCallback_Hook` dereferenced `[0C97C28h]` (RwD3D9Device) and its vtable pointer without null checks before the vtable call. | Added `test eax/eax` + vtable null guard jumping to the existing return stub; push order and cache-store semantics unchanged. |
| 2 | `main_hooks.cpp` | `rxD3D9DefaultRenderCallback_VertexShaderHook` same unguarded device/vtable deref. | Same null guards; register/call contract preserved. |
| 3 | `main_hooks.cpp` | `PSSetCameraConstantD_Guard` dereferenced `[0C97B24h]` (Scene) without null check in the camera path. | Added Scene null check routing to the existing null-camera tail (zero two slots, resume 0x761917). |
| 4 | `main_hooks.cpp` | `SafeReadableSpan` accepted `PAGE_EXECUTE`-only pages as "readable", so a raw read could fault. | Added explicit readable-protection test (READONLY/READWRITE/WRITECOPY/EXECUTE_READ/EXECUTE_READWRITE/EXECUTE_WRITECOPY). |
| 5 | `main_misc.cpp` | `CTagManager__RenderTag` fallback forced `ALPHATESTFUNCTIONREF=64` over the original call; a fault in the original skipped the restore. | Added POD-only SEH fence around `RenderTagForPC`; restore always runs; throttled fault receipt. |
| 6 | `main_lights.cpp` | `SetLightsWithTimeOfDayColour` called `SetLightsWithTimeOfDayColour_orig` and read `config->pipeline` unguarded. | Null-guard original (log once) and config before the mobile ambient multiply. |
| 7 | `main_lights.cpp` | `SunGlare_Receipt` read `config->doglare` unguarded. | `config ? doglare : -1`. |
| 8 | `main_lights.cpp` | `doglare` naked hook dereferenced `[config]` without null check. | `test ecx,ecx; je drawglare` (vanilla draw path if config absent). |
| 9 | `main_lights.cpp` | Point-light sprite wrapper called `_orig` unconditionally. | Null-guard with one-shot log. |
| 10 | `main_grass.cpp` | `grassRenderCallback` read `config` unguarded, dereferenced `*(DWORD*)0xC97B24` without null check, could pass a NULL pipeline to `RxPipelineExecute`, and a fault in dual-pass execution left ZWRITE/ALPHAFUNC forced plus cull/PS unrestored. | Config null guards; Scene null guard before pipeline fallback; NULL-pipeline skip with one-shot log; POD-only SEH fence around execution restoring dual-pass ZWRITE/alpha states on fault; alpha state captured+sanitized before any write; cull mode and default PS restored unconditionally after the fence; `ret` only set on success. |
| 11 | `main_grass.cpp` | `setTextureAndColor` read `config->grassAddAmbient` unguarded. | Config null guard. |
| 12 | `main_grass.cpp` | `CPlantMgr_Initialise` re-created the grass pixel shader on every call, leaking the previous `IDirect3DPixelShader9`, and its `!plantTab0 || !plantTab1` check was dead (fixed addresses). | Same-device re-entry guard reuses the live shader (device-pointer change recreates; old object belongs to previous device); plant table pointer check now uses `SafeReadableSpan` over both 4-entry tables. |
| 13 | `main_scene.cpp` | `fbWp_ArmOnce` opened a thread handle inside `__try` and closed it inside the same block; a fault after `OpenThread` leaked the HANDLE. | Handle declared outside `__try` and closed after the fence (both normal and fault paths). |
| 14 | `main_scene.cpp` | `CClouds__Render_hygiene` no-fix path opened/closed the cloud producer window around the original without an SEH fence; a fault could leave the window latched until RenderEffects exit. | Added POD-only SEH fence with throttled `clouds_fault` receipt; window always closed. |
| 15 | `main_scene.cpp` | `CClouds__Render_hygiene` saved rw `ALPHATESTFUNCTION` / `ALPHATESTFUNCTIONREF` / `FOGENABLE` without sanitizing before restore (failed-Get/stale rw-NA could reach the device). | Sanitize alpha func range, clamp ref 0..255, normalize fog to TRUE/FALSE before restore. |
| 16 | `main_scene.cpp` | `CSkidmarks__Render` forced the alpha block around the original; a fault skipped the restore (leaking ALWAYS/BLEND state to the next consumer), and `_orig` was called unguarded. | Null-guard + POD-only SEH fence around the original with throttled `skid_fault` receipt; restore/pin always runs. |
| 17 | `main_scene.cpp` | `CWaterLevel__RenderAndEmptyRenderBuffer_hook` fallback paths could return without drawing/emptying when `CWaterLevel__RenderAndEmptyRenderBuffer` was NULL (only the legacyFaithful branch had the 0x6E7680 fallback), leaving `TempBufferVerticesStored` stuck. | Added `waterVanillaRenderAndEmpty()` (orig else verified 0x6E7680) and used it in every fallback path; legacy branch semantics unchanged. |
| 18 | `main_scene.cpp` | `RenderScene()` naked wrapper jumped through `RenderScene_A` with no null check (jmp 0 on a refused intercept). | Explicit target load, null check, bounded one-shot receipt and return instead of jumping to NULL. |
| 19 | `main_scene.cpp` | `RenderEffects_hook` and both `CCoronas__Render*_hook` called their `_orig` pointers unguarded. | Null-guards added. |
| 20 | `main_scene.cpp` | `D3D9RenderDual`/`D3D9RenderBlack_DUAL`/`D3D9RenderDefault_DUAL`, `RenderScene_after`, `RenderScene_hook` dereferenced `config` unguarded. | Config null guards (dual pass falls back to disabled/threshold 128; vehiclePipe/render hooks skip when config absent). |

## Findings reviewed, not changed (documented)

| Where | Finding | Why not changed |
|-------|---------|-----------------|
| `main_hooks.cpp` `InitialiseGame_hook` | `GetExceptionInformation()` pointer stored in file-static `s_initCrashPtrs` and read in the handler body. | Existing working frame-SEH pattern; pointer is live for the handler's duration on this toolchain/ABI. Changing the filter/handler split risks losing the diagnostic dump. |
| `main_hooks.cpp` naked hooks | `rxD3D9DefaultRenderCallback_*` call the RW/D3D9 device vtable slot (`+1ACh` / `+170h`) with the vanilla two-push sequence. | Register/stack contract is load-bearing (from Silent); only null checks were added around it. |
| `main_misc.cpp` `renderMoonMaskBody` | Restore clears `D3DRS_SEPARATEALPHABLENDENABLE=0` and restores `ALPHATESTFUNCTION`, but does not save/replay `BLENDOPALPHA`/`SRCBLENDALPHA`/`DESTBLENDALPHA`. | Separate-alpha disable makes those sub-states inert; saving/replaying could change authored state for later passes. Existing SEH restore is intact. |
| `main_scene.cpp` `CClouds__Render_hygiene` | `savedDevTex0->Release()` runs outside the SEH fence; a fault inside the restore block itself would skip the release. | Restore block is plain state writes; adding a second fence for a single Release is noise. All normal/faulted-original paths release the AddRef'd texture. |
| `main_scene.cpp` `fbWp_ArmOnce` / `fbWp_veh` | `AddVectoredExceptionHandler` registration and DR0 watchpoint are process-lifetime; DR0 is not disarmed on unload. | Debug-only (`postfxDumpDebug=1`) probe; DLL never unloads in-process. VEH handler consumes only its own single-step. |
| `main_misc.cpp` roadsign hooks | `CreateRoadsignTexture_RwTextureSetName` / `CreateRoadsignAtomicA_RpAtomicSetGeometry` guards verified intact (null texture/atomic, `texdbOffset > 0 && texdbAlive`, null pipeline). | Already hardened; no leak/state defect found. |
| `main_grass.cpp` `CPlantMgr_Initialise` | Old grass pixel shader on a *device-pointer change* is dropped without an explicit delete. | The old object belongs to the previous device (released with it); calling `RwD3D9DeletePixelShader` on a stale pointer could fault. Same-device re-entry now reuses instead of leaking. |

## Validation

Command:

```
python tools/fast_build.py --fastest
```

Attempts (verbatim errors from concurrent-lane / intermediate state):

Attempt 1 — `EXIT=1` (local variable ordering error in my edit, fixed):
```
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\core\main_scene.cpp(1069,2): error C2065: 'sZTest': undeclared identifier [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\core\main_scene.cpp(1069,11): error C2065: 'sZTest': undeclared identifier [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\core\main_scene.cpp(1070,2): error C2065: 'sZWriteRw': undeclared identifier [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\core\main_scene.cpp(1070,14): error C2065: 'sZWriteRw': undeclared identifier [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\core\main_scene.cpp(1071,2): error C2065: 'sVtxAlphaRw': undeclared identifier [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\core\main_scene.cpp(1071,16): error C2065: 'sVtxAlphaRw': undeclared identifier [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
```

Attempt 2 — `EXIT=1` (concurrent-lane object lock, retried):
```
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\render\buildingPipe.cpp(1,1): error C1083: Cannot open compiler generated file: 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\buildingPipe.obj': Permission denied [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
```

Attempt 3 — **`EXIT=0`**:
- Shader compilation: `0 compiled, 96 up-to-date, 0 failed`
- MSBuild: `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (2,916,864 bytes)`; fingerprint saved
- Deploy: `ASI already deployed (2,916,864 bytes - post-build)`
- All five in-scope object files rebuilt after their final source edits: `main_scene.obj`, `main_hooks.obj`, `main_misc.obj`, `main_lights.obj`, `main_grass.obj`.

Skipped validation: in-game launch/run was not performed (only the assigned build validation).
