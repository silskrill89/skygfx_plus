# Block-grid mosaic bisect - runsheet (BLOCK-GRID, issue-ranking row 15)

Date: 2026-12-23 · Lane: doc-writer (only this file written)
Project: `C:\Dev\shaisse_hub\skygfx_plus`
Capture under test: `gta_sa_CFXaWDcfPn.jpg`, overlay 06:18:44/45, one run
06:18:45-06:29:10 (`docs/reports/dec-survey-class-map.md:47`).
Run log: `E:\games\gtasa_skygfx_plus\skygfx_dbg_2026-12-23_062625.log`
(1,190,614 lines; session `[SESSION] === skygfx run 2026-12-23 06:14:07 pid=10528`,
build `DrawSMAA-hoist d0886dd+1`; last timestamp 06:19:20.510).
Config read: `E:\games\gtasa_skygfx_plus\skygfx.ini`, mtime 2026-12-23 06:12
(before the 06:14:07 session start).

Tags: [V] verified in log/INI/source, [M] measured pixels, [INF] inference.

Sources read: `docs/reports/issue-ranking.md` §3 and row 15; `docs/reports/baseline-parity-postfx.md` §1;
`docs/plans/next-lanes.md` row 15 and rows 46-47; `docs/artifacts/shot-batch-S10.md:24,41`;
`docs/artifacts/shot-batch-S9.md:24`; `skygfx.ini`; the 06:14:07-06:19:20 log around
06:18:44; `src/render/postfx.cpp`, `src/render/postfx_receipts.cpp`,
`src/core/main_config.cpp` read-only for the receipt/gate anchors.

---

## 0. Answer in one line

**No receipt in the 06:18:44 run carries a tile-resolution or block-size field, and none
shows `1/8` or `16x16` blocks.** `[RadiosityFlush]`, `[Radiosity1]` and `[SSAO]` are
timing-only PERF lines; `[SMAA]`/`[SMAA-DIAG]` print pointers, 1920x1080 buffer sizes and
`searchSteps=16`; no `[Grain]` / `[Grain*]` tag exists in this build. The only radiosity
state receipt is `[PostFX] Radiosity: ff=1 vcs=0 doRad=1 mode=1 int=35 limit=119 passes=2 debug=0`
(no dimensions). The deployed INI has `ssaoEnable=0`, so the fourth-step lever in the
ready bisect is already at its off value - that step is a no-op, not a run.

---

## 1. Receipts actually present around 06:18:44 [V]

Window: nearest `[PF]`, `[PostFX]`, `[SMAA]` and `[PostFX-REPORT]` lines before/after the
06:18:44 frame; log lines are given so they can be re-grepped.

