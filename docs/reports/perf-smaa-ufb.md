# Perf: SMAA + Frontbuffer Copies (#5/#6)

**Lane:** perf-smaa-ufb (builder, MiMo v2.6 Pro)  
**Budget:** small / no-build / no-config / no-game.  
**Scope (only):** `src/render/postfx_smaa_pass.cpp`, `src/render/postfx_finaleffects.cpp`, `src/render/postfx_frontbuffer.cpp`, `src/render/postfx_fx_post.cpp`, `src/render/postfx_ivgrade_draw.cpp`, `src/render/postfx_colourfilter_switch.cpp` (+ this report). No `postfx_atmos.cpp` edits.

## A. SMAA (#5)

- `src/render/postfx_smaa_pass.cpp:299-308` — early pause/menu-only return before scene copy + passes. Uses existing helper `IsGameInMenuOrPaused()` but excludes cutscene (`!PostFxCutsceneActive()`), so cutscene keeps SMAA. Placed before `SmaaStateGuard` (no raw state touched on skip). Invalidates `g_smaaHistoryValid` so resume seeds cleanly; throttled `[SMAA] SKIP: paused/menu` receipt kept.
- `src/render/postfx_smaa_pass.cpp:881-906` — history-save copy now runs only when `temporalRan == true`. Temporal-skipped/spatial-fallback frames no longer do the full-res `RenderFast` history copy; history is invalidated instead (same end state as before, minus the wasted copy).
- `src/render/postfx_smaa_pass.cpp:41-90` — `SmaaStateGuard` reduced to save/restore only sampler states SMAA actually modifies: stages 1..4 x {ADDRESSU, ADDRESSV, MINFILTER, MAGFILTER} (MIPFILTER removed; never raw-written by SMAA passes). Scissor enable+rect restore unchanged.

**Not changed:** no new config keys; no cutscene gate; look unchanged when active; existing SMAA/temporal receipts preserved.

## B. Frontbuffer copies (#6)

- `src/render/postfx_fx_post.cpp:197-199`, `:241-243` — removed internal `UpdateFrontBuffer()` calls inside `DrawChromaticAberration()` and `DrawFilmGrain()` (named by plan: `postfx_fx_post.cpp:197,241`). Caller owns sync.
- `src/render/postfx_colourfilter_switch.cpp:387-409` (bypass lens group) and `:493-517` (main lens group) — restructured CA+Grain: one UFB before first pass; intermediate UFB only when grain follows CA (needed because grain samples FB s0 and must see CA output); **no trailing UFB** (downstream/IVGrade/final sync on demand; coalescing covers). This removes the redundant internal+trailing copies.
- `src/render/postfx_ivgrade_draw.cpp:279-320` — IVGrade now samples the already-synced padded front buffer directly (content-region UV quad, same tex-space math as old screen-sized copy) and writes camera directly. Removes the private `camRas -> s_ivGradeRas` EndUpdate/PushContext/RenderFast/BeginUpdate copy+flip. Keeps final UFB so motion blur/height fog/god rays/SSS see graded frame. `s_ivGradeRas/W/H` globals remain unused (declared elsewhere, out of scope) and stay NULL-safe for existing reset code.
- `src/render/postfx_finaleffects.cpp:~215` — removed redundant trailing UFB after YCbCr filter (no downstream FB reader in frame; next frame's `UFB_BeginWindow` bumps gen). Dirty already marked by YCbCr render.
- `src/render/postfx_colourfilter_switch.cpp` (bypass path, before SSS) — added explicit `UpdateFrontBuffer()` before SSS because lens group no longer does trailing UFB; preserves SSS input contract.
- `src/render/postfx_frontbuffer.cpp` — no logic change (window/coalescing/receipt already correct; `[PostFX] UpdateFrontBuffer: N copies, M coalesced (last window)` intact).

**Fusion constraint (scope):** true single-shader CA+Grain fusion (one draw) requires a combined shader/resource/CSO, which is out of scope (no shader/resource files allowed). Achieved the copy reduction mechanically: removed the two named internal UFBs, removed trailing lens-group UFBs, and kept only the necessary CA->Grain intermediate sync when both are active. Visual order preserved (CA then grain).

## Expected impact (est.)

- SMAA pause/menu skip: saves scene copy + Pass0-2 + history save on paused/menu frames (up to ~1.5-3 ms/frame on pause; log-confirmed case). Active gameplay: history-copy skip on temporal-skipped frames saves ~0.1-0.3 ms when it happens; sampler guard saves small CPU/driver overhead (16 GETs/SETs vs 20).
- UFB: removes 1 real copy when one lens pass active, 1 real copy when both active (trailing lens UFB) + 1 real copy from IVGrade private-copy path in normal synced case (initial IVGrade UFB coalesces) = **~2 copies/frame typical** (target 8 -> ~5-6 real, depends on active passes/cutscene). Expected **~0.3-0.8 ms** GPU/bandwidth+flip overhead reduction at 1080p.

## Risks

- **SMAA resume ghosting:** history invalidated on pause/menu skip; first resumed temporal frame falls back to `blendStrength=1.0` (all current) path when history invalid — existing behavior.
- **SMAA MIPFILTER:** no longer restored for stages 1-4; SMAA never sets MIPFILTER and fullscreen RT samplers are not mip-dependent, but RW could in theory leave non-default MIP on those stages. Low risk.
- **IVGrade UV mapping:** content-region quad must match padded FB layout; wrong UVs would reintroduce black band or shift vignette. Guarded by existing screen-size guard and FB null/size checks.
- **Lens group no trailing UFB:** downstream consumers must sync on demand. IVGrade now calls UFB (coalesces when synced); SSS in both paths has explicit UFB before read; motion blur/height fog/god rays read FB and have their own sync expectations — main path still has `UpdateFrontBuffer()` at line ~549 before SSS/motion-blur/height-fog/godrays tail. Bypass path now has explicit UFB before SSS.
- **Cutscene:** SMAA early return explicitly excludes cutscene (`PostFxCutsceneActive()` false required) — cutscene keeps SMAA.

## Validation

- `cl /Zs` (VS2022 Enterprise x86, `vcvars32`) attempted on `src/render/postfx_smaa_pass.cpp` and `src/render/postfx_ivgrade_draw.cpp` via temp bat under `C:\Users\aaaaaaaaa\AppData\Local\Temp\opencode\cl_check2.bat`; **blocked by standalone include-path setup** (`rwcore.h` / `resource.h` not on ad-hoc include list) before project syntax. No build/run performed.
- Static checks: brace balance 0 for all 5 edited files; paren balance 0 for 4/5 (fx_post shows -3 under naive raw count, unchanged by this edit; no paren tokens added/removed).
- Diff scope confirmed to only named files + report (no config/INI/menu/preset, no postfx_atmos.cpp).

## Evidence / anchors

- SMAA pause gate: `postfx_smaa_pass.cpp:299-308`
- SMAA history copy gate: `postfx_smaa_pass.cpp:881-906`
- SMAA guard reduction: `postfx_smaa_pass.cpp:41-90`
- CA internal UFB removed: `postfx_fx_post.cpp:197-199`
- Grain internal UFB removed: `postfx_fx_post.cpp:241-243`
- Lens groups restructured: `postfx_colourfilter_switch.cpp:387-409`, `:493-517`
- IVGrade FB-sample path: `postfx_ivgrade_draw.cpp:279-320`
- YCbCr trailing UFB removed: `postfx_finaleffects.cpp` (YCbCr block end)

Fix type: perf (SMAA pause/temporal-copy guard + UFB copy reduction) | Duration: ~session | Files: 5 src + 1 report
