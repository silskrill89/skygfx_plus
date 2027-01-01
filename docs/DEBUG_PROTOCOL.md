# Debugging & Logging Protocol (skygfx_plus)

How to diagnose a crash, a visual corruption or a perf complaint in this project.
Recorded 2026-12-19 after the 0x7F9A3C Reset-crash hunt.

## 1. Crash logs (skygfx_dbg.log / skygfx_dbg_*.log in the game dir)

- Every line is `[time] [LEVEL] :0 () - text`. Classify before believing:
  - `CRASH[n]: ... code=0x40010006` = DBG_PRINTEXCEPTION_C from OutputDebugString - **noise**, not a crash (0x4001000A thread-name, 0x406D1388, 0x80000003 breakpoint are also pass-through).
  - `0xE06D7363` = C++ throw - pass-through by design.
  - Real: `code=0xC0000005 addr=... op=...(READ/WRITE) fault=...` with REGS/STACK lines.
- `zone=GAME_TEXT` / `zone=HEAP/DLL` tells you which memory region faulted, not which module.
- `SKYGFX SCOPE: (none matched within 0x400)` means no registered scope matched - add `diag_registerScope` around new subsystems.
- REGS/STACK are authoritative. Minidump CONTEXT offsets are NOT reliable with our dumper - never trust EIP/ESP parsed from the .dmp without cross-checking the log REGS.

## 2. Mapping a fault address

- The exe loads at 0x400000 (`DynBaseAddr`); RenderWare code lives ~0x7F0000-0x808000 inside gta_sa.exe.
- Cross-check RW function addresses against the WRAPPER table in `src/rw/gta.cpp` (e.g. `RwD3D9SetRenderTarget = 0x7F9E90`, `_rwD3D9SetVertexShader = 0x7F9FB0`).
- `capstone` + `pefile` are installed: disassemble `gta_sa.exe` around the fault and the stack return addresses (map VA -> file offset via PE sections, image base 0x400000).

## 3. Reading a crash properly

1. Last log lines before the fault = the active subsystem (e.g. `[SMAA] SKIP frame 1` then crash).
2. Disassemble the fault instruction and the caller chain (stack return addresses in module ranges).
3. Identify the D3D9 vtable offset if it is a device call (`[ecx+0x40]` = Reset, `[+0x98]` = GetRenderTarget, `[+0x9C]` = GetDepthStencilSurface, `[+0xA8]` = Clear).
4. Check the DXVK log (`gta_sa_d3d9.log`) - the game runs D3D9 through DXVK (d3d9.dll shim + vulkan.dll). DXVK warnings (e.g. `Device reset failed because device still has alive losable resources`) are gold.
5. Known crash classes:
   - 0x7ECABB = `rep movsd` in RwStreamRead (streaming flush).
   - 0x7F9ECB = mid-frame RwRasterCreate (RW cannot create RT textures mid-frame).
   - 0x7FAD4D / 0x7F9A3C = device RT/DS handling - check Reset and DEFAULT-pool resource leaks first.

## 4. Device Reset rules

- D3D9 refuses Reset while any D3DPOOL_DEFAULT resource is alive. On Reset ALL of ours must be released first: `OnDeviceReset()` (postfx.cpp) is called from `depthhook::hook_Reset`, and it now also invalidates the ImGui D3D9 objects.
- The Reset vtable hook installs ALWAYS (even with `depthHookEnable=0`); only INTZ creation is gated.
- A failed Reset leaves the game's restore path to Release NULL RT/DS - instant 0x7F9A3C crash.

## 5. Visual corruption

- First question: does the HUD render correctly? If yes it is 3D lighting/geometry, not display.
- Suspect classes, in order: render-state desync (grep the log for `ZWRITE off/desynced`, `PipeAlpha`, `FxAlpha`, `layer drift`), temporal SMAA without velocity (`velocity: vel=0.000`), nested env-map capture with a non-screen camera raster (`non-screen raster LIVE`), unbound sampler reads, NaN in shaders (DXVK `floatEmulation=Strict` squashes NaN to 0 - a NaN WVP becomes a zero matrix and geometry collapses).
- Bisect with INI toggles (no rebuild): smaaEnable, depthHookEnable, envMapSize, forwardPlusEnable, tonemapAutoExposure, vehiclePipe=0 (PS2), resolution.
  (`ragdollEnable` was removed with the ragdoll/Bullet code — it is a dead key in older INIs, `docs/ini_map.md:241`.)

## 6. Performance

- `PERF [pass]` lines are CPU-side QPC timers only (skygfx.h PERF_SCOPE). Under DXVK the GPU is async: a 0.00 ms line does NOT mean the pass is free.
- Use DXVK_HUD=fps,gpuload, a resolution swap (fill-rate test) and INI toggles; the ranked cost list lives in the L2 lane report and docs/plans.

## 7. Build / verify loop

- `python tools/fast_build.py --fastest` = build + deploy (ASI -> E:\games\gtasa_skygfx_plus\skygfx.asi) + fingerprint. Default mode is mtime-incremental and may no-op.
- Shaders: fxc from the June 2010 DirectX SDK; in git-bash prefix `MSYS2_ARG_CONV_EXCL='*'` or the /T flag gets path-converted.
- Single-TU syntax check: `cl /Zs /EHsc` with the vcxproj include dirs.
- After a writer batch: `git diff` reconcile BEFORE one consolidated build; never build from parallel writers.
- Lanes never build; the orchestrator builds once at the settled tree.

