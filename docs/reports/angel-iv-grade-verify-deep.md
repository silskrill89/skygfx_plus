# IV grade pass — deep verification

Scope: verify the GTA IV grade pass is live, correctly gated, and not the cause of
the reported issues. Source of truth: `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`
(16.7 MB, 145 576 lines, session `2026-12-25 13:09:52 pid=24240`, frames 1 → 57 335).
No source edits. Build under test: HEAD `24d911a` (working tree has unrelated edits).

## 1. Receipt census (whole log)

| Receipt | Count | First | Last |
|---|---|---|---|
| `[IVGrade] enable=1 mask=0x7F` (config echo) | 1 | 13:10:02.357 (L765) | — |
| `[PostFX] IVGrade GATE: ... -> RUN` | 179 | 13:10:11.991 (L1153) | 13:16:08.453 (L145504) |
| `[IVGrade] op=-1 ivTone=1 mask=0x7F` | 1 | 13:10:11.991 (L1154) | — |
| `[IVGradeMask] mask=0x7F effective=0x7F applied=1` | 1 | 13:10:11.991 (L1155) | — |
| `[PostFX] IVGrade pixel shader created` | 1 | 13:10:11.991 (L1156) | — |
| `[PostFX] DrawIVGrade: desat=... gamma=...` | 128 | 13:10:34.948 (L12067) | 13:16:08.453 (L145505) |
| `IVGrade GATE ... -> SKIP` | 0 | — | — |
| `DrawIVGrade SKIP: camRas ... != screen` | 0 | — | — |
| `CreatePixelShader FAILED` / `frame-copy raster create failed` | 0 | — | — |
| `[ERROR]` / `[WARN]` lines mentioning iv/grade/postfx | 0 of 0 total | — | — |

One-shot receipts (config echo, mask, shader create) fire exactly once — the
bounded-receipt gates in `IVGradeEffectiveMask` work as designed.

## 2. Configuration

- Ini on disk: `skygfx.ini:169 ivGradeEnable = 0`, `:170 ivGradeMask = 127`,
  `:171 ivMode = 0`, `:211 pipeline = PBR`.
- Runtime resolution: `[Config] resolved bp=2 vp=9 cf=7 grade=1` (L763) and
  `[PresetOwn] key=ivMode raw=0 ignored: gamePreset=IV PC(12) owns it` (L53).
  The IV PC preset row (`src/core/presets_table.cpp:67-68`) writes
  `BUILDING_GTAIV, CAR_GTAIV, COLORFILTER_GTAIV, …, ivGradeEnable=1`, so the disk
  `ivGradeEnable=0` is overwritten by the preset — expected, not a defect.
- `[PostFX] CF-SRC: effective pipeline=4 override=-1 bp=2 vp=9 colorFilter=7 ivGradeEnable=1`
  (L1108, repeated every ~2 s).
- Gate inputs (every GATE line, 179/179): `ivGradeEnable=1 pipeline=4
  buildingPipe=2 vehiclePipe=9 cfEnable=1 -> RUN`.
- `cf=7 = COLORFILTER_GTAIV` (`src/skygfx.h:1113`), not `COLORFILTER_MODERN(8)`.

## 3. Mask / tonemap precedence

`[IVGrade] op=-1 ivTone=1 mask=0x7F` (L1154) then
`[IVGradeMask] mask=0x7F effective=0x7F applied=1` (L1155):

- `IVGradeTonemapOp()` returns `-1` because the filter is 7, not
  `COLORFILTER_MODERN` (`postfx_ivgrade_draw.cpp:99-106`), so the Modern tonemap
  never runs on this pipeline and the IV tone stage is **retained**
  (`ivTone=1`). No double-tonemap path is reachable here — correct.
- Raw 0x7F = `IVG_ALL` (exposure|desaturation|gamma|vignette|bloom + reserved
  sat/curves bits, `postfx_ivgrade_draw.cpp:62-71`); effective == raw,
  `applied=1` ⇒ at least one live bit survives. Grade is **not** masked out.
- Live adds: `DrawIVGrade: desat=0.00 gamma=0.78 exposure=0.98
  vig=(0.60,0.70,2.26) bloom=0.80` (all 128 receipts identical). `gamma 0.78`
  and `exposure 0.98` are non-neutral ⇒ the tone stage is genuinely driving.
  Note `desat=0.00` ⇒ `IVG_DESATURATION` is on but its uniform is neutral (no
  visible effect from that bit).

## 4. Does the grade actually apply? (yes — pixel-level proof)

`[WfStage]` luma receipts bracket the pass:

| Time | stage | p99 | mean |
|---|---|---|---|
| 13:10:34.979 (L12063) | grain | 0.883 | 0.570 |
| 13:10:34.979 (L12074) | **ivgrade** | **0.664** | **0.293** |
| 13:10:34.979 (L12075-12085) | motionblur/fog/godrays/ufb/sss | 0.664 | 0.293 |
| 13:12:04.276 (L77775) | grain | 0.727 | 0.557 |
| 13:12:04.276 (L77778) | **ivgrade** | **0.602** | **0.277** |
| 13:12:04.276 (L77779-77781) | motionblur/heightfog | 0.602 | 0.276 |

