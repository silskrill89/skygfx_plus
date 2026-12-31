# LSPD / Taxi Cyan-Trim Fix — Verification

**Date:** 2026-12-25
**Log:** `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (run 2026-12-25 13:09:52, build `DrawSMAA-hoist d0886dd+1`)
**Scope:** verify matte demotion fix for `copcarla92interior128` / `policels92interior128`, confirm cyan/cream trim still visible, and map to owner file:line.

## Verdict

**PARTIAL / INCONCLUSIVE from this log capture.**

- `[CopTrim]` receipt **did fire** — 4 draws logged, all `site=near-white body no-paint-marker`. This confirms the near-white unpainted-trim guard path (`vehicle_specular.cpp`) executed at runtime.
- `[CopPaint]` receipt: **0 lines** in this log. The emergency-vehicle paint-table receipt (`vehiclePipe.cpp:2181`) never fired / was not captured in this run.
- `copcarla92interior128` / `policels92interior128`: **absent** from the log entirely. Only `copcarla92wheel64` appears (texdb classify). Therefore the interior-named matte demotion (envEff=0 for those exact textures) **cannot be directly confirmed** from this capture — no receipt proves those textures drew.

## Evidence

Log matches:

| Line | Timestamp | Receipt |
|------|-----------|---------|
| 1899 | 13:10:23.748 | `[CopTrim] site=near-white body no-paint-marker` |
| 12092 | 13:10:34.983 | `[CopTrim] site=near-white body no-paint-marker` |
| 75554 | 13:11:56.012 | `[CopTrim] site=near-white body no-paint-marker` |
| 108821 | 13:13:59.089 | `[CopTrim] site=near-white body no-paint-marker` |
| 708 | 13:10:02.298 | `texdb: classify 'copcarla92wheel64' surfaceType=166 (Car Wheel)` |

Counts: `CopTrim`=4, `CopPaint`=0, `copcarla92interior128`=0, `policels92interior128`=0.
Log tail shows `[LogVol] capped` — the log was capped at 16 MB, so `[CopPaint]` receipts could have been throttled/rotated out of this window.

## Owner map (code that implements the fix)

| Concern | Location |
|---------|----------|
| Interior-named texture → MATTE demotion (`strstri(texName,"interior")` → SURFACE_CAR_PLASTIC → MATTE) | `src/render/vehiclePipe.cpp:3500-3508` |
| Near-white non-paint body material → `unpaintedBodyTrim`, surfType = MATTE | `src/render/vehiclePipe.cpp:3511-3544` |
| `envEff = 0.0f` for `unpaintedBodyTrim` (the actual matte demotion zeroing) | `src/render/vehiclePipe.cpp:3670` |
| MATTE envEff scaling by row glossiness (interior/trim) | `src/render/vehiclePipe.cpp:3663-3665` |
| `[CopTrim] fix` guard: upload neutral white matCol, specular=0, keep real amb/diff | `src/render/vehicle_specular.cpp:507-535` |
| `[CopTrim]` receipt emit site (`site=near-white body no-paint-marker`) | `src/render/vehicle_specular.cpp:150` |
| `[CopPaint]` receipt helper (0 fired) | `src/render/vehiclePipe.cpp:2181-2257` |
| `[CopTrim]` receipt helper (vehiclePipe variant) | `src/render/vehiclePipe.cpp:2271-2298` |

## Matte demotion effectiveness

- **Unpainted trim (wheel arches/pillars/bezels/bumper):** fix is **effective at the code level and exercised at runtime** — `[CopTrim]` fired 4x and the guard path zeroes specular / uploads neutral matCol; `vehiclePipe.cpp:3670` zeroes `envEff` for `unpaintedBodyTrim`. Cyan/cream trim stays texture-coloured (vanilla white*tex) rather than inheriting clearcoat + IBL sky mirror.
- **Interior-named textures (`...interior128`):** code path exists (`vehiclePipe.cpp:3500-3508` demotes to MATTE; `3663-3665` scales envEff to 0.25·glossiness), but **no runtime receipt proves it for copcarla/policels in this log**. Needs a re-capture with `[CopPaint]`/`[CopTrim]` unfiltered and log cap raised, or a targeted interior receipt.

## Recommended follow-up

1. Raise `LogVol` cap or filter to `[CopPaint]`/`[CopTrim]` so the emergency receipt is not rotated out.
2. Add/verify a receipt on the interior→MATTE branch (currently silent) to confirm `envEff` numeric for `copcarla92interior128`/`policels92interior128`.
3. Visual check: LSPD cruiser + taxi cyan/cream trim renders matte (no sky mirror / blocky street patch).

Fix type: docs | Duration: 2026-12-25T13:19:52Z-2026-12-25T13:22:40Z | Files: docs/reports/angel-cop-trim-verify.md