| Tag / message | Nearest lines around 06:18:44 | Fields printed | Block / tile field? |
|---|---|---|---|
| `[PostFX] Radiosity:` | `:1016122` `[06:18:42.067] ... ff=1 vcs=0 doRad=1 mode=1 int=35 limit=119 passes=2 debug=0` (52 lines in the full run) | radiosityEnable (`ff`), vcsTrails, doRadiosity, mode (1 = shader path), intensity, limit, filterPasses, `m_bRadiosityDebug` (`debug`) | **No.** Flags/config/pass counts only; no width/height/tile size. `vcs=0` means `Radiosity_VCS` trails are off; `mode=1` means the shader path (`Radiosity_shader`), not classic. |
| `[RadiosityFlush]` | `:1028736-1028742` `PERF [RadiosityFlush] 0.00 ms` (80,960 lines in the full run) | timing only | **No.** PERF scope only (`postfx.cpp:2149`). |
| `[Radiosity1]` | `:1028745` `PERF [Radiosity1] 0.16 ms` (10,120 lines in the full run) | timing only | **No.** PERF scope only (`postfx.cpp:2702`). |
| `[SMAA]` | `:1016153` `[06:18:42.067] ... Pass3 skipped: motion vectors unavailable (velEnable=1 velTex=00000000 produced=0)`; `:1048801` `[06:18:47.531] ... DrawFinalEffects: entering SMAA (Edge=0CDDB218 Temporal=0CDDB600)` (14,084 lines incl. per-frame `PERF [SMAA]`) | shader pointers, skip reason, `velEnable/velTex/produced` | **No.** `Edge=`/`Temporal=` are pointers, not sizes. |
| `[SMAA-DIAG]` | same 06:18:42.067 block (`:1016123-1016153` region) and init at `:1521` | `PRE-PASS: drawBuf=07E5F0C8(1920x1080) pRFB=07E60B40(1920x1080) RT0=... cam=...`; `Pass0-START`; `Pass0: ... (EdgeMotionDepth=1)`; `Pass1: ... searchSteps=16`; `Pass2: edgeRaster=...`; init `preset=2 thresh=0.100 searchSteps=16 temporal=1` (276 lines in the full run) | **No tile/block field.** The only "16" is `searchSteps=16` (edge search step count, `postfx.cpp:10095,10428`), not a 16x16 cell. The 1920x1080 is the camera-sized buffer, not a 1/8 tile. |
| `[SSAO]` | `:1028721` `PERF [SSAO] 0.00 ms` (10,120 lines in the full run); **all 10,120 lines are PERF** (non-PERF `[SSAO]` hits = 0) | timing only in this run | **No.** SSAO is off; its only source-side size receipt is the stale-target warning `[SSAO] quarter targets %dx%d != camera/4 %dx%d` (`postfx.cpp:7857`, quarter = 1/4 linear, not 1/8, and absent here). |
| `[Grain]` / `[Grain*]` | **0 hits in the log and no such tag in `postfx.cpp`** | - | **No receipt exists.** Grain appears only as `[PF] Lens group in: CA(int=0.120) Grain(int=0.066)` (`:1014035`, 52 lines), init `grain raster=07E60BF0` and `[FX] shaders: ... grain=0FD85540`. `Grain(int=0.066)` is strength, not a block size. The source-side frame line `[FX] Grain enable: intensity=%.3f ps=%p` (`postfx.cpp:5592`) has **0 hits** in this log (shared `fx` throttle tag); do not expect it to flip. |

Supporting state receipts at the same instant:

- `[06:18:41.728] [PostFX] ColourFilter_switch: filter=8 pipeline=0 smaa=1 ssao=0 motionBlur=1` (`:1013828`)
- `[06:18:41.728] [PostFX] RefreshSSAODepthAlias: SSAO depth unavailable (depth hook removed - no INTZ alias) - intzTex=00000000 aliased=0 -> SSAO/SSS consumers disabled` (`:1013829`)
- `[06:18:41.753] [PF] Lens group in: CA(int=0.120) Grain(int=0.066) in=cameraRT out=cameraRT` (`:1014035`)
- `[06:18:44.465] [PostFX-REPORT] frame=8865 filter=8 pipeline=0 pRasFB=07E60B40(2048x2048) camRas=07E5F0C8(1920x1080) gradingPS=0CDDBE98 overridePS=00000000 SSAO=0 smaa=1 normalBuf=0 pipeChain=0 ...` (`:1032048`)

Absent from the whole log: `[Radiosity] m_bRadiosityDebug=... nonzero` (the REPLACE-hazard
receipt at `postfx.cpp:2489`), `[SMAASum]` (the tag named in `next-lanes.md:108`; it does
not exist in `postfx.cpp` or the log), non-PERF `[SSAO]` lines, `fx_grain` pass lines.

Tag/field notes:

- Lead candidate mechanism documented in the tree: `m_bRadiosityDebug` is a game global
  (`0xC402CD`) whose nonzero value flips `VERTEXALPHAENABLE` off in both radiosity
  composite variants and replaces the screen with the downsampled radiosity buffer
  (`postfx.cpp:2485-2490`). The 06:18:42 receipt shows `debug=0`, and the suppress line has
  0 hits; that does not rule out a later frame, so it stays in the per-run grep.