The luma drop happens **at the ivgrade stage and nowhere else** (every later
stage is identical), clip stays 0.0%, `valid=1`. Grade is applying and is not
crushing highlights. `[WfStageFirst] first=tonemap (exit p99=0.664 mean=0.293)`
(L12085) shows this frame's first early-exit stage is the tonemap gate, after
which the chain runs to completion.

## 5. The 80-second receipt hole 13:10:36 → 13:11:56 (benign)

- Gap contains 62 684 log lines, frames 9 319 → 19 272 (game was rendering),
  39 `IVGrade GATE ... RUN` lines, **0** `DrawIVGrade` receipts, 0 `SKIP` lines.
- Cause: `cutscene=1` for the whole window — `[BloomInfo] cutscene=1`
  (78 lines) and `[PtLightDiag] ... cutscene=1`, last at 13:11:54.124 (L74804).
  First receipt after the gap is 13:11:56.038 (L75578); the next `cutscene=0`
  `[PtLightDiag]` is 13:11:58.127. Exact correlation.
- Gate side: `IsGameInMenuOrPaused()` (`postfx_state.cpp:90-92`) =
  `CMenuManager__m_bMenuActive || CCutsceneMgr__ms_running ||
  CPostEffects::m_bDisableAllPostEffect`, checked at
  `postfx_ivgrade_draw.cpp:267` **after** the GATE breadcrumb (L220) and
  **before** the `DrawIVGrade:` receipt (L270) → gate line without draw line is
  the designed signature of a cutscene/pause frame. Not a bug, but the return is
  silent: there is no `SKIP reason=paused/cutscene` receipt, so this gap is only
  explainable by cross-referencing `cutscene=` lines.
- The 51 GATE frames without a draw receipt are fully accounted for by this
  window (39) plus ~2 s throttle boundary misses for the `ivgrade` tag
  (e.g. receipt at 13:10:11.991, next frame at 13:10:13.979 = 1.988 s < 2 000 ms
  `DBGLOG_THROTTLE_MS`, `skygfx.h:96`).

## 6. Owner map (file:line)

| Concern | Owner |
|---|---|
| Gate + breadcrumb | `src/render/postfx_ivgrade_draw.cpp:203` (fn), `:220` (GATE dbglog), `:227` (enable gate) |
| Stage mask + precedence | `src/render/postfx_ivgrade_draw.cpp:99` (`IVGradeTonemapOp`), `:114` (`IVGradeEffectiveMask`), `:126`/`:137` (receipts) |
| Live-bit early-out | `src/render/postfx_ivgrade_draw.cpp:236-238` |
| Shader create | `src/render/postfx_ivgrade_draw.cpp:167` (`EnsureIVGradePS`), `:190` (FAILED log) |
| Pause/cutscene skip (silent) | `src/render/postfx_ivgrade_draw.cpp:267` + `src/render/postfx_state.cpp:90-92` |
| Camera-frame copy | `src/render/postfx_ivgrade_draw.cpp` frame-copy block + `src/render/postfx.cpp:213-215` (`s_ivGradeRas` destroy) |
| Per-stage neutral feeds | `src/render/postfx_ivgrade_draw.cpp:397-401` |
| The single draw | `src/render/postfx_ivgrade_draw.cpp:426` (`guardedIm2DRender ..., "ivgrade"`) |
| Chain call site | `src/render/postfx_colourfilter_switch.cpp:500-510` (`PERF_SCOPE("IVGrade"); DrawIVGrade(colorFilter); FxPostWfStageSample("ivgrade")`) |
| Mask field | `src/skygfx.h:1017` (+ doc `:1008-1016`) |
| Enable / sliders | `src/skygfx.h:497-501` |
| Preset column | `src/skygfx.h:311`, `src/core/presets_table.cpp:67-68` |
| Menu bitmask rows | `src/core/menu_rows.cpp:60`, `src/core/debugmenu_ui.cpp:330` |

## 7. Findings vs. claimed issues

1. **Grade applying? YES.** `applied=1`, 128 live draws, non-neutral gamma/exposure,
   measured p99 0.883→0.664 at the ivgrade stage only.
2. **ivGradeEnable=1, mask=0x7F? YES at runtime**, though `skygfx.ini` still says
   `ivGradeEnable = 0` — the resolved value comes from the `IV PC` preset
   (`L53`, `L763`). If a test toggles the ini key and sees no change, that is the
   reason: the preset re-wins on every boot.
3. **Mask receipts bounded to 8 changes** (`postfx_ivgrade_draw.cpp:130-143`);
   only 1 change occurred, so a later mask change would still be logged.
4. **Grade is NOT the cause of any fault in this log**: zero `[ERROR]`/`[WARN]`,
   zero shader/raster failures, zero `DrawIVGrade SKIP`, clip 0.0%, valid=1.
5. **Minor visibility gaps (docs/telemetry only, no behaviour bug):**
   - No `[IVGrade] N ms` PerfTimer line exists anywhere in the log
     (`grep -c " ms$" == 0`), so `PERF_SCOPE("IVGrade")` is silent in this build
     and any per-frame cost claim about the pass is unmeasurable from this log.
   - The pause/cutscene return at `:267` emits no receipt (see §5); the 80 s hole
     is only explainable indirectly.
   - `IVG_DESATURATION` is enabled in the mask with a neutral 0.00 uniform.

Verdict: IV grade pass **verified working and correctly gated**; failures
attributable to other passes. Remaining items are docs-level (add a pause/cutscene
skip receipt; note preset ownership of `ivGradeEnable`).
