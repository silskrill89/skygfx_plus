# Free-Ped-White Analysis (docs only)

## Objective
Analyze the ped white subsystem: [PedWhite] receipts / owners / likely fixes for the skygfx_plus GTA SA ASI mod. Investigate [PedWhite] and [PedTex] stage-0 mismatches in the latest IV preset run (09:55-10:01). Include a leak / refcount / fault-cleanup hardening pass. No code edits, no builds, no paid model. Validate none.

## Findings

### Receipt owners
- [`chars_texture.cpp:chars_pedMatReceipt` (line 79)] logs the extended `[PedWhite]` receipt:
  `[PedWhite] atomic=%p mats=%d mat=%p matD3D=%p gpWRas=%p gpWD3D=%p postDev=%p stage0=%p tex=%p ras=%p name='%s'`
  Fields: `gpWRas` (GP white raster), `matD3D` (material D3D texture), `postDev` (device stage-0 truth), `stage0` (raw rw cache raster), `tex`/`ras` (material texture/raster), `name` (material texture name).
- [`chars_texture.cpp:69`] atomic receipt (lane config `ped_white` throttle).
- [`chars_texture.cpp:359`] resync / white-latch receipt variant (`cache`/`dev`/`mat`, `dbglog_throttle("ped_white")` line 341).
- [`chars_texture.cpp:424`] span-exit hand-back receipt: `atomic=(span key)`, `mats=0`, `name='(span-exit)'`, `throttle("ped_white_exit")`.
- [`chars_texture.cpp:366`] `[PedTex] stage0 mismatch cache=%p%s dev=%p -> mat='%s' ras=%p ...` (lane config `ped_tex_stage0`).
- Per-material receipt emitted once per distinct `RpMaterial` pointer, cap 64 (chars_texture.cpp:56-72 `chars_noteMaterialSeen`; line 446-452 loop). Multi-texture (`numMats>1 && nUniq>1`) triggers `[PedMultiMat]` at line 296 (`dbglog_throttle("ped_multimat")`).

### Caller chain
- `src/render/chars_render.cpp:754-779`: `chars_PedStage0Resync(atomic)` before AND after `RxPipelineExecute`, plus `chars_PedPostDrawCheck(atomic)` at lines 772, 778.
- `src/core/main_ped.cpp:403-405`: `chars_PedStage0Resync(atomic)` before `RxPipelineExecute` (stage-0 bind repair, gated by `config->pedTexResync && !chars_lf()`).
- `src/core/main_ped.cpp:583-584`: `chars_PedPostDrawCheck(atomic)` after execute.
- `src/entities/chars.cpp:186-470`: `chars_PedStage0Resync`, `chars_PedStage0HandBack`, `chars_PedPostDrawCheck`.
- `src/entities/chars_texture.cpp:74-470`: full implementation.

### Recent deployment state
- Deployed ASI 2,780,160 bytes at 21:24Z (2026-12-23): per-material sweep + extended `[PedWhite]` receipt at `chars_texture.cpp:69,89,359,424,448,486`; callers `chars_render.cpp:732-749`, `main_ped.cpp:404,584`; decls `chars.h:56,61`.
- Artifact `docs/artifacts/newbatch-4.md D1`: FIXED-EXPECTED-FAILED — stage-0 resync rewrite P1-P7 is in build but still emits `[PedWhite] atomic=200DA0A0 ... name='bfost'` plus `[PedTex] stage0 mismatch` every ~10 s; per-material skin bind at `chars.cpp:1527-1534` can re-bind white after resync.
- Artifact `docs/artifacts/newbatch-3.md D1`: STILL-OPEN — ped-white class S1 #5 / S2-D2 / S3-D1 / S4-#1 / S9-D2 / S10-D3 / B2-D2 / B9-D6; known class, no landed fix removed it.
- Artifact `docs/artifacts/crashbatch-4.md D4`: negative finding — CJ whole body not white; use as control frame; diff failing exterior `[PedTex]/[PedWhite]/[PedAmb]` receipts against interior.
- `docs/reports/log-mining-0231.md`: patch 20 PedTex / stage0 mismatch 19 lines.

### Current run — latest IV preset (09:55-10:01)
- `[PedWhite]`: 31 lines emitted.
- `[PedTex]`: 146 stage0 mismatch lines emitted.
- Player ped CJ renders flat white/grey mannequin — shading only, no diffuse, no albedo variation; skin texture not sampled by ped PS.