- `shot-batch-S10.md:24` D1 measured the S9/S10 class as axis-aligned translucent cells with
  a base cell of ~12.5 px (edge spacings 12, 17, 37, 63, 100 px) and named the low-res
  hypothesis passes (`DrawFilmGrain`, quarter-res SSAO, `Radiosity_VCS`, SMAA rasters) plus the
  2048x2048 front buffer vs 1920x1080 camera as the amplifier. **No receipt in this log
  reports any of those resolutions as a tile size**; the only 2048-vs-1920 receipt is
  `[PostFX] UpdateFrontBuffer pRasFB=...(2048x2048) camRas=...(1920x1080)` and the report
  line above.

---

## 2. Deployed INI at capture time [V]

`E:\games\gtasa_skygfx_plus\skygfx.ini`, mtime 06:12, loaded by the 06:14:07 session
(`skygfx.ini.bak_edgesmooth_20261223_061220` differs only by the added `edgeSmooth` keys,
so these four values were already in the 06:12 backup):

| Key | Value | INI line | Consumer / gate |
|---|---|---|---|
| `grainEnable` | **1** | `skygfx.ini:134` | `Grain_PS2` returns when 0 (`postfx.cpp:3684-3686`); `DrawFilmGrain` returns when 0 or `grainIntensity<=0` (`postfx.cpp:5573-5580`) |
| `grainFilter` | `PC` | `:135` | PC path calls vanilla `Grain` (`postfx.cpp:3688-3691`); PS2 64x64 field is not active |
| `grainIntensity` | `0.066000` | `:136` | Film-grain pass is ON (default is 0; here nonzero), so `grainEnable=0` suppresses both legacy and film grain |
| `radiosityEnable` | **1** | `:215` | early return in `RadiosityBody` (`postfx.cpp:2441`); the `[PostFX] Radiosity:` receipt is logged only after this gate (`:2457-2459`) |
| `radiosity` | `Shader` | `:212` | selects `Radiosity_shader` when `config->radiosity==1` (`postfx.cpp:2496-2498`) |
| `doRadiosity` | `1` | `:96` | second gate after the `m_bRadiosityDebug` check (`postfx.cpp:2493`) |
| `vcsTrails` | `0` | `:286` | VCS path and `[Radiosity_VCS]` receipts are off (`postfx.cpp:2474-2479`) |
| `radiosityAO` | `1` | `:213` | shader path reads the SSAO buffer when on (`postfx.cpp:2275-2298`); keep constant |
| `ssaoEnable` | **0** | `:239` | already off; `SSAO=0` and `ssao=0` in the 06:18:44 receipts confirm |
| `smaaEnable` | **1** | `:233` | gates `DrawFinalEffects` SMAA block and `PERF_SCOPE("SMAA")` (`postfx.cpp:6569-6579`) |

Also fixed for every variant (do not bisect): `pipeline=PBR` (`:201`), `colorFilter=Modern`
(`:84`), `pipelineOverride=-1` (`:202`), `radiosityFilterPasses=2` (`:216`),
`radiosityIntensity=35` (`:217`), `radiosityRenderPasses=4` (`:218`), `edgeSmooth=1` and
all other lines of the deployed INI. Read sites: `main_config.cpp:1552` (`ssaoEnable`),
`:1569` (`smaaEnable`), `:1600` (`radiosityEnable`), `:1603` (`grainEnable`), `:1474`
(`grainFilter`), `:2107` (`grainIntensity`).

**Result for the ready bisect:** three of the four named keys are live candidates
(`grainEnable=1`, `radiosityEnable=1`, `smaaEnable=1`); `ssaoEnable` is already 0.
`vcsTrails=0` and `radiosity=Shader` means the active radiosity implementation is the
shader path, not classic and not `Radiosity_VCS` (against the three rows in
`baseline-parity-postfx.md` §1).

---

## 3. Variants (single-lever-off, in the required order)

