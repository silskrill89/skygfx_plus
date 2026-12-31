# Dedupe / Perf — per-frame receipt floods (00:09 run cut)

**Lane:** Fixer (perf dedupe) · **Write scope:** `src/render/vehiclePipe.cpp`,
`src/render/pipeline_transform.cpp`, `src/render/pipeline_ambient.cpp`, this report only.
**Baseline log:** `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-26_002008.log`
(00:09:20 → 00:14:05, 285.5 s, 73,954 lines, 10,016,345 B).

## Result

Root cause: **every receipt gate was keyed on `RWSRCGLOBAL(renderFrame)` with
300/600-frame gaps intended as ~5 s/~10 s @60 fps — but `renderFrame` advances
~3.5 kHz in this build (~58 per display frame) and resets every ~65,400 (~18 s).**
The 300-frame change gap therefore collapsed to **~86 ms**, the 600-frame summary
to **~170 ms**, and each counter reset underflowed the unsigned gap and re-armed
the gate (13 underflows observed in the banner sequence alone). Measured emission
rates match the broken windows exactly: banner 1333 arms / 285 s ≈ 5.6/s ≈ 1/170 ms;
WheelSpec gap histogram peaks at 300–304 frames = MIN_GAP firing on every change.

Fix: gates are **wall-clock now** (`GetTickCount`, unsigned wrap-safe) with the
spec contract: **first 8/process + tuple-change ≥5 s + 60 s summary**.
One struct change (`vehReceiptGate`) re-bounds all 7 gate instances in
`vehiclePipe.cpp`; `CamSwapLogGate` (same contract, local copy) bounds `[CamSwap]`;
the `[PBR-Ambient] raw` receipt's unwindowed `changed` branch got the same windows.

### Estimated line cut vs the 00:09 run

| Tag | 00:09 lines | Est. after | Δ | Where gated |
|---|---:|---:|---:|---|
| `[VehiclePBR]` (banner + MESH + misc) | 28,190 | ~600 | −27,590 | vehiclePipe.cpp `s_bannerGate`/`s_meshGate`/`s_maskGate` |
| `[CamSwap]` | 14,247 | ~70 | −14,177 | pipeline_transform.cpp `CamSwapLogGate` |
| `[WheelSpec]` | 2,229 | ~65 | −2,164 | vehiclePipe.cpp `s_gate` |
| `[VehLight]` | 2,192 | ~65 | −2,127 | vehiclePipe.cpp `s_lgtGate` |
| `[VehBlack]` | 2,179 | ~65 | −2,114 | vehiclePipe.cpp `s_blkGate` |
| `[PBR-Ambient]` (raw 1,386 + src 26) | 1,412 | ~95 | −1,317 | pipeline_ambient.cpp inline windows (raw only; `src` already 2 s-throttled) |
| `[VehGlass2]` | 155 | ~80 | −75 | vehiclePipe.cpp `s_glass2Gate` + `s_g2oGate` (replaced 2 s throttles) |
| **listed total** | **50,604** | **~1,040** | **≈ −49,560 (−98 %)** | |
| whole run | 73,954 | ~24,400 | ≈ −49,560 (−67 %) | |

Estimate basis: per class ≈ 8 (first) + ~57 (change at ≥5 s over 285 s) + ~4
(60 s heartbeats); `[VehiclePBR]` MESH arms print 8 lines each, banner arms ~6.5.

## Changes by file

### `src/render/vehiclePipe.cpp`
1. `vehReceiptGate` (≈ :2071): `MIN_GAP/SUM_GAP` 300/600 *frames* →
   `MIN_GAP_MS/SUM_GAP_MS` 5000/60000 *ms*; `armed(changed, frame)` →
   `armed(changed)` using `GetTickCount()`. Doc comment rewritten with the
   measured renderFrame rate/reset behaviour. POD `{unsigned int, DWORD}`,
   constant `{0,0}` init at every instance (no dynamic init / guard).
2. All 7 call sites updated to the 1-arg signature
   (`s_gate`, `s_bannerGate`, `s_maskGate`, `s_lgtGate`, `s_blkGate`,
   `s_paintGate`, `s_meshGate`). `frame=` fields in printed receipts still come
   from `RWSRCGLOBAL(renderFrame)` — **formats/fields unchanged**.
3. Stale `~10 s summary` comments → `60 s summary` (6 sites).
4. `[VehGlass2]` probe (≈ :3218): `dbglog_throttle("VehGlass2")` (wall-time only,
   re-printed all run) → `s_glass2Gate` + change tuple
   (tex/surf/glass/light/head/tail/matA/hasA/opacity/zeroA/sphere).
   TAC classify + 6 `GetRenderState` reads stay **inside** the armed branch.
5. `[VehGlass2]` demoted-glass (≈ :4319): `dbglog_throttle("VehGlass2Opaque")`
   → `s_g2oGate` + change tuple (tex/matA/hasA/TAC/blend/shaderAlpha).

