# Perf: Radiosity RT ping-pong (plan #4)

## Objective
Implement plan #4 from `docs/reports/perf-120fps-plan.md` §4: remove per-iteration full 2048² `RwRasterRenderFast` copies and camera swaps in the shader radiosity path by using two work rasters (A/B) bound directly as RTs, keeping 4 iterations / normalized weights / AO gate / UV remap / final `UpdateFrontBuffer()` and pixel-identical output.

## Scope / constraints respected
- **Edited only:** `src/render/postfx_radiosity.cpp`
- **Report:** `docs/reports/perf-radiosity-pingpong.md` (this file)
- **Not touched:** `postfx_radiosity_body.cpp` (VCS/classic dispatch), INI/config/menu/preset files, no build, no deploy, no game kill.
- VCS runtime path (`vcsTrails=1` accepted baseline) remains in `postfx_radiosity_body.cpp:73-80` and is unchanged; this change applies to the shader radiosity path (`CPostEffects::Radiosity_shader`) used when shader radiosity is selected (vcsTrails off / non-VCS shader mode).

## What changed (exact)

File: `src/render/postfx_radiosity.cpp`

1. **Removed camera-swap + full-buffer blit helpers (old ~53-109):** deleted `RadiosityFlushBlit()` and `RadiosityFlushToFrontBuffer()` (the 2× per-iteration `RwRasterRenderFast` 2048² copies + camera End/Begin scope). No remaining references in this file.

2. **Two work buffers (A/B), reset-safe:** added `RadiosityEnsureWorkBuffer()` (`:74-95`) to create/resize a CAMERATEXTURE work raster to front-buffer size. Shader path ensures both:
   - `workA = s_radiosityShaderWorkBuffer` (`:149-151`)
   - `workB = s_radiosityWorkBuffer` (`:152-155`, `:97-107` comment)
   Both globals are already released/recreated by `postfx.cpp` reset path (`src/render/postfx.cpp:218-219`), so no new reset ownership was needed. `workB` is shared with the classic FF path but the paths are mutually exclusive (`RadiosityBody` returns after `Radiosity_shader`), and both size checks match front-buffer dimensions.

3. **Direct RT bind + viewport/state fence:** added `RadiosityBindRTViewport()` (`:97-107`) and switched blur/composite to `guardedSetRT()` + explicit `SetViewport` (SMAA-style direct RT pattern). Viewport is saved before `__try` (`:231-241`) and restored in both normal exit and `__finally`.

4. **Ping-pong loop (no front-buffer overwrite):** (`:367-487`)
   - Iteration 0 vertical blur: source = `pRasterFrontBuffer` -> RT `workA` (`:394-402`)
   - Horizontal blur: source = `workA` -> RT `workB` (`:404-418`)
   - Composite: source = `workB` -> RT `drawBuffer` (camera raster), additive ONE/ONE as before (`:420-487`)
   - Next iteration source becomes `workB` (`blur^i`), so iterations progressively blur the previous result without copying into `pRasterFrontBuffer` and without swapping A/B object roles. Only the composite reads a work raster (`workB`).

5. **Preserved behavior/contracts:**
   - 4-iteration cap / normalized weights / `kRadiosityFalloff` accumulation unchanged (`:296-336`, `:484-487`).
   - AO gate unchanged: s1/c2 bind, same-frame stale-SSAO fail-open to white (`:338-392`).
   - UV remap uses trusted screen size / front-buffer math unchanged (`:440-463`).
   - Final `UpdateFrontBuffer()` kept on non-aborted path (`:516-521`).
   - Receipts kept: `[RadOut] path=PS ... iter=... wsum=... addMax=... work=... fb=... clamp=` (`:381-386`) and `[RadAOC] ...` (`:369-380`).
   - Cutscene skip / `postfx_lf()` / `PostFxCutsceneActive()` defence unchanged (`:112-125`).
   - SEH `__try/__finally` fence retained; restores RT/viewport, scissor, raw geom, AO s1, PS c0-c2, sampler state (`:244-557`).
   - No camera swap; camera stays on `drawBuffer`. RT is restored to `drawBuffer` on abort/fault (`:498-515`, `:537-546`).

