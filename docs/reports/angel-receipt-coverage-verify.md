# Angel Receipt Coverage Verify — skygfx_dbg.log

Date: 2026-12-25 (UTC)
Scope: read-only log verification. No source edits.
Source log: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
- 145,576 lines, ~16.8 MB (capped at 16 MiB, `[LogVol] capped bytes=16777277 cap=16777216`, line 145574)
- Session: `[SESSION] skygfx run 2026-12-25 13:09:52 pid=24240` (line 2)
- Build: `skygfx build DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)` (line 4)
- Window: 13:09:52 → 13:16 UTC (7 minutes, one run)

## Method

`grep -oE '\[[A-Za-z][A-Za-z0-9_|-]{0,31}\]' skygfx_dbg.log | sort -u | wc -l` →
**197 unique alphabetic bracket tags** (numeric/hex bracket tokens `[0]`, `[0xB7C4E8]`, etc. excluded — log payloads, not receipts).

## Fired receipts (non-zero, top consumers)

| Tag | Hits | Tag | Hits |
|---|---|---|---|
| `[IVSurfRestore]` | 52,210 | `[VehIV]` | 155 |
| `[CamSwap]` | 30,150 | `[BldBlack]` | 189 |
| `[PostFX]` | 1,838 | `[BldBlackSum]` | 353 |
| `[PBR-Ambient]` | 1,250 | `[VehIVfx]` | 24 |
| `[ShadowState]` | 892 | `[VehIVpre]` | 8 |
| `[FX]` | 792 | `[VehIVdraw]` | 8 |
| `[SMAA-DIAG]` | 737 | `[CopTrim]` | 4 |
| `[SfConsensus]` | 512 | `[PedStage0]` | 8 |
| `[SMAA]` | 363 | `[SfStage0]` | 8 |
| `[StateCoh]` | 359 | `[MBOut]` | 128 |
| `[PF]` / `[ForwardPlus]` | 358 each | `[SMAAHist]` | 166 |
| `[PipeState]` | 357 | `[WfStage]` | 17 |
| `[PtLightWin]` | 356 | `[WfStageFirst]` | 1 |
| `[BldEntity]` | 171 | `[PedWhite]` | 93 |
| `[BldTex]` | 74 | `[BldShadow]` | 64 |
| `[BldDedup]` | 72 | `[PedAmbient]` | 127 |

## Focus tags (task-requested)

| Tag | Expected | Actual | Verdict |
|---|---|---|---|
| `[WhiteFrame]` | 0 (no whiteout this run) | 0 | **PASS** (absent as expected) |
| `[ShadowDark]` | 0 | 0 | **PASS** |
| `[SV-CMP]` | 0 | 0 | **PASS** |
| `[SV-IN]` | 0 | 0 | **PASS** |
| `[SV-SUM]` | 0 | 0 | **PASS** |
| `[SV-PROF]` | 0 | 0 | **PASS** |
| `[CoronaWhite]` | 0 | 0 | **PASS** |
| `[HaloCap]` | 0 | 0 | **PASS** |
| `[HaloDraw]` | 0 | 0 | **PASS** |
| `[HaloMult]` | 0 | 0 | **PASS** |
| `[DecalOpacity]` | 0 | 0 | **PASS** |
| `[CoronaSrc]` | 0 | 0 | **PASS** |

No `[SV-*]` tag of any kind appears in the log (0 hits for `\[SV[A-Za-z0-9_-]*\]`).

## `[WfStage]` — fires

- `[WfStage] armed stages=tonemap,ca,grain,ivgrade,motionblur,heightfog,godrays,ufb,sss max=16 gate=white(p99>0.98||mean>0.25)` — line 1110, 13:10:11.964
- Event 1 (13:10:34.978-979, lines 12071-12079): 9 stages, `tonemap p99=0.883 mean=0.570 clip=0.0% valid=1`; `ivgrade..sss p99=0.664 mean=0.293` → non-white
- `[WfStageFirst] first=tonemap (exit p99=0.664 mean=0.293)` — line 12080, one-shot
- Event 2 (13:12:04.276, lines 77775-77781): 7 of 9 stages emitted (bounded slot cap), `tonemap p99=0.727 mean=0.556`, all `clip=0.0% valid=1` → non-white
- 17 `[WfStage]` lines total + 1 `[WfStageFirst]`. Cadence/bounded sampling works as designed; no whiteout captured.

## Session receipts present?

Receipts introduced/relied on in this session (from `angel-motion-blur-verify.md`,
`angel-cop-trim-verify.md`, `angel-iv-vehicle-black-body.md`, `angel-hardening-gap.md`):

| Receipt | Present? | Hits |
|---|---|---|
| `[CopTrim]` | yes | 4 |
| `[MBOut]` | yes | 128 |
| `[SMAAHist]` | yes | 166 |
| `[VehIV]` | yes | 155 |
| `[VehIVpre]` / `[VehIVfx]` / `[VehIVdraw]` | yes | 8 / 24 / 8 |
| `[PedStage0]` / `[SfStage0]` / `[PedWhite]` | yes | 8 / 8 / 93 |
| `[BldBlack]` / `[BldBlackSum]` | yes | 189 / 353 |
| `[WfStage]` / `[WfStageFirst]` | yes | 17 / 1 |
| `[CopPaint]` | **no** | 0 |
| `[VehBodyAlpha]` | **no** | 0 |
| `[VehBlack]` | **no** | 0 |
| `[VehIVpost]` | **no** | 0 |
| `[VehIVfault]` | **no** | 0 |

Absent tags are those that require specific triggers (cop paint material, body-alpha
vertex path, black `matIn`, post-draw hook, fault path) and are consistent with a 7-minute
IV run that never hit those conditions — not missing instrumentation (the same strings
are in the deployed ASI per `MASTER-TODO.md:334`).

## Conclusions

1. 197 unique alphabetic bracket tags emit in the run; instrumentation is alive.
2. All 5 expected-zero families (`WhiteFrame`, `ShadowDark`, `SV-*`, `CoronaWhite`,
   `HaloCap`) are 0 — negative control holds.
3. `[WfStage]` fires: armed line + 2 non-white stage events + 1 `[WfStageFirst]`.
4. All new receipts from this session are present except trigger-gated ones
   (`CopPaint`, `VehBodyAlpha`, `VehBlack`, `VehIVpost`, `VehIVfault`) which had no
   matching scene condition in this run.
5. Caveat: log is capped at 16 MiB (145,574 line cap marker); any tail lines after
   line 145574 are `[PROBE] TERM` only, so nothing material is lost for coverage counting.

Status: verify complete — no source changes, single new report file.