One variant per full game launch (config is read at startup; hooks install at startup).
Change **only** the four keys in the table below; rename/delete `skygfx_dbg.log` before
each run so each log has one variant (same protocol as `corona-master.md` §5). Hold the
same corner/frame as `gta_sa_CFXaWDcfPn.jpg` (the S9/S10 corner), stay there at least
10-15 s so each throttled receipt emits at least once, then save one screenshot and the
log. Do **not** make the runs cumulative: each run changes one key from R0 so exactly one
lever's receipt can flip.

| Run | `grainEnable` | `radiosityEnable` | `ssaoEnable` | `smaaEnable` | What it tests |
|---|---|---|---|---|---|
| **R0** baseline | 1 | 1 | 0 | 1 | Reproduces the capture; records the receipt baseline |
| **R1** | **0** | 1 | 0 | 1 | Grain (legacy `Grain` + film grain) |
| **R2** | 1 | **0** | 0 | 1 | Radiosity shader path |
| **R3** | 1 | 1 | 0 | 1 | **No-op** - identical to R0; see below |
| **R4** | 1 | 1 | 0 | **0** | SMAA |

**R3 note.** `ssaoEnable` is already 0 (`skygfx.ini:239`; `ColourFilter_switch ... ssao=0`;
`[PostFX-REPORT] ... SSAO=0`). Setting it to 0 changes nothing and cannot be the active
carrier for this capture. Do not spend a run on R3; the baseline receipt satisfies it.
(If a control is ever wanted, the useful direction is 0 -> 1, which is not this bisect and
is already known to hit `RefreshSSAODepthAlias: SSAO depth unavailable`.)

Order of execution: R0, then R1, then R2, then R4. Stop at the first run where the mosaic
is absent, subject to the verdict rule in §5. Restore the previous key before starting the
next run (single-lever table), or if you deliberately run only one variant per session,
keep R0's file backed up as instructed.

---

## 4. What to grep per run

Let `LOG` be that run's log. Counts below are baseline (R0) from the full
06:14:07-06:19:20 log and include the logger's INFO + `[SEQ ... ]` duplicate lines; use
zero-vs-nonzero and field values as the signal, not exact counts.

Baseline reference (R0), captured at/around 06:18:44:

| Check | R0 value |
|---|---|
| `[PostFX-REPORT]` tail | `... pRasFB=07E60B40(2048x2048) camRas=07E5F0C8(1920x1080) ... SSAO=0 smaa=1 ...` (`:1032048`) |
| `[PostFX] ColourFilter_switch` tail | `filter=8 pipeline=0 smaa=1 ssao=0 motionBlur=1` (`:1013828`) |
| `[PostFX] Radiosity:` | present; tail `ff=1 vcs=0 doRad=1 mode=1 int=35 limit=119 passes=2 debug=0` (`:1016122`; 52 lines/run) |
| `[Radiosity1]` | 10,120 lines (all `PERF [Radiosity1]`) |
| `[RadiosityFlush]` | 80,960 lines (all `PERF [RadiosityFlush]`) |
| `[SMAA-DIAG]` | 276 lines; `PRE-PASS`, `Pass0/1/2`, `searchSteps=16`, `velocityTex=00000000` |
| `[SMAA]` | 14,084 lines incl. per-frame `PERF [SMAA]`; `DrawFinalEffects: entering SMAA` and `Pass3 skipped` present |
| `[SSAO]` | 10,120 lines, **all** `PERF [SSAO] 0.00 ms`; non-PERF hits 0 |
| `[PF] Lens group in:` | present; `CA(int=0.120) Grain(int=0.066)` (`:1014035`; 52 lines/run) |
| `[FX] Grain enable` | **0** hits (not a usable baseline flip) |
| `[Grain]` / `[Grain*]` | 0 hits (tag does not exist) |
| `[Radiosity] m_bRadiosityDebug` | 0 hits (debug=0 in the receipt) |

Commands:

