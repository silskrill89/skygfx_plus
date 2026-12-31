# Cutscene PostFX PERF Ranking

Source: every `skygfx_dbg*.log` in `E:\games\gtasa_skygfx_plus` (12 logs with data, ~1.5 GB) plus `gta_sa_d3d9.log`.
Question answered: in the Tenpenny cutscene captures (9-12 FPS) versus open world (95-140 FPS), which instrumented passes cost what?

## Headline

| Metric | Value |
|---|---|
| PERF lines scanned | 1,565,046 |
| PERF lines inside cutscenes | 881,600 |
| Cutscene frames analysed (unique per session, summed) | **161,076** |
| Frames that actually executed the postfx pass set | ~97,955 |
| Total measured postfx time in cutscenes | **768.00 ms** |
| Average per cutscene frame | **0.0048 ms** |
| Worst single cutscene frame (sum of passes) | **17.81 ms** |

The measured postfx cost cannot explain 9-12 FPS: at 10 FPS a frame is ~100 ms, and the average cutscene frame measures 0.005 ms of instrumented postfx. The time is being spent outside the PERF scopes (see "What this table does not measure").

## Per-pass totals (cutscene-attributed)

| Pass | Calls | Total ms | Avg ms | Max ms | Share % |
|---|---:|---:|---:|---:|---:|
| Bloom | 97,955 | 737.73 | 0.0075 | 17.81 | 96.06 |
| Velocity | 97,958 | 16.38 | 0.0002 | 0.33 | 2.13 |
| SSAO | 97,956 | 4.82 | 0.00005 | 0.55 | 0.63 |
| IVGrade | 97,955 | 4.62 | 0.00005 | 0.22 | 0.60 |
| GodRays | 97,955 | 2.04 | 0.00002 | 0.16 | 0.27 |
| HeightFog | 97,955 | 1.17 | 0.00001 | 0.21 | 0.15 |
| CopyDepth | 97,956 | 0.89 | 0.00001 | 0.12 | 0.12 |
| MotionBlur | 97,955 | 0.31 | 0.000003 | 0.06 | 0.04 |
| CopyNormal | 97,955 | 0.04 | 0.0000004 | 0.02 | 0.01 |

Share is of the 768.00 ms measured total, not of frame time.

## Top 10 by total ms

Only nine pass names exist in the logs (the instrumented set is `NormalBuf, Velocity, SSAO, CopyDepth, CopyNormal, PipeChain, Bloom, IVGrade, MotionBlur, HeightFog, GodRays`; NormalBuf and PipeChain never appear because `normalBufferEnable=0` and `pipeChainEnable=0` in these sessions).

1. **Bloom - 737.73 ms** (96.06%)
2. **Velocity - 16.38 ms** (2.13%)
3. **SSAO - 4.82 ms** (0.63%)
4. **IVGrade - 4.62 ms** (0.60%)
5. **GodRays - 2.04 ms** (0.27%)
6. HeightFog - 1.17 ms (0.15%)
7. CopyDepth - 0.89 ms (0.12%)
8. MotionBlur - 0.31 ms (0.04%)
9. CopyNormal - 0.04 ms (0.01%)

## Per-file cutscene totals

| Log | Cutscene frames | Total ms | Avg ms/frame | Max frame ms |
|---|---:|---:|---:|---:|
| skygfx_dbg_2026-12-22_030024.log | 24,836 | 169.18 | 0.0068 | 17.81 |
| skygfx_dbg_2026-12-22_031309.log | 22,736 | 23.46 | 0.0010 | 13.27 |
| skygfx_dbg_2026-12-22_031805.log | 14,610 | 17.46 | 0.0012 | 16.23 |
| skygfx_dbg_2026-12-22_032709.log | 22,623 | 44.33 | 0.0020 | 13.67 |
| skygfx_dbg_2026-12-22_035558.log | 19,076 | 15.27 | 0.0008 | 14.34 |
| skygfx_dbg_2026-12-22_051407.log | 18,091 | 72.61 | 0.0040 | 15.85 |
| skygfx_dbg_2026-12-22_112645.log | 6,975 | 209.28 | 0.0300 | 14.21 |
| skygfx_dbg_2026-12-23_004315.log | 12,995 | 118.41 | 0.0091 | 17.42 |
| skygfx_dbg_2026-12-23_005040.log | 18,385 | 95.54 | 0.0052 | 14.70 |
| skygfx_dbg_2026-12-23_020418.log | 749 | 2.46 | 0.0033 | 0.08 |

Logs with no cutscene-attributed PERF data: `skygfx_dbg.log`, `skygfx_dbg_2026-12-22_035628.log`, `skygfx_dbg_2026-12-23_014037.log`, `skygfx_new_dbg.log`, `skygfx_CURRENT_BACKUP_dbg.log`. `gta_sa_d3d9.log` is a DXVK log (GTX 1070, DXVK 3.0.2) with zero PERF lines.

## Flags: cost disproportionate to visual value

