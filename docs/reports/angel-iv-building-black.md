# IV Building-Black Audit — Log Verification

- Log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (145,576 lines, 16,785,549 bytes, mtime 2026-12-25 13:16)
- Run context: `[PostFX] CF-SRC: effective pipeline=4 override=-1 bp=2 vp=9 colorFilter=7 ivGradeEnable=1` (log:1108, 13:10:11.964) — `PIPELINE_GTAIV`, building pipe = `BUILDING_GTAIV(2)`.
- Verdict: **no true black buildings in this run.** All 189 `[BldBlack]` receipts are
  probe-sampled liveness lines (`probe=1`, `verdict=unknown`), and every provable
  black counter is 0.

## Receipt counts (whole log)

| Receipt | Count | Meaning |
|---|---|---|
| `[BldBlack]` | 189 | 182 `pipe=iv` + 7 `pipe=interior`, time span 13:10:11 → 13:16:07 |
| `[BldBlackSum]` | 353 | final block: `iv n=182 … unknown=182`, `interior n=7 … unknown=7` |
| `[BldBlack] probe=0` | **0** | no line came from a fired black test |
| `[BldTex]` | 74 | per-distinct-texture identity receipt |
| `[BldPbrTex]` / `[BldSplat]` / `[BldTAC]` / `[BldPS]` | **0 / 0 / 0 / 0** | not reachable in this pipeline |
| `[BldBlack] pipe=sphere` | 0 | spheremap pass never drew |

Final counters (log:145240-145241, 13:16:07.446):
`material-zero=0  no-texture=0  ambient-zero=0  black-tex=0  unknown=182` (iv) and
`unknown=7` (interior). `n` totals equal the line count (182 + 7 = 189) — no line
was dropped or double-counted.

## 1. All receipts are probe=1 — confirmed

`bldLegacyReceipt` picks `logLine = probe` first and only falls back to the
black-test path when the probe budget is exhausted (`src/render/bld_receipts.cpp:1244-1256`).
`probe` is the liveness budget: first 4 per pipe per process, then one per throttle
window via `dbglog_throttle(s_bldRcptProbeTag[pipeId])`
(`src/render/bld_receipts.cpp:1150-1169`). So `probe=1` means "scheduled sample",
not "black draw". Zero `probe=0` lines exist in the 145k-line log, i.e. neither
`bldBlackReason(...) != NULL` nor the `effAmb/effDiff <= 1e-4` fallback
(`bld_receipts.cpp:1246-1248`) nor the VS-floor trigger
(`bld_receipts.cpp:1250-1254`) ever fired on any draw in the session.

## 2. verdict=unknown is structural for this pipe — confirmed

`bldBlackVerdict` (`src/render/bld_receipts.cpp:1021-1053`) returns
`BLD_BLACK_BLACK_TEX` only when `tac == TAC_OPAQUE` (line 1051). The GTAIV/PS2
callback passes `tac = -1` (no texture-alpha classifier on that route), and all 189
lines carry `tac=-1`. The remaining buckets are checked first and never matched:
`no-texture` needs `effTex == NULL || effD3dValid == false` — 0 lines with
`d3d=00000000` or `tex='(none)'`; `material-zero` needs `matLum < 1e-3` — 0 lines
with `matCol=0,0,0*`; `ambient-zero` needs uploaded ambient lum < 0.01 — 0 lines
with `c4=(0.0000,0.0000,0.0000)`. So `unknown` carries information only through
these negative tests, which all pass.

Sample of observed healthy inputs (log:144189, `lodconcbigb256128`):
`matCol=255,255,255,130 c4=(0.3491,0.3285,0.3164) rawAmb=… same tcAmb=(0.048,0.021,0.021)
floored=0 vsLum=0.4889..1.0000 n=77 dn=(1.00,0.00) tac=-1 … zw(rw=1 dev=1) blend(dev=0 src=5 dst=6)`.
i.e. white material, non-zero floor, non-zero VS colour, depth-write on, opaque blend.