```bash
# common, every run
grep -a "\[SESSION\]" "$LOG" | head -1
grep -a "skygfx build" "$LOG" | head -1
grep -a "\[PostFX-REPORT\]" "$LOG" | tail -1
grep -a "\[PostFX\] ColourFilter_switch" "$LOG" | tail -1
grep -a "\[PF\] Lens group in:" "$LOG" | tail -1
grep -a "\[PostFX\] Radiosity:" "$LOG" | tail -1
grep -ac "\[PostFX\] Radiosity:" "$LOG"
grep -ac "\[Radiosity1\]" "$LOG"
grep -ac "\[RadiosityFlush\]" "$LOG"
grep -a "\[Radiosity\] m_bRadiosityDebug" "$LOG"
grep -ac "\[SMAA-DIAG\]" "$LOG"
grep -ac "\[SMAA\]" "$LOG"
grep -a "\[SMAA\] DrawFinalEffects" "$LOG" | tail -1
grep -ac "\[SSAO\]" "$LOG"
grep -a "\[SSAO\]" "$LOG" | grep -av "PERF" | head
grep -ac "Grain enable" "$LOG"
grep -ac "fx_grain" "$LOG"
grep -ac "\[Grain" "$LOG"
```

Per-run expectations:

- **R0 (baseline):** the table above. If `smaa=0` or `[PostFX] Radiosity` is already
  absent, R0 is wrong (not restarted / wrong INI); do not interpret later runs.
- **R1 (`grainEnable=0`):** all of the common checks stay the same except any grain-specific
  line that happens to emit. `[PF] Lens group in:` **still prints**
  `Grain(int=0.066)` because `CA(int=0.120)>0` keeps `lensAny` true and the line prints raw
  `config->grainIntensity`, not the gate (`postfx.cpp:6464-6472`). `[FX] Grain enable` and
  `fx_grain` were already 0 at baseline, so their absence is **not** a flip. This lever's
  primary signal is the screenshot; repeat R1 once if it clears (see §5).
- **R2 (`radiosityEnable=0`):** expect `[PostFX] Radiosity:` **0** (baseline `ff=1 ...`),
  `[Radiosity1]` **0** and `[RadiosityFlush]` **0**; `[PostFX] Radiosity` is emitted after
  the `radiosityEnable` return (`postfx.cpp:2441,2457-2459`), so absence is the flip.
  `[SMAA-DIAG]`/`smaa=1`/`SSAO=0` stay. `[Radiosity_VCS]` stays absent in both runs because
  `vcsTrails=0`. If `[PostFX] Radiosity:` is still present, the config did not reload.
- **R3 (`ssaoEnable=0`):** no launch (identical to R0). Confirm from R0 that
  `[PostFX-REPORT]` has `SSAO=0` and `ColourFilter_switch` has `ssao=0`. Continued presence
  of `PERF [SSAO] 0.00 ms` is expected: `PERF_SCOPE("SSAO")` wraps the block unconditionally
  (`postfx.cpp:6139-6153`), and the pass only runs inside the `ssaoEnable && SSAO_Temporal`
  branch.
- **R4 (`smaaEnable=0`):** expect `[SMAA-DIAG]` **0** (baseline 276), `[SMAA]` **0**
  (baseline 14,084 incl. PERF), `[PostFX-REPORT]` tail `... smaa=0`, `ColourFilter_switch`
  tail `smaa=0`; `[PostFX] Radiosity`/`[PF] Lens group` and `SSAO=0` stay. The gate is
  `if(config->smaaEnable)` around both `DrawSMAA` and `PERF_SCOPE("SMAA")`
  (`postfx.cpp:6569-6579`), so all SMAA tags disappear.

---

## 5. Verdict rule and decision table

**Verdict rule.** The carrier is the **first** run where the screenshot at the same corner
shows the mosaic gone **and** that run's matching receipt flips as listed. Screenshot gone
without a receipt flip is a tie: keep the log/screenshot, repeat that run once, and do not
attribute from one signal alone. Receipt flipped without the screenshot changing is also a
tie: continue to the next run and record the stage as "live but not sufficient".

