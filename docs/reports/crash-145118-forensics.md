# Crash 2027-01-01 14:51:18 — forensics + fix

## 1. Exact fault site (evidence)

- **User report:** Windows dialog "The instruction at 0x000000000000008D referenced memory at 0x000000000000008D. The memory could not be read."
- **Log (user-pasted tail, session 14:51:18 / pid 3700):**
  - `[PtLightBody] body entry: doBlend=1 ...`
  - `[VehGlassRefl] frame=33083 n=68 tex='glassbake' ...`
  - `[FlushDraw]` corona
  - `[CoronaDepthExit] ... OK`
  - `[SfFlushAddSum] cls=corona`
  - `[SEQ 15363 FRAME 33152] VEH[1] AV READ eip=0000008D fault=0000008D`
  - `[CRASH] code=0xC0000005 addr=0x0000008D op=0(READ) fault=0x0000008D`
  - `[EXIT] code=0xC0000005 reason=clean pid=3700`
- **In-game clock at crash:** `[SysDump] ... clk=01:04:46` (NIGHT). `cf=8 grade=1` normal.
- **Dumps:** `E:\games\gtasa_skygfx_plus\skygfx_crash_2027-01-01_145118.dmp` (522,398 B), `E:\games\gtasa_skygfx_plus\EarshotCrash_2027-01-01_145118.dmp` (541,928 B), both 2027-01-01 14:51.
- **Minidump (parsed, `minidump` 0.0.24):** Exception `EXCEPTION_ACCESS_VIOLATION`, ThreadId `0x37e8` (main thread, StartAddress `0x824570` = gta_sa.exe main). ExceptionAddress `0x0000008D`, ExceptionInformation `[0, 141]` (read, fault address `0x0000008D`). Context: `EIP=0x0000008D ESP=0x0177f2c8 EBP=0x0177f36c EAX=0x0177f360 EBX=0x017da15c ECX=0x0177f360 EDX=0x00000010 ESI=0x006f617a EDI=0x00000000`.
- **Stack (ESP window, dump memory):** dominated by system/D3D9/BulletWorks frames (e.g. `0x74762083/0x7476338b/0x747bcbbd` BulletWorks.asi, `0x72fe3586` vulkan, `0x75c7...` user32; later `0x628b.../0x6290...` modloader.asi, `0x626a...` earshot_reminid.asi, exe `0x0053bfc7/0x0053e986/0x0053ecc2`). No `skygfx.asi` code return address found in the scanned ESP+0x4000 window (only ASCII noise).
- **VEH[1] probe source:** `src/core/diagnostics.cpp:1435-1452` (`diag_crashHandler`) logs `VEH[%ld] AV %s eip=%08X fault=%08X` for AVs (read/write/DEP) and returns `EXCEPTION_CONTINUE_SEARCH` (diagnostic-only, never suppresses). The `[CRASH]` line comes from `src/core/crashhandler.cpp:181-237` (`crashAppendLog`, unhandled filter). The VEH log is generic (not vehicle-pipe-specific naming).

**What the registers mean:** EIP == fault == `0x8D` means the CPU transferred control to address `0x8D` and then faulted on instruction fetch (a READ AV at `0x8D`). This is an indirect call/jump through a pointer/value that contained `0x8D` (not a data deref at offset `0x8D`, which would have produced a fault at `0x8D` but EIP at the calling instruction). The corrupted target value is the small integer `0x8D` (141).

## 2. Root cause (ranked hypothesis, evidence chain)

### H1 (prime, fixed defensively) — new night-only vehicle headlight emitter dereferenced game-owned clump/frame/LTM during the vehicle draw
- **New code (today, uncommitted, in the deployed ASI):** `src/render/vehiclePipe.cpp:41-138` `vehSubmitHeadlightEmitter()` + call at `:~3345` (`vehSubmitHeadlightEmitter(atomic, vehLightSideProbe(atomic, material), vehLightNightK())` inside the headlight-lens branch). Active exactly at night (`nightK >= 0.10`, crash was 01:04:46). It reads `RpAtomicGetClump -> RpClumpGetFrame -> RwFrameGetLTM` (RW macros + `WRAPPER RwFrameGetLTM` at `src/rw/gta.cpp:76`) and then reads LTM vectors. It was the ONLY new code active in the night vehicle draw path this build.
- **Why it can produce an `0x8D` control-flow fault:** the function null-checked `atomic/clump/vf/ltm` but did **not** SEH-fence the RW macro dereferences or the `RwFrameGetLTM` game call. A dangling/transiently-corrupt clump or frame (small garbage integer / partially-torn-down object) makes the macro deref read through garbage; a corrupted object whose first field is used as a callback/vtable target can surface as a jump to a small value like `0x8D`. The crash manifested later in the frame (corona flush / BulletWorks D3D9 dispatch in the stack) but the corruption/fault window is this new per-lens, per-vehicle, night-only emitter walk.
- **Evidence for/against:** *for* = regression of today's build; night-only gate matches 01:04; only new night vehicle-draw code; EIP=0x8D is consistent with a bad indirect target sourced from a corrupted small value. *against* = no skygfx frame in the scanned stack window; crash log context is post-corona-flush (so bad state may have been created earlier in the same frame and triggered inside BulletWorks' D3D9 hooks). Causality to this exact line is **not provable** from the minidump alone without symbols/cdb stack walk of the faulting instruction owner.

### H2 (possible co-trigger) — new sun-shadow vehicle caster batch (`SunShadow_Begin/End` per mesh) changed D3D9 RT/DS/viewport/state during vehicle rendering
- **Code:** `src/render/vehiclePipe.cpp:3064-3145` ("Sun-map caster batch"). Runs when `SunShadow_Enabled()` + prepass consumer gates pass; per-mesh RT/state switches + draws and restores. A render-state mismatch could break BulletWorks' D3D9 hook expectations later (corona flush). Gated by `SunShadow_Enabled()` (not directly by TOD) — needs runtime confirmation whether active at 01:04.