## 3. Rolling receipts [BldPbrTex], [BldSplat], [BldTAC], [BldPS]

All four are absent from the whole log (0 occurrences). This is expected, not a
failure, and each has a distinct owner/gate:

- `[BldPbrTex]` — emitted only from the PBR building callback
  (`src/render/buildingPipe.cpp:4277`, `:4295`). This run's building pipe is
  `BUILDING_GTAIV(2)` (`bp=2`), so the PBR callback never runs.
- `[BldTAC]` — same callback, alpha-test override path
  (`src/render/buildingPipe.cpp:4574`, `:4588`); same reason.
- `[BldSplat]` — terrain splat PS selection, called while building the variant row
  (`src/render/bld_variants.cpp:218`); only reached by the PBR/splat terrain path.
- `[BldPS]` — `bldPSProbe` is gated on `postfxDumpDebug`
  (`src/render/buildingPipe.cpp:2170`, `:4646`); the sphere one-shot
  `bldPSProbeSphere` (`bld_receipts.cpp:721`, called at
  `buildingPipe.cpp:2985`) is independent of that flag but only runs after
  `sphereVsOk && stage0Ok && bldDrawPSOk(spherePS,…)` — i.e. a real sphere draw.
  Zero `pipe=sphere` `[BldBlack]` lines confirm the spheremap pass never drew, so
  the lack of `[BldPS]` is consistent (nothing was rendered to probe).

## 4. Does any true black building exist?

**No, on this run's evidence.** Three independent gates agree:
1. counters: `material-zero=0 no-texture=0 ambient-zero=0 black-tex=0` (final block);
2. no non-probe receipt anywhere (`probe=0` count 0);
3. sampled inputs healthy on all sub-checks of `bldBlackVerdict`.

Caveat (not a defect): the `black-tex` bucket is *unreachable* on the `iv`/legacy
route because `tac=-1` — a genuinely black *texture* with a healthy material and
ambient would still print `verdict=unknown`. That case can only be caught by the
`bldBlackReason`/VS-floor fallback (`probe=0` line, `bld_receipts.cpp:1246-1254`),
which never fired here. So "no black buildings" is proven for material-zero,
no-texture and ambient-zero; texture-black remains unprovable on this pipe by design.

## 5. Owner map (file:line)

| Concern | Owner |
|---|---|
| `[BldBlack]` emission + `probe=` field | `src/render/bld_receipts.cpp:1301-1331` |
| probe budget / per-pipe throttle | `src/render/bld_receipts.cpp:1150-1169` |
| logLine decision (`probe` vs black test) | `src/render/bld_receipts.cpp:1244-1256` |
| verdict classifier | `src/render/bld_receipts.cpp:1021-1053` |
| verdict counters / `[BldBlackSum]` | `src/render/bld_receipts.cpp:1057-1112` |
| `probe=1` header semantics | `src/render/bld_receipts.h:62-79` |
| iv (PS2+GTAIV swap) receipt call | `src/render/buildingPipe.cpp:2121-2133` |
| sphere receipt + `[BldPS]` call | `src/render/buildingPipe.cpp:2931-2942`, `:2985` |
| `[BldPbrTex]` / `[BldTAC]` (PBR cb only) | `src/render/buildingPipe.cpp:4277`, `:4295`, `:4574`, `:4588` |
| `[BldSplat]` | `src/render/bld_variants.cpp:218` |
| interior probe | `src/render/bld_receipts.cpp:1334-1354` |

## Verdict

Audit conclusion holds: the IV building-black receipts are 100 % probe liveness
samples (`probe=1`, `verdict=unknown`), every provable black counter is zero, and no
true black building exists in this run. No source change is required.

Fix type: docs | Duration: 13:20:21-13:31:24 UTC | Files: docs/reports/angel-iv-building-black.md
