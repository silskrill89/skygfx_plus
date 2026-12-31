# Verify: dark-paint lift / IVGrade direct-frontbuffer / jetpack additive guard

READ-ONLY verification lane. Source-level check of three shipped fixes + runtime
receipts from the fresh log of the build deployed 2026-12-26 23:31:39.

## Log session under test

| Field | Value |
|---|---|
| Session start | `[23:32:01.182] [SESSION] === skygfx run 2026-12-26 23:32:01 pid=15304 log=E:\games\gtasa_skygfx_plus\skygfx_dbg.log ===` (line 2) |
| Build banner | `skygfx build DrawSMAA-hoist d0886dd+1 (guarded-Im2D VEH pass-through)` (line 4) |
| Config | `pipeline=0 buildingPipe=3 vehiclePipe=10 colorFilter=8` (line 51) |
| Log span | 23:32:01 → ≥23:35:25 (live at read time, ~4.7k lines, still growing) |

## PASS / FAIL table

| # | Fix | Source | Runtime | Verdict |
|---|-----|--------|---------|---------|
| 1 | Vehicle dark-paint lift (`shaders/ps/VehiclePBR_Modern.hlsl`) | **PASS** — all 4 anchors present, wave-2 early-outs do not touch the lift | **PARTIAL** — black-paint mesh receipts present, no dedicated lift receipt; both low- and bright-ambient samples in log | **PASS** (source) / receipt-gap noted |
| 2 | IVGrade direct-frontbuffer draw (`src/render/postfx_ivgrade_draw.cpp`) | **PASS** — UV inset, quad setup, doctrine, state restore all intact | **PASS** — `DrawIVGrade` ran, UFB copies ≤3/window, zero errors | **PASS** |
| 3 | Jetpack additive guard (`src/render/spriteFlushShield.cpp`) | **PASS** — narrow skip + caller allow-list intact, no conflict with state-capture file | **ABSENT** — no jetpack activity and no `skip normal-alpha` lines this session | **PASS** (source) / runtime unverified |

---

## Fix 1 — Vehicle dark-paint lift

### Source evidence (`shaders/ps/VehiclePBR_Modern.hlsl`, entry `main()` :466)

| Item | Lines | Status |
|---|---|---|
| `paintLuma` / `darkPaint` / lift | `:600-602` — `float paintLuma = dot(matCol.rgb, float3(0.299,0.587,0.114));` / `float darkPaint = saturate((0.12 - paintLuma) / 0.08) * (1.0 - saturate(metallicness * 4.0));` / `baseColor += diff.rgb * ambientColor.rgb * (0.18 * darkPaint) * lB0;` | present |
| reflTint relaxation | `:695-700` — comment + `float tintStrength = 0.35 * (1.0 - metallicness) * (1.0 - 0.45 * darkPaint);` | present |
| env lobe floor | `:737-738` — `envCol *= max(lobeW, lerp(0.0, 0.42, darkPaint));` | present |
| glossBand boost | `:767-772` — `glossBand = 0.03 + 0.20*g*g + 0.04*darkPaint*(1.0-metallicness)` | present |

### Wave-2 early-outs do NOT clobber the lift

- The `:1112-1133` edge-skip block (`if (edgeStrength > 0.0) { ... }`) lives inside
  `main_building` which starts at **:1078** — a *different entry point* from the
  lift's `main()` (starts **:466**, lift at :600-602, function ends before
  `main_ps2EnvSpecFx` :954). No overlap, no early `return` between :586 and :602.
- `shaders/ps/SSAO_Temporal.hlsl:201-202` early-out is the SSAO no-history gate
  (`ssaoParams.w <= 0`) in a different shader entirely — no interaction.
- `darkPaint` is referenced only at :600-602, :699, :738, :771 (all inside `main()`),
  so no scope/duplication conflict. Legacy entries (`main_normMapVehicle` :1033,
  `main_mobileVehicle`, `main_specCarFx`, `main_rubber`, `main_ps2EnvSpecFx`) never
  had the lift — they are non-PBR paths, out of scope for this fix.

### Math re-check

- Black Sabre matCol luma 0.033 → `(0.12-0.033)/0.08 = 1.0875` → `saturate = 1`;
  dielectric (`metallicness≈0` → `saturate(m*4)=0`) → `darkPaint = 1`.
  Lift = `diff · ambient · 0.18 · 1 · lB0`.
