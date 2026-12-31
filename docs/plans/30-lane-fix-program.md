# 30-Lane Fix Program — skygfx_plus_expIV

Started 2026-12-19. Orchestrator: SubQ Savant 1.4. All lanes run on
`opencode-go/subq-savant-1.4-free` (user directive: no other model).
Dispatched in waves of 10. Each lane is read-only recon unless marked FIX;
the orchestrator reconciles every writer before final checks.

## Wave A — Regression elimination (diagnose recent breakage)

| # | Lane | Scope | Agent |
|---|------|-------|-------|
| A1 | Working-tree audit | Uncommitted diff: `src/core/main.cpp`, `src/render/envmap.cpp`, `src/render/postfx.cpp`, `shaders/ps/SMAA_Temporal.hlsl`, `shaders/ps/VehiclePBR_Modern.hlsl` (+ CSO freshness). Classify each hunk: fix or regression. | explorer |
| A2 | Last-commit audit | `24d911a` (legacy vehicle parity, glass/env) over `vehiclePipe.cpp`, `buildingPipe.cpp`, `envmap.cpp`, `neoCarpipe.cpp`, `main.cpp` — hunt state leaks and behavior changes. | explorer |
| A3 | Crash forensics | Latest `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` + crash dumps: classify top signatures (0x7F9ECB, 0x7ECABB, 0x7FAD4D...), frequency, callstack evidence. | debugger |
| A4 | SMAA subsystem | `postfx.cpp DrawSMAA`, `SMAA.cpp/h`, `SMAA_Temporal.hlsl`: ghosting, history TTL, pending-init, state restore. | explorer |
| A5 | PostFX chain | Ordering, render-state save/restore, `UpdateFrontBuffer`, `ColourFilter_switch`. | explorer |
| A6 | Envmap/reflections | `envmap.cpp` sphere reflections vs `CarPipe::RenderEnvTex`, coronas, LTM, raster content. | explorer |
| A7 | PBR shader/register audit | `VehiclePBR_Modern.hlsl`, `buildingPBRPS`, `pipeUploadPBR` c22/c23, c24 ambient; CSO vs source hashes. | explorer |
| A8 | DepthHook lifecycle | `depthhook.cpp/h`: Reset vtable[16], INTZ, Suspend/Restore pair balance. | explorer |
| A9 | Lighting/timecycle/tonemap | Ambient unification, pAmbient stabilizer, tonemap toe, sky tint. | explorer |
| A10 | Build health + INI defaults | Run `python tools/fast_build.py`, capture exact command/exit/log. Audit INI defaults in `main.cpp readIniFile`. | tester |

Status 2026-12-20: **Wave A complete** - A1-A11 reports collected and reconciled
by the orchestrator (A4 SMAA probe remains open). Findings are indexed in
`docs/MASTER-TODO.md` §2/§3 and `docs/plans/backlog-100.md`.

## Wave B — Most problematic subsystems (fix)

| # | Lane | Scope |
|---|------|-------|
| B1 | Crash 0x7F9ECB | SMAA Im2D dispatch SEH containment / raster init timing |
| B2 | Crash 0x7ECABB | Normal map attach path / raster early-returns |
| B3 | Crash 0x7FAD4D | Reflection/envmap NULL paths |
| B4 | Vehicle PBR | `vehiclePipe.cpp` correctness, c22/c23 upload discipline |
| B5 | Building PBR | `buildingPipe.cpp` correctness |
| B6 | Legacy pipes | PS2/Xbox/GTAIV/mobile/NEO parity after 24d911a |
| B7 | Water pipe | `waterPipe.cpp` reflections/parallax |
| B8 | Lighting + tonemap | Unify, verify day/night consistency |
| B9 | Depth/velocity/forward+ | Integration + AA interaction |
| B10 | Render state integrity | Save/restore sweep across all callbacks |

Landed so far (2026-12-20, per lane reports): B4/B5/B6/B8/B9/B10-style work -
glass parity (L39), env sky capture (L40), classify gate (L65), normalmap
latch, MSAA latch, water Gerstner (L36). W5 cloud hygiene parity is DONE
(`main.cpp:2537-2567`). Residuals per lane are in `MASTER-TODO.md` §5b.

## Wave C — Hardening + final verify

| # | Lane | Scope |
|---|------|-------|
| C1 | Memory safety | NULL guards, epsilon division guards |
| C2 | Raster/texture lifecycle | Leaks, front-buffer rules |
| C3 | INI robustness | Parsing, defaults, crash-class toggles |
| C4 | Shader NaN guards | SM3.0 NaN→black prevention |
| C5 | Grass/plants | `PC_GrassRenderer`, `PC_PlantsMgr` |
| C6 | Debug menu/diagnostics | `debugmenu_ui.cpp`, `diagnostics.cpp` |
| C7 | crashhandler/VEH | `crashhandler.cpp` probe islands, ContinueSearch |
| C8 | Docs/memory sync | Update memory-bank, serena, changelog |
| C9 | Build+deploy verify | Full rebuild, deploy, launch smoke test |
| C10 | Final regression sweep | Re-run Wave A lanes against fixed tree, RC verdict |

## Rules

- Wave A is read-only recon. No lane edits code.
- Wave B/C lanes get merged/fix agents only after the orchestrator reconciles
  Wave A findings.
- Every lane reports: exact commands run, exit statuses, file:line evidence,
  and a verdict per finding (KEEP / FIX / REVERT).