| # | Run and observation | Matching receipt flip | Verdict / next action |
|---|---|---|---|
| 1 | **R1** mosaic gone | None expected: no `[Grain]`/`[Grain*]` tag exists; `[FX] Grain enable` and `fx_grain` were 0 at baseline; `[PF] Lens group` stays and still prints `Grain(int=0.066)` (`postfx.cpp:6464-6472`) | Grain lever is the only variable changed, but receipt evidence is absent. Repeat R1 once. If it clears again, attribute to `grainEnable` (covers both legacy vanilla `Grain` and `DrawFilmGrain`); separate legacy vs film afterwards with `grainIntensity=0` vs `grainFilter=PS2` (not part of this sheet). |
| 2 | **R1** clears, repeat R1 does not (or R0 does not reproduce) | unchanged | Unstable reproduction, not a lever verdict. Re-shoot R0, stay longer, and require a reproducible baseline before continuing. |
| 3 | **R2** mosaic gone | `[PostFX] Radiosity:` 0 (was `ff=1 vcs=0 doRad=1 mode=1 int=35 limit=119 passes=2 debug=0`); `[Radiosity1]` 0 (was 10,120); `[RadiosityFlush]` 0 (was 80,960) | **Radiosity stage, shader path (`mode=1`, `vcs=0`).** Not classic, not VCS trails. Follow up on `Radiosity_shader` (`postfx.cpp:2173-2426`) and its buffers; `debug=0` in baseline argues the `m_bRadiosityDebug` REPLACE hazard is not the active state at 06:18:42, and `[Radiosity] m_bRadiosityDebug` is absent - re-check that line in this run. |
| 4 | **R2** receipts flip as in #3 but mosaic persists | yes, but screenshot unchanged | Radiosity ran but is not the carrier alone. Continue to R4; keep the log for the "live but not sufficient" note. |
| 5 | **R4** mosaic gone (R1/R2 positive) | `[SMAA-DIAG]` 0 (was 276); `[SMAA]` 0 (was 14,084); `[PostFX-REPORT] ... smaa=0`; `ColourFilter_switch ... smaa=0` | **SMAA path** (`DrawSMAA` / `DrawFinalEffects` gate, `postfx.cpp:6569-6579,9999`). Cross-ref `baseline-parity-postfx.md` §1 SMAA row and §2 #5 (previous-frame depth / temporal risks). |
| 6 | **R4** screenshot clears but `[SMAA-DIAG]`/`smaa=1` still present | No flip | Wrong run or config not reloaded; full restart and re-run R4; do not attribute. |
| 7 | **R1, R2, R4 all show the mosaic** (R3 was a no-op) | All matching receipts flipped as expected; `SSAO=0` unchanged | **None of the four named levers alone explains it.** Escalate beyond this sheet: check the explicit amplifier (`pRasFB=...(2048x2048)` vs `camRas=...(1920x1080)`, `[PostFX-REPORT]`; `shot-batch-S10.md:24` D1; `UpdateFrontBuffer` `postfx.cpp:1478-1546`) and the other enabled postfx (`colorFilter=Modern` + tonemap, Bloom, motion blur) plus the separate sampler-addressing DP-4 test (`shadows-master.md`; `shadows-issues.md` DP-4). |
| 8 | **R3** observed same as R0; `SSAO=0` stays 0; `PERF [SSAO]` stays present | No flip expected | SSAO is already off in the deployed INI and cannot be the active carrier. Do not interpret `PERF [SSAO] 0.00 ms` as SSAO running; only `SSAO=0`/`ssao=0` state fields count. |
| 9 | Any run logs `[Radiosity] m_bRadiosityDebug=... nonzero - composite suppressed` | Separate hazard, not one of the four levers | Game global `0xC402CD` nonzero replaces the screen with the downsampled radiosity buffer (`postfx.cpp:2485-2490`); it was 0 in baseline. If it appears, record it as a confound and do not sweep it into the lever verdict. |