- Ambient 0.8 → ≈ **0.14 linear** (matches report `vehicle-dark-paint-lift.md:43`,
  which computes +0.140 on a 0.017 base → ~0.157 before env). Night ambient 0.04 →
  +0.007, negligible. **No unbounded term**: everything is `saturate`d, `0.18` is a
  constant, `lB0 ∈ {0,1}`.
- **Window closes**: `paintLuma ≥ 0.12` makes `(0.12-paintLuma)/0.08 ≤ 0` →
  `saturate → 0` → lift/tint/lobe/glossBand boosts all go to 0 (bright paints
  bit-identical). At luma 0.04 the fade begins; full strength only ≤0.04.
  No noon-wash path: the term scales with `ambientColor` but is zero for any paint
  above luma 0.12.

### Runtime receipts (fresh log)

- **Black-paint meshes present** — `[VehBlack] ... base=0.003 matCol=(0.00,0.00,0.00)`
  at lines 2503, 2505, 2508, 2514-2518, 2763, 3598, 3813 (tex `copcarla92interior128`,
  `vehiclepoldecals128`, `vehiclegeneric256`); `[CopPaint] ... matCol=(0.003,0.003,0.003)`
  at 2628-2632 (cop car interior, matte, envEff=0.25). These are exactly the
  luma≈0.00-0.003 inputs `darkPaint=1` targets.
- `[VehiclePBR] MESH` ×64 and `[VehPaint]` ×8 (all `matCol=(1.000,1.000,1.000)`,
  taxi/white) at 23:32:53 — normal-paint control group (lift must be 0 there).
- **Ambient samples span both regimes**: `amb=(0.196..0.20)` (28+8 lines, low light,
  matches `ambientPS=(0.20,0.20,0.20)` in all 8 MESH receipts) **and**
  `amb=(0.737..0.762)` (130+ lines, bright day) — so the log contains low- *and*
  bright-ambient samples. `[CopPaint] sky=(0.35,0.69,0.95)` = daytime blue sky.
- **Gap**: there is no dedicated "lift applied" receipt (the fix logs nothing of its
  own); `[VehBlack]` prints inputs, not the post-lift result. Visual/numeric
  confirmation of the lift must come from a screenshot or a temporary probe — not
  available in this session.
- No shader/NaN/`FAILED` lines anywhere in the session.

**Verdict: PASS (source).** Runtime confirms black-paint meshes and mixed ambient;
lift output itself is not logged (receipt gap, not a defect).

---

## Fix 2 — IVGrade direct-frontbuffer draw

### Source evidence (`src/render/postfx_ivgrade_draw.cpp`)

| Item | Lines | Status |
|---|---|---|
| UV max-corner inset | `:305-306` — `RwIm2DVertexSetU(&s_ffQuad[2], uMax - halfU, ...)` / `SetV(...[2], vMax - halfV)`; min corners `:303-304` = `halfU`/`halfV` | present (F2 form) |
| Quad setup + override | `:302` `SetupFullscreenQuad((float)w, (float)h);` then `:303-306` overwrite all 4 UVs on `s_ffQuad` | present |
| Draw uses shared quad | `:389` `guardedIm2DRender(ps, rwPRIMTYPETRILIST, s_ffQuad, 4, s_ffQuadIdx, 6, "ivgrade")` | present |
| UFB sync before sampling | `:286` `CPostEffects::UpdateFrontBuffer();` → `:287` `fbRas = CPostEffects::pRasterFrontBuffer`; trailing resync `:418` | present |
| Stage-0 NULL-flush → bind | `:342-344` `RwRenderStateSet(TEXTURERASTER, NULL); _rwD3D9RenderStateFlushCache(); ...Set(..., fbRas);` + trailing raw stage-0 clear `:402` `dev->SetTexture(0, NULL)` | doctrine intact |
| Scissor save/disable + restore | `:313-320` capture+disable, `:409-414` restore rect then enable | present |
| Raw geom save/restore | `:308-309` `SaveRawGeomStates`, `:405-408` `RestoreRawGeomStates` | present |
| Immediate-mode store/restore | `:321-322` Store/Set, `:404` `ImmediateModeRenderStatesReStore()` + explicit rw restores `:392-401` | complete |
| Include | `:17` `#include "postfx_temporal.h" // SetupFullscreenQuad / s_ffQuad / UFB_MarkCameraDirty` | present |