### H3 (lower) — ForwardPlus stage-5 bind / gain upload (`ForwardPlus_SetConstantsGain`, `FpSaveStage5/SetTexture/SetSamplerState` on s5) interacted with BulletWorks D3D9 hooking
- **Code:** `src/render/fp_upload.cpp:389-460` (gain upload + s5 bind/restore) called from `vehiclePipe.cpp:3841,4522`. Stage-5 restore is guarded (only restores if current == our bound tex). Plausible state-interaction, but no direct corruption mechanism.

### H4 (ruled unlikely) — fp_collect/fp_cull/fp_upload data corruption
- Bounded arrays, no OOB writes found: `s_fpVehEmit` capped at 8, `g_fpNumLights` capped at `FP_MAX_LIGHTS`, cull `bestIdx/lightKept` indexed within `[0, nLights)`/`FP_LIGHTS_PER_TILE`.

## 3. Fix (file:line, why it can't recur)

**File:** `src/render/vehiclePipe.cpp:65-138` (`vehSubmitHeadlightEmitter`).

1. **SEH-fenced the entire emitter body** (`__try/__except(EXCEPTION_EXECUTE_HANDLER)`) so any AV/SEH fault from RW macro deref, `RwFrameGetLTM`, or the submit path is contained and logged once-per-burst (`[VehLamp] submit SEH-fenced (bad clump/frame) count=%d`, capped to 4) instead of propagating into/through BulletWorks as an unhandled EIP=0x8D crash. The emitter is opportunistic (one cluster light) — dropping it on a bad frame is correct.
2. **Pointer sanity-range guard** before the first deref: `atomic/clump/vf/ltm` must be `>= 0x10000` (`(unsigned int)ptr < 0x10000` reject). Catches the exact small-integer-garbage class (`0x8D`) before any macro reads through it.
3. **ForwardPlus-enable gate** (`config && config->forwardPlusEnable`) at entry — the cluster is the only consumer; no RW walk / no submit when the feature is off.
4. Kept existing null/finite/length guards and the dedupe-by-clump keying; feature behaviour unchanged on valid frames.

**Why it can't recur (for this path):** a bad clump/frame/LTM pointer can no longer be dereferenced unsafely (range-guarded) and can no longer crash the process (SEH-contained). The night headlight spill feature still submits on valid frames.

**Not changed (by design):** sun-shadow caster batch and ForwardPlus gain upload left functionally intact (no proof they are the faulting instruction; not night-vehicle-lens specific). They remain candidates if a second crash reproduces with the emitter fenced — next step would be to SEH-fence the `SunShadow_Begin/End` caster loop similarly and/or bisect by toggling `sunShadowEnable`/`forwardPlusEnable`.

## 4. Regression check of today's other new code

- **Vignette c4 upload** `postfx_colourfilter_modern.cpp:1540-1594` + `VignetteCommon.hlsli` / TonemapPass/TonemapLUT: PS-constant upload only (c4). No pointer deref, no control flow, no D3D9 object lifetime change. **Innocent (by inspection).**
- **Darkening kill** `postfx_luminance.cpp:58` / `kTonemapRangeKill`: constant/value change only. **Innocent.**
- **Seam viewport sets** `postfx_colourfilter_modern.cpp` (~:631/:1825): D3D9 `SetViewport` calls — bounded state sets, restored by existing flow. **Innocent (by inspection).**
- **ForwardPlus gain upload / nearest-4 cull / emitter registry** (`fp_upload.cpp`, `fp_cull.cpp`, `fp_collect.cpp`): bounded, no OOB writes, no indirect call targets written. **No corruption found by inspection.**
- **Vehicle sun-shadow caster batch** (`vehiclePipe.cpp:3064-3145`): RT/state-changing per-mesh draw path — **not proven guilty**, but the only other new D3D9-state-heavy vehicle-render code; monitor (see §5).

## 5. How to verify on relaunch

1. Rebuild + deploy the fixed ASI (`python tools/fast_build.py --fastest`), relaunch.
2. Repro path: in-game night (~01:04), drive among vehicles with headlights on (original context: headlight lens draw / corona active).
3. **Pass:** no crash, no "instruction at 0x0000008D" dialog. `skygfx_dbg.log` shows NO `[VehLamp] submit SEH-fenced` line in normal play (fenced line appears only if a bad frame is actually caught). `[VehLamp] submits=... gain=8.0 nightK=... radius=16.0 col=(...)` still appears (feature alive).
4. **If a bad frame is caught:** `[VehLamp] submit SEH-fenced (bad clump/frame) count=N` (N<=4) in log, game continues — confirms the guard fired and contained it.
5. **If crash still reproduces at 0x8D:** capture new `skygfx_crash_*.dmp` + `skygfx_dbg.log` tail; bisect by toggling `sunShadowEnable`/`forwardPlusEnable` and SEH-fence the caster batch next (H2).

## Build / validation

- `cl /Zs` (repo-root, `%TEMP%\opencode\zs_check.bat src/render/vehiclePipe.cpp`): **EXIT=0** (only pre-existing `src\skygfx.h(2)` C4005 macro redefinition warning).
- No HLSL touched -> `--check-shaders` not required (113/0 unchanged).
- No build, no taskkill, no `E:\games` writes performed (per dispatch).

Fix type: crash forensics + root-cause fix | Duration: ~1 session (dump parse + static forensics + one-file hardening) | Files: `src/render/vehiclePipe.cpp` (hardened), `docs/reports/crash-145118-forensics.md` (this report)