If the four-lever sheet stops with all mosaic-positive (row 7), record it as a **negative
result for rows 15 / 46 / 47**: the postfx toggles do not clear this frame with
`ssaoEnable=0` already set, and the remaining candidates are the front-buffer/camera size
mismatch, other Modern postfx, or the sampler-addressing DP-4 mechanism.

---

## 6. Caveats

- The 06:18:44 capture is not in `issue-ranking.md` §4 (the five-frame fold ends at
  05:15:11). `dec-survey-class-map.md:47` places it in the 06:18:45-06:29:10 run, and
  `dec-survey-class-map.md:70` lists it under class E (flat colored squares / giant
  cones), not C (block-grid). The frame is the orchestrator-supplied BLOCK-GRID lead, but
  the class label is not unanimous in the docs; if the mosaic is not reproduced at the
  S9/S10 corner, R0 fails and the lever verdicts are void.
- `next-lanes.md:108` names a `[SMAASum]` receipt; no such tag exists in `postfx.cpp` or
  in the 06:14-06:19 log. Use `[SMAA]`/`[SMAA-DIAG]` and the `smaa=` field of
  `[PostFX-REPORT]` (`postfx_receipts.cpp:324-340`).
- The line numbers in `shot-batch-S9.md` / `shot-batch-S10.md` / `issue-ranking.md`
  (for example `postfx.cpp:1338-1450` for `Radiosity_VCS`) are older than the current
  tree; current anchors are `Radiosity_VCS` at `:1621-1900`, `Radiosity_shader` at
  `:2173-2426`, `RadiosityBody` at `:2435`, `DrawFilmGrain` at `:5573`, `DrawSSAO_Overhaul`
  at `:7797`, `DrawSMAA` at `:9999`. Cite them with that in mind.
- The 06:18:44 frame's nearest receipts are 2.4 s before (radiosity/SMAA, 06:18:42.067)
  and 0.5 s after (`[PostFX-REPORT]`, 06:18:44.465). The per-run hold time of 10-15 s is
  there to guarantee the next receipt block lands inside the run regardless of the
  throttle phase.
- Receipts around 06:18:44 show `mode=1`, `vcs=0`, `SSAO=0`, `debug=0`, `smaa=1`;
  `[PostFX] Radiosity` is the only radiosity state line and has no dimensions. Nothing in
  the log reports a 1/8 or 16x16 tile; any later claim of a specific tile size needs a new
  receipt or pixel measurement, not these logs.

objective | Write the BLOCK-GRID mosaic bisect runsheet from issue-ranking §3, baseline-parity-postfx §1, the 06:18:44 log window and the deployed skygfx.ini | findings: no receipt carries a block/tile-size field (no 1/8, no 16x16); radiosity/SSAO tags are PERF-only, `[Grain]`/`[Grain*]` and `[SMAASum]` do not exist, SMAA's `searchSteps=16` is not a cell size; deployed INI is grainEnable=1, radiosityEnable=1, ssaoEnable=0, smaaEnable=1, so the ssao step is a no-op; R1 grainEnable=0 has no reliable log flip (`[PF] Lens group` stays due to CA + raw grainIntensity), R2 radiosityEnable=0 removes `[PostFX] Radiosity`/`[Radiosity1]`/`[RadiosityFlush]`, R4 smaaEnable=0 removes `[SMAA]`/`[SMAA-DIAG]` and flips `smaa=1->0` | file:line evidence: log `skygfx_dbg_2026-12-23_062625.log:1013828,1014035,1016122,1016153,1028721,1028745,1032048`; `skygfx.ini:134-136,212-218,233,239,286`; `src/render/postfx.cpp:2441,2457-2459,2485-2490,3684-3686,5573-5592,6139-6153,6464-6472,6569-6579,7857`; `src/render/postfx_receipts.cpp:324-340`; docs `issue-ranking.md:126-130`, `baseline-parity-postfx.md:50-53,65-66`, `shot-batch-S10.md:24` | status: runsheet written, no code or INI changed

Fix type: docs | Duration: 17:27-18:22 | Files: docs/reports/blockgrid-bisect-runsheet.md