`SetupFullscreenQuad` definition: `src/render/postfx_utils.cpp:175-193` (declared
`postfx_temporal.h:32`; `s_ffQuad`/`s_ffQuadIdx` at `postfx_utils.cpp:172-173`).
Corner order **TL, BL, BR, TR** confirmed: `px={0,0,1,1} py={0,1,1,0}
uu={0,0,1,1} vv={0,1,1,0}` → indices 0..3 = (0,0),(0,1),(1,1),(1,0).
(Index `s_ffQuadIdx = {0,1,2, 0,2,3}`.)

### Edge-band check (halfU/halfV vs 2048 fb vs 1920 screen)

- `:290-295`: `uMax = w/fbRas->width`, `vMax = h/fbRas->height`,
  `halfU = 0.5/fbRas->width`, `halfV = 0.5/fbRas->height` — all derived from
  **fbRas dims**, screen `w,h` from `GetScreenSize` (guard `:259-264` skips when
  camRas ≠ screen).
- Runtime confirms `fb=... 2048x2048 ... cam=... 1920x1080` (`[UFBOut] copy_ok`,
  lines 1177/1571/2213/2752) → `uMax = 1920/2048 = 0.9375`, `halfU = 1/4096`.
  Max corner = `0.9375 − 0.000244` — strictly inside the content region, so the
  padded front-buffer band (`u > 0.9375`) is **never sampled**; no right/bottom
  edge-band complaint path. Min corner inset by halfU keeps pixel (0,0) on texel (0,0).

### Runtime receipts (fresh log)

- `[PostFX] IVGrade GATE: ... -> RUN` ×5 (lines 1216, 1578, 2219, 2766, 2990).
- `[IVGrade] op=0 ivTone=0 mask=0x7A` (1217), `[IVGradeMask] mask=0x7A effective=0x7A applied=1` (1218),
  `[PostFX] IVGrade pixel shader created sh=1E774BC8` (1219).
- `[PostFX] DrawIVGrade: desat=0.00 gamma=1.00 exposure=1.00 vig=(0.08,0.72,1.25) bloom=0.04`
  ×2 (2483 @23:33:06, 2991 @23:34:46) — throttled receipt, confirms the pass executes.
- `UpdateFrontBuffer` window summaries: `0 copies`, `3 copies, 4 coalesced`,
  `0 copies`, `3 copies, 4 coalesced` → **max 3/window ≤ ~5 expectation** ✓;
  additional `coalesced (camera raster unchanged)` receipts.
- `[UFBOut] copy_ok` ×4 — no failures; `rt0ok=1`, `scissor=0` at copy time.
- **Zero** matches for `CreatePixelShader FAILED`, `DrawIVGrade SKIP`, guarded-Im2D
  faults, SEH/fault lines.

**Verdict: PASS.**

---

## Fix 3 — Jetpack additive guard

### Source evidence (`src/render/spriteFlushShield.cpp`)

| Item | Lines | Status |
|---|---|---|
| `knownDeferredAddCaller` allow-list | `:1347-1348` — `(callerSite == 0x6FB621u \|\| callerSite == 0x700BCDu)` — **only** CCoronas tail + CPointLights tail | intact/narrow |
| Normal-alpha quiet skip | `:1349-1362` — `if(normalAlphaShape && !quietAlpha && !coronaAtlas && !knownDeferredAddCaller){ ... dbglog_throttle("flush_skip_normalalpha") → "[SfFlushAdd] skip normal-alpha quiet batch (keep authored blend) ..." ; return false; }` | present |
| Jetpack/FxSystem not forced | comment `:1344-1346` explicitly: "Any other normal-alpha quiet-window batch (e.g. FxSystem jetpack/fire particles, generic sprites) must keep its authored normal-alpha blend" — skip returns before any `SP_AdditiveGlow` assignment (`prof` set at :1276 only for other classes; broken-state fallback `SP_Faded` at `:1377-1379` excludes `normalAlphaShape`) | intact |
| Broken-state fallback unchanged | `:1377-1379` `if(!quietAlpha && !coronaAtlas && !normalAlphaShape) prof = SP_Faded;` | intact |