1. **Bloom - the only real hitch, and it has zero visual value in cutscenes.** 9 calls (exactly one per capture session) exceed 2 ms: 13.24-17.81 ms each, together 137.5 ms of the 737.7 ms. The other 97,946 calls average 0.0061 ms. Bloom is skipped during cutscenes by `IsGameInMenuOrPaused()` (`postfx.cpp:5705`, guard at `postfx.cpp:1207-1209` includes `CCutsceneMgr__ms_running`), so the pass draws nothing there. In the one log where the spike's neighbourhood is inspectable, the spike is preceded by shader/RT creation inside the Bloom scope (`makePS(...)`, `[FX][res] bloom_mip created 960x540 ...` immediately before `PERF [Bloom] 15.31 ms`), i.e. a per-session resource-creation hitch rather than recurring per-frame cost. In a cutscene capture that hitch lands on a cutscene frame.
2. **Velocity - 16.38 ms, the second-largest total, all wasted in cutscenes.** It is consumer-gated and cutscene-skipped (`postfx_temporal.cpp:348`). Max 0.33 ms, so no single hitch, just scope overhead accumulated over 97,958 calls.
3. **SSAO - 4.82 ms with the body skipped.** `DrawSSAO_Overhaul` returns on `IsGameInMenuOrPaused()` (`postfx.cpp:8205`); in cutscenes only `RefreshSSAODepthAlias()` runs. No visual value. (Also `ssaoEnable=0` in the shipped ini.)
4. **IVGrade / GodRays / HeightFog / MotionBlur** are all cutscene-skipped (`postfx.cpp:4706`, `11464`, `11217`, motion-blur gate) and together are 8.1 ms - noise. No action needed.
5. **CopyDepth / CopyNormal are NOT disproportionate** despite being full-res history copies: both are consumer-gated (`DepthHistoryHasConsumer` at `postfx_temporal.cpp:157`, `SSAOHistoryHasConsumer` at `postfx_temporal.cpp:293`), so with SSAO/pipe chain off they cost the guard only (0.89 / 0.04 ms).
6. **No shadow or env pass exists in the logs.** If a shadow/env pass is suspected of running in cutscenes, it is not PERF-instrumented; nothing in the captured data can attribute cost to it.
7. **postfxDumpDebug readbacks - real, bounded, and pure debug cost.** 13 leftover `skygfx_dump_*.bmp` files at 6,220,854 bytes each (1920x1080, 24-bit) prove dumps ran (Dec 22 01:29 session; current ini has `postfxDumpDebug=0`). `DumpRasterToBMP` (`postfx.cpp:609`) does a full `GetRenderTargetData` pipeline stall plus a 6.2 MB disk write, capped at the first 5 postfx frames per session but called ~4x per frame (scene_cam, after_filter, fb_after_copy...): up to ~20 stalls and ~124 MB of BMP writes at session start. With `postfxDumpDebug=1` the cutscene-only receipts also add readbacks inside PERF scopes: `FxBloomInfoReceipt` does a 64x64 RT0 readback every 2 s during cutscenes *inside* `PERF [Bloom]` (`postfx.cpp:6281-6296`), plus `PostFX_ShadowLumaReceipt` and `PostFX_ProbeCameraRaster`. Never capture performance data with `postfxDumpDebug=1`; if dumps are needed, downscale or dump fewer tags.
8. **Full-res passes that could be cheaper** - the ones that run at camera resolution (HeightFog, GodRays, IVGrade, MotionBlur, CopyDepth, CopyNormal, Bloom composite) are all near-zero in cutscenes, so the only clear "could be smaller" item is the 6.2 MB full-res BMP dump (above), and Bloom's composite (full-res additive draw over a half-res pyramid) is the one pass whose visible content is already half-res.

## What this table does not measure

- **CPU-side timing only.** `PerfTimer` (`skygfx.h:87-93`) is a QPC wall-clock around the call. Under DXVK (async submission) a GPU-heavy pass can report ~0 ms because nothing stalls the CPU. Absence of cost here is not proof of cheapness.
- **Uninstrumented work:** the colour filter and the Modern tonemap (which *does* run in cutscenes - `[Tonemap] TC ... cutscene=1` lines), SMAA, chromatic aberration, film grain, SSS blur, and every `UpdateFrontBuffer` copy (the logs show "7 copies, 4 coalesced" per filter switch). The 9-12 FPS cutscene drop must be found there, in scene/skinning work, or on the GPU - not in the PERF table.
- **Cutscene attribution is approximate.** `[Tonemap] TC` prints only every 3,600 tonemap calls (`postfx.cpp:3478`) and is the main source of the `cutscene=` flag (60 markers across 1.5 GB, also from SunGlare/BloomInfo/WhiteFrame when present). Attribution uses the most recent marker in file order; boundaries can be off by up to ~3,600 frames. SEQ-tagged copies of long lines are truncated at 200 chars, so only the raw timestamped lines carry `cutscene=`.
- **Frame numbers reset per session**, so 161,076 is the sum of unique frames per file, not a global set.
- **Repeated captures are counted repeatedly** - every PERF line was aggregated as requested, and the same cutscene was captured in several sessions.
- **Log rotation:** between an earlier scan and this aggregation the live `skygfx_dbg.log` was overwritten and `skygfx_dbg_2026-12-22_022503.log` disappeared (the earlier scan saw 4,311 PERF lines in the live log and 21,424 in 022503; 022503 had no Tonemap lines). Only files present at aggregation time are covered.