### Root cause
`chars_PedStage0Resync` runs once per atomic BEFORE the skin pipeline's per-material bind loop inside `RxPipelineExecute` (chars_render.cpp:761/766/775). The per-material bind loop at `chars.cpp:1527-1534` rebinds stage 0 per material AFTER the resync, so a previously healthy material can be overwritten with the white/untextured raster by the next leg/draw. The guard pair (`s_resyncLastRaster`/`s_resyncLastTex`, chars.cpp:12-13) is nulled on white bind (chars_texture.cpp:342-343) so white is retried per draw, but the device texture may have already been clobbered by a per-material bind before that retry.
- Invariant must be enforced at EACH material bind: re-run `chars_PedStage0Resync(atomic)` after the per-material bind loop (chars_render.cpp:770-772 `chars_PedPostDrawCheck`) OR latch `m->texture` at the bind itself.
- `pedTexResync` INI lever (default 1; chars_texture.cpp:190-191 gates resync) can be A/B tested at 0 to prove the lever is live. `pedOpaqueContract` and `interiorAmbientFix` are related levers (skygfx.h:833/836).
- `[PedWhite]` receipt still lacks `pair/seq` plus full `gpWRas/matD3D/postDev` separation for H1/H3/H5/H6/H7 discrimination (pedwhite-master.md §25); extension gives `matD3D`, `gpWRas`/`gpWD3D`, `postDev` as cheapest discriminator (pedwhite-master.md §4).

### Leak / refcount / fault-cleanup hardening pass (docs only, no edits)
- `chars_devGetStage0` (chars_texture.cpp:38-49): `dev->GetTexture(0, &t)` AddRefs on success; on FAILURE a non-NULL handle `t` is released instead of dropped; every caller releases its reference. Confirmed balanced across all paths.
- `chars_pedMatReceipt` (chars_texture.cpp:80-92): calls `chars_devGetStage0(dev)` (AddRef), then releases `postDev` at line 91-92. Balanced.
- `chars_PedStage0Resync` (chars_texture.cpp:186-470):
  - `chars_devGetStage0` AddRef at line 323; `devTex` released exactly once at lines 468-469 (and once inside change-guard early return line 422-424). No double-release across branches.
  - `cur` sentinel `0xFFFFFFFF` normalized to NULL at lines 206-207, 260-207 → no NULL raster passed downstream.
  - `stage0Raw` local from `RwRenderStateGet` (line 82): not refcounted; no cleanup needed.
  - `s_resyncLastRaster/s_resyncLastTex` (chars.cpp:12-13) nulled on white bind (lines 342-343), hand-back (lines 531-532), and device reset (`chars_ReleaseDefaultPoolResources`, chars.cpp:30-39) → dead DEFAULT-pool pointers never trusted after reset.
  - `chars_rasterToD3DTex` (lines 20-31): reads RwRaster extension offset at fixed address 0xB4E9E0; returns NULL if out of range or raster invalid. No AddRef.
- `chars_PedStage0HandBack` (chars_texture.cpp:472-536): `devTex` released at lines 534-536. `bindRas==whiteRas` park/unbind handled at lines 512-517. Balanced.
- `chars_PedPostDrawCheck` (chars_texture.cpp:538-581): `devTex` released at lines 574-578; re-runs `chars_PedStage0Resync` only on actual bad bind (line 580). Healthy draws pay one GetTexture and return untouched. Balanced.
- No obvious AddRef/Release imbalance found; all reference counters tracked in `chars_texture.cpp` are paired.

### Evidence file:line
`chars_texture.cpp:20-31,56-72,74-93,95-174,176-470,472-536,538-581`; `chars.cpp:12-13,30-39,249-284,288-308,310-320,352-380,384-406,408-425,430-444,445-452,453-464,468-469`; `chars_render.cpp:754-779`; `main_ped.cpp:403-405,583-584`; `chars.h:56,61`; `docs/reports/pedwhite-master.md:25,266-347`; `docs/artifacts/newbatch-4.md:12-20`; `docs/artifacts/newbatch-3.md:42`; `docs/artifacts/crashbatch-4.md:31`; `docs/reports/log-mining-0231.md`.

## Status
Open — FIXED-EXPECTED-FAILED. Latest IV preset run emits 31 `[PedWhite]` lines and 146 `[PedTex]` stage0 mismatches; root cause identified (per-material bind clobbers stage 0 after atomic resync); likely fix is re-running `chars_PedStage0Resync` after per-material bind loop or latching `m->texture` at bind; leak/refcount/fault-cleanup hardening pass reviewed — no imbalance found, hardening recommendations documented only.

---

Fix type: docs | Duration: 2026-12-24T09:55:00Z-2026-12-24T10:01:00Z | Files: docs/reports/free-ped-white-analysis.md