## 8. Logging conventions

- `dbglog()` for init/errors, `dbglog_throttle("tag")` (2 s global interval) for per-frame paths.
- Log the STATE you rely on at the moment you rely on it (entry values, not just after a repair).
- A repair log (`forcing TRUE`, `repaired`) that restores the BROKEN entry value afterwards is a red flag: log the saved value too.

## 9. Crash signature catalog (2026-12-20, L12 forensics)

Treat dump stacks as unreliable - trust only the exception stream (code, address, READ/WRITE, fault offset) and the log lines around it.

### Signature A - `0x7F9A3C` READ@0 (RW D3D9 raster/Im2D family)

- Fault: `RwD3D9RasterShowRaster` (0x7F99B0) faults at 0x7F9A3C on a NULL pointer, READ@0.
- Earlier in the same block: `IDirect3DDevice9::Reset` (0x7F9A1E) and `GetRenderTarget` (0x7F9A30) - **both discard their HRESULT**.
- Sibling path 0x7F8160 does check the Reset result, so the unchecked variant is the anomalous one.
- Caller chain: `RwCameraShowRaster` 0x7EE370 -> `RwRasterShowRaster` 0x7FB1A0 -> game caller 0x745240.
- Ranked hypotheses: **HIGH** alive `D3DPOOL_DEFAULT` resource at Reset; **MED** device lost; **LOW** `GetRenderTarget` returns NULL after a successful Reset.
- Next evidence steps: log the Reset HRESULT in `depthhook::hook_Reset`; probe 0x7F9A30/0x7F9A3C (capstone); capture the DXVK log; baseline run without skygfx.

### Signature B - `0x465F3F` WRITE@0 (script path)

- Fault in `CRunningScript::ProcessCommands0To99`, opcode 4 `SET_VAR_INT`, NULL from `GetPointerToScriptVariable`.
- CLEO-side: skygfx is not implicated - it registers no script opcodes.
- skygfx offsets from old dumps are not transferable across builds; re-derive them from the current exe + WRAPPER table.

## 10. Reset/ShowRaster instrumentation (`[RESET]` lines)

Added 2026-12-20 in `hook_Reset` (`src/render/depthhook.cpp:537`, vtable[16]): three unconditional
`dbglog` lines per Reset call (Reset is rare, never throttled). Logging only - no control flow change.
Grep them with:

```
grep -n "\[RESET\]" "E:/games/gtasa_skygfx_plus/skygfx_dbg.log" | tail -40
```

### What each line prints

- `[RESET] pre:` (`depthhook.cpp:545`) - the incoming `D3DPRESENT_PARAMETERS`: backbuffer
  width/height, format, MSAA type/quality, auto depth-stencil, windowed flag, and
  `TestCooperativeLevel` (TCL) at entry. If pParams is NULL: `pre: pParams=NULL TCL=...` (`:552`).
- `[RESET] pre-call alive:` (`:594`) - logged after skygfx released its owned DEFAULT-pool
  resources (`OnDeviceReset()`, game DS, suspended DS) and immediately before `orig_Reset`
  (`:598`). Prints `g_intzTex`/`g_intzSurf`/`g_gameDS`/`g_suspendedDS` plus TCL. All four must be
  NULL here.
- `[RESET] post:` (`:602`) - the HRESULT returned by `orig_Reset` plus TCL after the call.

TCL values: `0x00000000` = D3D_OK, `0x88760868` = D3DERR_DEVICELOST,
`0x88760869` = D3DERR_DEVICENOTRESET.

### Interpreting a 0x7F9A3C dump (RwD3D9RasterShowRaster, unchecked Reset/GetRenderTarget)

Match the dump timestamp to the nearest `[RESET]` triplet in the log, then read it with this table:

| Evidence | Reading | Next step |
|----------|---------|-----------|
| `post: hr=` != `0x00000000` | Reset failed upstream; the caller discards the HRESULT and later dereferences the NULL RT | Use the TCL and `pre-call alive` lines to pick the cause below; capture the DXVK log |
| `pre: ... TCL=` = DEVICELOST / DEVICENOTRESET | Device was already lost/reset-needed before skygfx touched it | Not a pool leak of ours - look at the DXVK log / what pushed the device into lost state |
| `pre-call alive:` any pointer non-NULL | Live losable DEFAULT-pool resource at Reset - **confirms the ranked HIGH hypothesis** | Find who re-created it between release and Reset (the owning callback), fix the release ordering |
| all pointers NULL **and** `hr == 0x00000000` | depthhook is clean; the offending live resource is owned outside depthhook | Check the postfx/chars/water/Forward+ release paths (and anything else creating DEFAULT-pool objects), plus the DXVK log |

Notes:

- `pre-call alive` only covers the pointers depthhook owns or caches - it is not a process-wide
  inventory. A clean line does not prove no DEFAULT-pool resource is alive; it only clears ours.
- No `[RESET]` triplet near the crash timestamp means the fault happened outside the Reset hook
  path entirely - do not attribute it to the hook.
- The baseline check (`mv skygfx.asi skygfx.asi.bak`, reproduce, restore) tells you whether the
  fault survives without skygfx at all.

Cross-reference: `docs/plans/crash-recon-2026-12-20.md` (signature A evidence chain, ranked
hypotheses, dump inventory, exact probe commands).