### `src/render/pipeline_transform.cpp`
6. New file-scope `CamSwapLogGate` (same contract as `vehReceiptGate`, kept
   local because that struct is another TU's file-scope type).
7. `[CamSwap]` block in `pipeGetComposedTransformMatrix`: transition detector
   `s_lastCurCam` still advances on **every** swap (behaviour of the receipt
   unchanged); only the print is gated on a change tuple
   (caller site, both camera pointers, n/f/type, sceneCam). `formatModuleRva`
   (2 module queries per transition at ~50 Hz) moved **inside** the armed
   branch — provable per-frame work cut. Non-transition path untouched
   (single pointer compare, as before).

### `src/render/pipeline_ambient.cpp`
8. `[PBR-Ambient] raw` receipt (≈ :777): old rule `changed OR ≥1 s` — the raw
   tuple jitters >0.001 every update (0.047/0.043 alternation), so `changed`
   fired per call and the 1 s floor never bound (1,386 lines/285 s). Now:
   first 8 + change ≥5 s + 60 s summary (inline, same numbers as the gate).
   Format and all fields (incl. the duplicated `frozen` group) unchanged.
   `[PBR-Ambient] src` (2 s `dbglog_throttle`, 26 lines) and
   `night ceiling` (event-driven) left as-is — already bounded.

## Receipts kept untouched (per brief)

`[VehRefl]` 55, `[VehGlassRefl]` 54, `[VehAmbient]` 32, `[VehSun]` 232,
`[VehParity]` 8, `[CopTrim]` 8, `[CopPaint]` 696, `[VehBodyAlpha]` 16,
`[Glass]` 16 — not modified. Note: `[VehSun]` (232) and `[CopPaint]` (696) are
the two largest essential tags; their sites are `vehicle_specular.cpp` /
`vehiclePipe.cpp` `vehCopPaintReceipt` (bounded 16/frame + 2 s re-arm by
design) — flagged only, not touched. `[VehPaint]` 31 was already low.

## Out of scope (not edited — recommend to owning lane)

- `[SkyRT]` 175 — `env_probe.cpp` (`sphere.entry/exit` pair per capture),
  `env_capture.cpp`.
- `[MirrorPass]` 230 — `mirrorPass.cpp` (per-call hook/gate lines),
  `mirror_spans.cpp`, `mirror_state.cpp`.
- Post-my-cut top floods for other lanes: `[FlushShieldReapply]` 573,
  `[ShadowState]` 526, `[PostFX]` 453, `[ZState]` 299, `[InteriorSun]` 249,
  `[PipeLights]` 247, `[SunBasis]` 246, `[PostFX-REPORT]` 245.

## Duplicate per-frame work — investigated

| Candidate | Verdict |
|---|---|
| `formatModuleRva` (GetModuleHandleEx+GetModuleFileName) per cam swap | **Fixed** — moved inside armed branch (was ~50/s). |
| VehGlass2 TAC classify + 6 `GetRenderState` | Already inside throttle; kept inside gate — no per-draw regression (tuple compare ≈ cost of the old throttle key check). |
| `GameAmbientThisFrame()` called twice per ambient update (ZeroGuard vs receipt) | **Not redundant as written** — the calls sit in two different functions; the getter is frame-frozen/idempotent (roll/accumulate/same-tick serve). Dedup would need cross-function plumbing; skipped as not provably safe. |
| `pipeGetComposedTransformMatrix` per atomic | View transpose already cached; world matrix is per-atomic by necessity. No provable redundancy. |
| Banner/MESH "per mesh before gate" hypothesis | Disproven — both were gated; the gate's time base was the only defect. |

## Hardening

- All new state: POD with constant initializers (`{0,0}`, `NULL`, `0`) — no
  dynamic init, no guard (`/Zc:threadSafeInit-` rule).
- No heap/COM/SEH additions; `GetTickCount` is kernel32, unsigned subtraction
  is wrap-safe (49.7-day roll).
- Stored pointer tokens (camera/tex) are **compare/print-only — never
  dereferenced after storage**; printed values are read from live objects at
  emission time (same pattern as the pre-existing `s_lastCurCam`).
- `s_logged` counter saturation-guarded in the ambient receipt.

## Validation

- `tasklist gta_sa`: **RUNNING at session start** (PID 12768, 438,984 K);
  exited before the build → quiet window; **0/5 lock retries needed**.
- `python tools/fast_build.py --fastest` → **exit 0** (5.02 s: shaders 96
  up-to-date, MSBuild 4.54 s incremental, deploy OK); confirmation re-run
  **exit 0** (3.31 s, up-to-date). **No errors, no warnings.**
- ASI: `E:\games\gtasa_skygfx_plus\skygfx.asi` — **2,716,672 bytes**
  (pre-build 2,756,608), **mtime 2026-12-26 00:46:42**.
- Compile proof: `vehiclePipe.obj` 00:41:11 ≥ src 00:40:48;
  `pipeline_transform.obj` / `pipeline_ambient.obj` 00:43:22 ≥ srcs
  00:41:37 / 00:42:27 (all three recompiled after final edits; final link
  00:46:42).
- Binary greps on the final ASI — **10 receipt format strings PRESENT**
  (`[CamSwap] %p -> %p`, `[WheelSpec] frame=%u`, `[VehLight] frame=%u`,
  `[VehBlack] frame=%u`, `[PBR-Ambient] raw=`, `[VehiclePBR] === FRAME %u ===`,
  `[VehiclePBR] MESH@frame=%u: glossiness`, `[VehGlass2] frame=%u`,
  `demoted-glass draw tex=`, `[VehiclePBR] vehEnvMask=1 but` — formats
  preserved); **removed throttle keys ABSENT** (`VehGlass2Opaque` gone,
  standalone `VehGlass2` key count 0 — proves the edited vehiclePipe snapshot
  is in the binary). No *new* marker strings by design: no format/field changed.

## Skips

- Runtime re-measure of the cut needs a fresh 00:09-style run (game not
  relaunched in this lane) — estimates above are from gate math + baseline
  gap histograms, not a post-fix log.
- `[SkyRT]` / `[MirrorPass]` / essential-receipt tags: out of write scope.

---
Fix type: perf | Duration: 2026-12-26 00:24 UTC – 2026-12-26 00:49 UTC | Files: src/render/vehiclePipe.cpp, src/render/pipeline_transform.cpp, src/render/pipeline_ambient.cpp, docs/reports/dedupe-perf-receipts.md