## Net effect
- Removed per 4-iteration frame (shader path): **8 camera swaps** (`guardedCameraSwap`) + **8 full 2048² front-buffer blits** (`RwRasterRenderFast` via `RadiosityFlushToFrontBuffer`) = 8 camera End/Begin scopes + 8 full-buffer copies.
- Added per frame: 12 direct `guardedSetRT` binds (2 blur + 1 composite bind × 4 iterations) + viewport sets, no full-buffer copies. Composite still reads `workB` once per iteration (same as before's composite read of front buffer).

## Expected perf
- **Expected: ~1.0–2.5 ms saved** at 1080p internal / 2048² front buffer (matches plan #4 estimate), mainly from removing 8 full 2048² blits and 8 camera End/Begin swaps/state fences per active frame. Actual gain depends on DXVK/GPU bandwidth and driver cost of camera Begin/EndUpdate.
- No change to blur tap count, iteration count, shader math, or composite count (still 4 iterations × 2 blur draws + 4 composites = 12 draws).

## Risks
- **RT/viewport restore correctness:** mitigated by saving viewport, restoring RT to `drawBuffer` on abort and in `__finally`, and keeping SEH fence. Residual risk: a driver/device path that requires camera Begin/EndUpdate around RT switches (unlikely given existing `guardedSetRT` usage in SMAA/SSAO/VCS).
- **Render-target/texture hazard:** avoided by never sampling the raster currently bound as RT (V reads source/front or B, H reads A, composite reads B).
- **Pixel identity:** intended identical; same shaders, constants, normalized weights, UV remap, AO gate, and final `UpdateFrontBuffer()`. Main theoretical delta would be if old front-buffer copies implicitly normalized/converted (not expected for same-format camera-texture blit path).
- **Classic/VCS paths:** unchanged (out of scope). VCS baseline (`vcsTrails=1`) unaffected.
- **Reset/recreate:** unchanged ownership; both globals still destroyed in `src/render/postfx.cpp:218-219`.

## Validation
- **Static scope/idempotence check:** only `src/render/postfx_radiosity.cpp` modified; no config/menu/preset/INI/build files touched.
- **`cl /Zs` (best-effort, syntax-only):** attempted with VS2022 x86 env via temp bat/rsp under `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\zs_radiosity2.bat` + `zs_radiosity.rsp`.
  - Command: `cl @C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\zs_radiosity.rsp` after `vcvars32.bat`.
  - Result: **failed before our function body due environment include path**, not project code syntax: `postfx_radiosity.cpp` parsed into includes, then `src\skygfx.h(11): fatal error C1083: Cannot open include file: 'rwcore.h'` (RWSDK include not present in this temp check). No syntax/parse error was emitted for `postfx_radiosity.cpp` lines before the include chain failure.
  - Limitation: not a full compile/link proof; real validation requires the normal project build (orchestrator-owned) / runtime log.
- **Runtime checks to request (orchestrator/game run):** confirm `[RadOut] path=PS ... iter=4 wsum=1.875 ...` still emits; AO gate still active (`[RadAOC]` c2/aoRas sane); no `[GUARD] guardedSetRT` failures for `radiosity_shader_*`; no cutscene regressions; visual parity vs baseline with shader radiosity enabled (vcsTrails off / shader mode).

Fix type: performance (render-path RT ping-pong, no visual/feature change intended) | Duration: ~20m (read/implement/report, no build) | Files: 1 code + 1 report (src/render/postfx_radiosity.cpp, docs/reports/perf-radiosity-pingpong.md)

---

## Repair (2026-12-27) — runtime AV on composite/restore (vcsTrails=0 first production run)

### Live symptom (evidence from running session)
- Session `[SESSION] 2026-12-27 01:40:36 pid=4984`, log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (6,356,703 B @01:45+), game running.
- 17,032× `Radiosity_shader: composite RT bind failed - pass skipped` (01:41:22→01:48:15, continuous, never succeeded once).
- 34,064× `[GUARD] guardedSetRT: FAULT phase=radiosity_shader_rt_restore code=0xC0000005 raster=07EFF0C8` and `phase=radiosity_shader_composite_rt` with the same raster `07EFF0C8` (+ `[SEQ ...] GUARD-FAULT eip=007F9ECB phase= depth=1`; >=2 faults/frame, e.g. FRAME 31498).
- `[RadOut] path=PS int=35 lim=63 fpass=2 rpass=4 iter=4 wsum=1.875 work=2048x2048 fb=2048x2048 clamp=0` still emitted (blur iterations ran; only composite/restore failed).
- HUD symptom: `[UISkin] radar draw mode=square ... RT=1FF53630 VP=1920x1080@0,0` at 01:41:54 (radar drew into non-camera RT, never drawn again) => HUD missing.

### Root cause
- `drawBuffer = RwCameraGetRaster(Scene.camera)` is the camera's frame raster (`rwRASTERTYPECAMERA`, e.g. 0x07EFF0C8). The ping-pong fix correctly bound workA/workB (CAMERATEXTUREs) with `guardedSetRT`, but then incorrectly bound `drawBuffer` back with `guardedSetRT()` for the composite (`radiosity_shader_composite_rt`) and again for RT restore (`radiosity_shader_rt_restore` / finally).
- `guardedSetRT()` calls `RwD3D9SetRenderTarget()`, which dereferences CAMERATEXTURE-parent state and AVs on rwRASTERTYPECAMERA rasters (null parent) at 0x7F9ECB (`0xC0000005`) — the exact class already documented/avoided by `smaaGuardBail` (`src/render/postfx_smaa.cpp:331-360`, comment "Do NOT use RwD3D9SetRenderTarget here: the game's frame raster is rwRASTERTYPECAMERA...").
- Because the composite bind faulted before restoring RT, RT0 remained on the last successful work-buffer bind (workB, 2048x2048). Subsequent HUD draws rendered into that off-screen work texture, explaining the missing radar/HUD and the radar's non-camera RT.

### Fix (code)
File: `src/render/postfx_radiosity.cpp` (only file changed)

1. **Never `guardedSetRT` the camera raster.** Composite/restore no longer call `guardedSetRT(drawBuffer, ...)`. Work-buffer binds (`workA`/`workB`, CAMERATEXTURE) still use `guardedSetRT` (`:419-446`).
2. **Composite restore uses CameraScope reopen (safe camera-driver path).** After H blur, the code now does `cameraScopeSuspend` + `cameraScopeBind(&camScope, NULL)` to rebind the camera RT via EndUpdate/BeginUpdate (same pattern as SMAA temporal reopen / `smaaGuardBail`) then reasserts fullscreen-pass state/viewport before drawing composite (`:448-491`). This avoids dereferencing any saved camera raster pointer through `RwD3D9SetRenderTarget`.
3. **Unconditional safe restore on abort/fault.** `rtOnWork` tracks when RT0 is on a work buffer. Pre-finally and `__finally` both restore through CameraScope reopen (re-init scope before retry so a previous bind-failure `active=false` state cannot block recovery) (`:579-591`, `:625-638`). No stale-RT-pointer deref.
4. **Bounded change-only receipt.** Added `[RadComp] composite fails=%d iters=%d` on state change (initially logs `fails=0`) and throttled `[RadComp] composite reopen failed ...` / restore-fail logs only on failure (`:489-494`, `:586-589`, `:593-600`).
5. **Perf intent preserved.** Still no per-iteration 2048² `RwRasterRenderFast` copies and no swap-to-work-buffer+flush camera swaps. Cost is 1 camera End/Begin reopen per iteration for composite (4/frame) instead of the old 8 camera swaps + 8 full blits.

### Behavior matrix
| Case | Expected behavior |
|---|---|
| Normal frame (shader radiosity active) | V blur -> workA (guardedSetRT), H blur -> workB (guardedSetRT), camera reopen, composite -> camera RT, repeat 4x; final `UpdateFrontBuffer()` runs; `[RadComp] composite fails=0 iters=4` once (change-only). |
| Composite reopen fails | Aborts pass, logs throttled `[RadComp] composite reopen failed ...`, restores camera RT via CameraScope reopen in pre-finally/`__finally`, skips `UpdateFrontBuffer()` for that frame, no guardedSetRT-on-camera fault. |
| Blur RT bind fails | Aborts pass, restores camera RT via CameraScope reopen (rtOnWork=true), no copy/composite, no stuck RT on work buffer. |
| VCS path (`vcsTrails=1`) | Unchanged; this function not used. |
| Cutscene/legacyFaithful | Existing guards unchanged. |

### Expected next-run receipts
- No `Radiosity_shader: composite RT bind failed - pass skipped`.
- No `[GUARD] guardedSetRT: FAULT phase=radiosity_shader_composite_rt ...` and no `phase=radiosity_shader_rt_restore ...`.
- `[RadComp] composite fails=0 iters=4` appears (change-only, once) and does not flip to fails>0.
- `[RadOut] path=PS ... rpass=4 iter=4 ...` continues.
- `[UISkin] radar draw ... RT=<camera RT> ...` recurs normally; HUD/radar visible (no stuck RT on work buffer).

### Validation
- `cl /Zs` (VS2022 x86, vcvars32) with project include set from `build/skygfx.vcxproj` (RWSDK37 d3d9 + plugin-sdk + project includes), temp bat/rsp under `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\zs_radiosity3.*`:
  - Result: **EXIT:0**. Output only pre-existing warning: `src\skygfx.h(2): warning C4005: '_CRT_SECURE_NO_WARNINGS'` (macro redefinition). No errors.
- No build/deploy/game launch/taskkill/E:\games writes performed.

Fix type: perf/stability (radiosity ping-pong RT lifetime+restore) | Duration: ~25m (log-evidence diagnosis + scoped repair + cl /Zs + report) | Files: src/render/postfx_radiosity.cpp, docs/reports/perf-radiosity-pingpong.md
