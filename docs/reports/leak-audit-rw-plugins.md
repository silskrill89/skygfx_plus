# Leak / backend hardening audit — RW plugins and default pipelines

Lane: leak-hardening. Scope: `src/rw/pipeplg.cpp`, `src/rw/extendedplg.cpp`,
`src/rw/normalmap.cpp`, `src/rw/defaultFuncs.cpp`, `src/rw/normmap_stubs.cpp`.
Window: 2026-12-24T06:45:39Z – 2026-12-24T06:54Z (quiet-window rule).

No game addresses or hook targets were changed. `normmap_stubs.cpp` wrapper
signatures were left intact.

## Fixes applied

| # | File | Finding | Fix |
|---|------|---------|-----|
| 1 | `pipeplg.cpp` | `PDSPipePluginAttach()` retried after a partial attach (`RpAtomicSetStreamRightsCallBack` failure) would call `RpAtomicRegisterPlugin(..., 0x131, ...)` a second time. RW has no plugin-unregister API, so the duplicate 0x131 registry entry stacks on every retry. | Added `static bool s_pdsAttachFailed` latch set on partial attach; early-return `0` on subsequent calls without re-registering. |
| 2 | `extendedplg.cpp` | Same partial-attach retry issue for plugin `0xEDED`: object plugin registered, stream registration failed, offset reset to 0, retry would register `0xEDED` again. | Added `static bool s_ededAttachFailed` latch. |
| 3 | `extendedplg.cpp` | `RpAtomicRegisterPluginStream(0xEDED, EDEDPluginRead, NULL, EDEDPluginGetSize)`: read + getSize registered (4 bytes) but write callback was `NULL`, so streaming an atomic out could skip the slot or call a null callback while the chunk advertises 4 bytes. | Added `EDEDPluginWrite()` (same bounded length check as read, writes the 4-byte slot) and registered it as the write callback. Uses verified `RwStreamWrite` = `0x7ECB30` (plugin-sdk `RenderWare.cpp:86`); read callback still uses the existing `gta.cpp` `RwStreamRead` wrapper. No existing address changed. |
| 4 | `normalmap.cpp` | `normalmap_installCustomPipeHook()` allocated a 32-byte RWX trampoline and published `s_customPipeTrampoline` before `InjectHook()`. `InjectHook()` returns `void` and silently refuses a site; a refused inject leaked the RWX allocation for the session and left state inconsistent. | Publish the trampoline only after confirming the site holds `E9` to `CustomPipeAtomicSetup_hook`; on failure `VirtualFree(tramp, 0, MEM_RELEASE)` and log. Hook target/address unchanged. |
| 5 | `normalmap.cpp` | `normalmap_installCBPipelineChain()` / `normalmap_installCCPCPipelineChain()` saved the previous E9 target into `s_prev*` even if `InjectHook()` refused the site. | Verify the E9 target after injection; clear the saved previous callback and log if the hook did not land. Sites and targets unchanged. |
| 6 | `normalmap.cpp` | `RwEngineInstance` / `_RwD3DDevice` forwarders were pointed at the game engine/device before `normalmapPreflight()`, so a disabled path left process-global pointers (later torn down) installed in `normmap_stubs.cpp`. | Moved both assignments after preflight passes, immediately before `RpNormMapPluginAttach()` (staleness of the forwarders on a disabled path avoided). |
| 7 | `normalmap.cpp` | `MaterialHasDefaultMatFXEffect_cb()` read the MatFX env-map plugin slot via `matfx_offset = *(int*)0x8D12C4` without checking that the offset is attached (>0); an unattached `-1/0` offset reads `RpMaterial` header bytes as a pointer. Callback also unchecked for null material/data. | Added null checks and `matfx_offset > 0` guard. |
| 8 | `normalmap.cpp` | Hook callbacks `CustomPipeAtomicSetup_hook`, `IsCBPCPipelineAttached_hook`, `IsCCPCPipelineAttached_hook` dereferenced `atomic->pipeline` / `atomic->geometry` without null checks; fallback building predicate called `0x5D6E90` / read `preLitLum` through a possibly null `geom`. | Added `atomic == NULL` / `geometry == NULL` guards, `geom != NULL` guard, and a defensive `s_customPipeTrampoline == NULL` passthrough. |
| 9 | `defaultFuncs.cpp` | Env-map / specular-map / DN extra-colour plugin slots were read via `RWPLUGINOFFSET` / raw pointer math without checking the plugin offset is attached (>0): an unattached `-1/0` offset reads material/geometry header bytes as a `CustomEnvMapPipeMaterialData*`, `CustomSpecMapPipeMaterialData*` or `RwRGBA*`, which is then dereferenced. | Guarded `CCustomCarEnvMapPipeline__ms_envMapPluginOffset > 0`, `ms_specularMapPluginOffset > 0`, `CCustomBuildingDNPipeline__ms_extraVertColourPluginOffset > 0`; null datum falls back to existing no-env/no-spec/white-colour paths. |
| 10 | `defaultFuncs.cpp` | `DNInstance_default()` lacked the source-null guards already present in the newer `DNInstance_PS2()` (atomic, resEntryHeader, geometry, morphTarget, `texCoords[0]`, `verts`, `normals`). | Added null guards with safe default fills (position zero, TEXCOORD0 zero, NORMAL `(0,0,1)`, white colours). |
| 11 | `normmap_stubs.cpp` | `RwEngineInstance` / `_RwD3DDevice` definitions were `int`, while `normalmap.cpp` and the rpnormmap library declare them pointer-width. Same 32-bit ABI, but mixed types across TUs. | Defined as `void*` (matches `normalmap.cpp` externs and the library's pointer-width use). All wrapper functions and their ABI signatures unchanged. |

Existing working-tree guards that were re-verified (not newly added by this lane):
plugin-offset guards in `GetPipelineID`/`SetPipelineID`, `pds*` null/size guards,
`EDEDPluginRead` exact 4-byte length check and temp-buffer commit, `normalmap`
attach latch / preflight / trampoline prologue audit, `defaultFuncs` vertex
declaration reinstance capacity check, lock HRESULT gating, `D3D9RestoreSurfaceProperties`.

## Findings reviewed, not changed (documented)

| Where | Finding | Why not changed |
|-------|---------|-----------------|
| `defaultFuncs.cpp` `DNInstance_default()` | If `RwD3D9CreateVertexBuffer` fails after `RwD3D9CreateVertexDeclaration` succeeded, `resEntryHeader->vertexDeclaration` is left allocated. | No `RwD3D9DestroyVertexDeclaration` wrapper exists; releasing/nulling it here risks a double-release if RW's `RxD3D9AllInOne` error/destroy path also releases the header's declaration. Init-time single resentry path; reported for a dedicated RW resource callback audit. |
| `defaultFuncs.cpp` `CCustomBuildingDNPipeline__CreateCustomObjPipe()` | On `RxLockedPipeAddFragment` failure the pipeline is destroyed while still locked; on `RxLockedPipeUnlock` failure too. | Single init-time pipeline creation, uncertain RW contract for destroying a locked pipeline; unlock-before-destroy could change error behaviour. Reported. |
| `defaultFuncs.cpp` legacy render callbacks | Leave `D3DRS_TEXTUREFACTOR`, stage-0/1 sampler states, `D3DRS_SPECULARENABLE`, `D3DRS_LOCALVIEWER`, `D3DRS_SPECULARMATERIALSOURCE`, vertex-alpha state as set per mesh/material; only stage 1 and `D3D9RestoreSurfaceProperties` are restored at exit. | Legacy-exe parity callbacks; changing state restoration risks visual regressions and overlaps the state-sync lane. Reported as state-restore gap, not a memory leak. |
| `normalmap.cpp` trampoline | One 32-byte RWX `VirtualAlloc` remains allocated for process lifetime after a successful hook install. | Hook remains live in game code; freeing the trampoline would make the callback jump into unmapped memory. Intentional process-lifetime allocation (freed on failed install now). |
| `normalmap.cpp` `normalmap_shutdown()` | `DestroyLight()` frees the light frame and light (DK parity); rpnormmap's engine/world/atomic/material plugin registrations, pipelines and material normal-map texture refs cannot be unregistered/destroyed (prebuilt `rpnormmap.lib` has no teardown API). `s_customPipeTrampoline` and hook patches also stay installed. | RW has no plugin-unregister/destroy API; our TUs never call `RpNormMapMaterialSetNormMapTexture`, so no unbalanced texture ref in skygfx code. Process-exit cleanup only. |
| `normmap_stubs.cpp` | `_rwD3D9Last*` state-cache globals are local zero-initialised ints rather than the game exe's globals, so rpnormmap's state cache is not shared with RW's. | Behaviour/state-cache issue, not a leak/refcount bug. Redirecting would require linker aliasing to exe addresses; outside leak-hardening scope. |
| `extendedplg.cpp` `EDEDPluginWrite` | Uses direct `0x7ECB30` pointer because `gta.cpp` has no `RwStreamWrite` wrapper. | Verified against plugin-sdk; wrapped in a TU-local pointer so no address elsewhere was changed. |

## Validation

Command (run after edits; earlier attempts were blocked by other lanes):

```
python tools/fast_build.py --fastest
```

Final result: **exit code 0**.
- Shader compilation: 0 compiled, 98 up-to-date, 0 failed
- MSBuild: Output `E:\games\gtasa_skygfx_plus\skygfx.asi` (**2,889,728 bytes**), fingerprint saved
- Deploy: ASI already deployed (2,889,728 bytes - post-build)
- All five in-scope object files compiled.

Transient failures observed and retried (verbatim errors):

Attempt 1 (other lane editing `src/extras/texdb_detail.cpp`; concurrent obj lock):
```
ERROR: C:\Dev\shaisse_hub\skygfx_plus\src\extras\texdb_detail.cpp(111,6): error C2065: 'stochasticViews': undeclared identifier [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
ERROR: E:\SDKs\imgui-master\imgui_widgets.cpp(1,1): error C1083: Cannot open compiler generated file: 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\imgui_widgets.obj': Permission denied [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
```

Attempt 2 (concurrent MSBuild from another lane holding tlog):
```
ERROR: C:\Program Files\Microsoft Visual Studio\2022\Enterprise\MSBuild\Microsoft\VC\v170\Microsoft.CppCommon.targets(787,5): warning MSB6008: Forcing a rebuild of all sources due to an error with the tracking logs. The process cannot access the file 'C:\Dev\shaisse_hub\skygfx_plus\build\obj\Release\skygfx.tlog\CL.read.1.tlog' because it is being used by another process. [C:\Dev\shaisse_hub\skygfx_plus\build\skygfx.vcxproj]
ERROR: ... error MSB6003: The specified task executable "CL.exe" could not be run. System.IO.IOException: The process cannot access the file '...CL.read.1.tlog' because it is being used by another process.
```

Attempt 3 (after concurrent builds exited): exit 0, ASI 2,889,728 bytes. Final rebuild after the
`EDEDPluginWrite` edit also exit 0, ASI 2,889,728 bytes.

Skipped validation: no in-game launch/run was performed (only build validation assigned).