### No interaction with the later full-stage-capture change

- The full-stage capture (`s0..s7 verbatim`, wave-1 slim → full revert) lives in
  `src/render/spriteflush_state.cpp:245-248` (capture) / `:674-686` (replay).
- Grep of `spriteflush_state.cpp` for `knownDeferredAddCaller|6FB621|700BCD|skip normal-alpha`
  → **0 matches**. Grep of `src/` for `6FB621|700BCD` shows the caller constants in
  `spriteFlushShield.cpp`, `coronaShield.cpp`, `corona_window.cpp`, `corona_draw.cpp`
  only — **not** in `spriteflush_state.cpp`. Separate files, separate concerns
  (state snapshot/replay vs additive-profile decision): **no duplicate/conflicting logic**.
- `spriteflush_state.cpp:713` only rewrites captured REPLACE → canonical normal-alpha
  at *Close*; it never forces additive, so it cannot bypass the skip.

### Runtime receipts (fresh log)

- `[SfFlushAdd] skip normal-alpha` — **0 matches** in the whole session (throttle key
  `flush_skip_normalalpha`; either no such batch occurred or none reached the branch).
- Flush activity present and healthy: `[SfFlushAdd] n=1..8/8 ... ok=1 (want b=1 src=2 dst=2 ...)`
  (lines 2130-2152, 2366+), `[SfFlushAddSample] ... tex=cloud1 / cloudmasked`,
  `[SfFlushAddSum] cls=cloud|cloudalpha|deferred forced=... already=... fail=0`
  (lines 3990-4552) — **fail=0 everywhere**.
- Jetpack/FxAlpha: **no `jetpack`/`FxSystem` mentions in the log** — the repro was not
  exercised this session. `[FxAlpha]` lines are pre-existing "layer drift BEFORE
  repair" receipts for `Coronas.SunReflection` (2179) and `Clouds` (2728, 2923) —
  these are the repair-path's own diagnostics, not faults. `[FxAlphaGate] DEFER
  tag=PostFx.exit corona=1 ...` ×4 — normal gating.

**Verdict: PASS (source) / runtime ABSENT** (jetpack not flown in this session;
guard path unexercised, no contradicting evidence either).

---

## Defects found

1. **Observability (minor)** — `src/render/spriteFlushShield.cpp:1360`: the skip
   branch tallies `spriteFlushAddTally(cls, 1, ...)`, where `kind==1` means
   *"already additive"* (`:823`, `:828-829`). Skipped normal-alpha batches are
   therefore miscounted as "already" in `[SfFlushAddSum]` and are invisible as a
   distinct class (sum line only prints `forced/already/fail`, `:842-848`).
   *Minimal fix*: add `s_sfFlushAddSumSkip[]`, tally kind==3 from :1360, print
   `skip=%u` in the `:842` receipt. Cosmetic/logging only — no behaviour impact.
2. **Receipt gap (not a code defect)** — the dark-paint lift emits no log line;
   `[VehBlack]`/`[CopPaint]` show inputs only. A one-shot throttled receipt
   (`paintLuma/darkPaint/lift`) would make the fix runtime-provable.

No functional defects: all three fixes are present, bounded and mutually isolated.

## Residual risks

- **Jetpack runtime unverified**: no FxSystem/jetpack activity in this session →
  guard correctness rests on source review only. Needs a jetpack repro run
  (look for `[SfFlushAdd] skip normal-alpha ... caller=...` and absence of magenta blocks).
- **No noon-wash measurement**: bright-ambient samples exist (`amb≈0.737-0.762`,
  day sky) but no black-paint draw is attributable to an ambient value on the same
  log line, and the lift isn't logged — visual check at midday still open
  (math says window is closed for any paint luma ≥ 0.12, so risk is low).
- **`skip normal-alpha` count 0** could mean the branch is unreachable in practice
  (classifier ordering may capture those batches as `quietAlpha`/`coronaAtlas`
  first, `:1241-1243`) — unproven either way without a jetpack/unknown-sprite repro.
- Log was live while read (line count grew 2804 → 4659+); all cited line numbers
  refer to the session as of 2026-12-26 23:35.

---
Fix type: verification | Duration: ≈14 min | Files: docs/reports/verify-darkpaint-ivgrade-jetpack.md
