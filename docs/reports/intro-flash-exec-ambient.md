# Intro-flash execution report — lane 3: ambient latch / span assert-only / vehicle sun pin

**Lane:** implementation (write scope: `src/render/pipeline_ambient.cpp`, `src/entities/chars_ambient.cpp`,
`src/render/vehicle_specular.cpp`, this report). No other file edited. No build via `tools/fast_build.py`,
no taskkill, `E:\games\gtasa_skygfx_plus\*` untouched (user may relaunch; orchestrator builds).
**Inputs read first:** `docs/reports/intro-flash-render-state-plan.md` (P0), `intro-flash-log-forensics.md`,
`intro-flash-lighting-plan.md`, plus the landed sibling lanes: `main_lights.cpp` (lane 2 canonical
`CutsceneLight_GateActive/FrameBegin/Enforce` + hooks 0x735D90/0x735D30/0x735C70), `chars_contract.cpp`
(lane 4 `chars_cutsceneLightNoop`), `postfx_state.cpp` (P1 `PostFxCutsceneActive`).

## 1. What was changed, by file

### 1.1 `src/render/pipeline_ambient.cpp` — cutscene-stable game-ambient latch (fixes the primary HIGH flash)

Root fixed: `kGameAmbDipHoldTicks=2` (~16 ms at the intro's ~120 fps) let the exterior cutscene's
per-entity pAmbient split dip `frozen` on a 2-tick low run, and a later observation in the SAME tick
raised the served value again → the `[AmbFrozen]` same-tick `drop→obs` pairs `0.426↔0.274` / `0.383↔0.246`
that pulsed every PBR building/vehicle/ped ambient.

| Edit | Location | Behaviour |
|---|---|---|
| `extern bool CutsceneLight_GateActive(void)` | `pipeline_ambient.cpp:238` | ONE project gate (lane 2): raw `ms_running` + 750 ms sticky hold across the subscene gap, **folds to false under `legacyFaithful`** → lf untouched. Sampled once per game frame at the roll (`:407`), reused by serve so one frame can't split across two policies. |
| Latch state + `kCutsceneAmbDipHoldMs = 500` | `:321-346` | dwell stamp, drop-pending flag, per-tick served cache, `[AmbCut]` counters. |
| Gate edge reset | `:408-420` | engage/release clears lower-streak / dwell stamp / pending drop / tick freeze (plan P0 rule 3): a cutscene switch never inherits a pending dip, gameplay resumes from a clean latch. |
| Dwell in the drop branch | `:455-498` | under the gate a strictly-lower `accum` must persist **500 ms wall-clock** (`GetTickCount`, wrap-safe; CTimer ms can be compressed by cutscene clock scripts) before it may become `frozen`; the intro's pairs sat ~160 ms apart so they never commit, while a real sustained darkening still lands after 500 ms. Non-gate path byte-identical (`lowStreak >= kGameAmbDipHoldTicks`). A committed drop sets `s_ambDropPending` and counts `drops`. |
| Rule 2 — unconfirmed-drop hold in `GameAmbientServe` | `:610-618` | roll dropped `frozen` but no game-owned observation yet in the new tick → serve `s_ambServedLast` (no receipt: value equals previous), so early draws of the tick never see a dip a later observation would contradict. |
| Rule 3 — per-tick served freeze | `:593-596`, `:636-642` | first serve of the tick computes and caches; every later serve in the same tick returns the cache → a mid-tick raise is structurally impossible (that raise WAS the `obs` half of the pair); the raise lands in the next frame's roll. |
| `[AmbCut]` bounded receipt | `:537-578` | engage line + change-only, 2 s throttle, cap 48/session: `holdDrops` (dips refused), `drops` (committed), `holds`, `freezes`, served/frozen values. |

Gameplay/interior semantics: gate false → `acceptDrop` uses the original 2-tick rule, no freeze, no hold,
no `[AmbCut]` lines; seed/side/raise paths untouched; never-below-vanilla law untouched (a hold only
delays a lower value, never invents one). No second writer of `pAmbient` anywhere in this file.

### 1.2 `src/entities/chars_ambient.cpp` — span assert-only vs the canonical state (lane 2 owns it)

Coordination: lane 4's `chars_cutsceneLightNoop()` (chars_contract/main_ped/chars_render) already keeps
every shipped span out of this TU during a cutscene (no Enter → no debt → no Leave); `chars_contract.cpp`
was **not** edited. This file now makes the remaining paths assert-only:

| Edit | Location | Behaviour |
|---|---|---|
| `extern void CutsceneLight_Enforce(const char*)` | `:40-46` | lane 2's compare-before-write pin (self-gating, SEH, zero writes steady-state; works even when lane 2's detours fail closed because it is a direct call). |
| Owner Enter backstop | `:686-704` | if an **ungated** caller reaches `chars_PedAmbientEnter` during a cutscene: depth incremented FIRST (paired Leave balances — no save taken, restore skipped), no pAmbient write, no `PipelineAmbientObserveGameAmbient`, bounded `[PedCutLight] path=owner enter=skip` edge receipt (cap 8, `g_diagLevel<2`). Gameplay path byte-identical. |
| `chars_PedFillLeave` cutscene branch | `:601-621` | a span opened in gameplay whose Leave runs after the flag rose (the contract's "still owes" path): **no** restore of the Enter-time per-atomic colour/flags/heading (that restore reinstated the churn) → `CutsceneLight_Enforce("spanfill")` instead; `[PedFillPerf]` still counts the span (field W/S counters untouched because no restore was attempted). |
| `chars_PedAmbientLeave` cutscene branch | `:830-843` | never reinstates the Enter-time per-entity `in` value (plan §4.3); releases `s_pedAmbWritten` / depth / fill debt exactly as gameplay so `chars_contract` pairing and the `chars_PedAmbientOverrideWritten()` latch contract are unchanged. Same raw probe as `chars_cutsceneLightNoop`. |

Preserved untouched: `chars_PedDirectReceipt` burst gate (16) / new-frame + 250 ms window / cap 128 /
`[PedDirectSum]`, `[PedFillPerf]` window, CJ flicker span-local `rpLIGHTLIGHTATOMICS` activation,
`chars_SetLightColor` dirty-flag writes, SEH/abort debt semantics, `chars_lf()` gate order.
No `chars_PedFillEnter/Leave` signature or pairing change (contract for `chars_render.cpp` intact).

### 1.3 `src/render/vehicle_specular.cpp` — `[VehAmbient]`/sun no longer alternate live vs frozen in cutscene

| Edit | Location | Behaviour |
|---|---|---|
| `extern bool CutsceneLight_GateActive(void)` + pin latch (`kVehSunPinDwellMs = 500`) | `:266-317` | `vehSunPinUpdate`: serves one pinned sun colour during the gate; the live colour only replaces it after persisting 500 ms (candidates sanitized via `vehSpecRangeFix3("sunpin",…)` → NaN can never poison the upload; `[VehSpecRange]` shares its existing global cap). Gate released or `legacyFaithful` → latch invalidated, upload byte-identical to before. |
| Pin re-upload | `:398-413` | after the existing gated upload + 1-frame hold dance: only when a **real** (non-gated) sun colour went up and the pin differs → `RwD3D9SetVertexShaderConstant(REG_directCol, pin)`. The vanilla gate itself untouched (sustained flag-off still uploads black); `VehSun` gameplay semantics (`live`/`hold`/`zero`, 1-frame hold) unchanged. |
| Receipt honesty | `:436-448` | `sun[]` reports the **pinned** value (what the shader receives); `used=3 → "pin"` in both `[VehSun]` and `[VehAmbient]` (`:248`, `:478`) — cutscene samples read `sun=pin(...)` every time instead of swinging `live(0.996)↔live(0.370)`. |
| `[VehAmbient]` final swings | via §1.1 | `final` derives from `GetTimecycleAmbientPBR()` → the debounced frozen latch, so `0.426↔0.274` alternation stops at the source. |
| `[VehAmbientSum]` bounded receipt | `:487-531` | gate-only, activity-gated (vehicle draw), 2 s window, cap 24: `final=[min..max]`, `flips` (expect 0 per stable window), `sun=pin`, `pinAdopts` (latch adopt count). Re-arms on gate release. |

## 2. Expected receipts on the next intro run

- `[AmbCut] n=…` — engage line at cutscene start; then ≤1/2 s with `holdDrops>0`, **`drops=0 holds=0`**
  in the steady state; `served=` constant between shot changes; cap 48.
- `[AmbFrozen]` — no same-tick `drop→obs` pair; first-N cap 32 as before.
- `[VehAmbient] … sun=pin(…)` — every cutscene sample `used=pin`, `final=` stable (±0.02 between shots);
  `[VehAmbientSum] flips=0` per 2 s window, `sun=pin`.
- `[VehSun] used=pin` during cutscene; `used=live/hold/zero` unchanged in gameplay.
- `[PedCutLight] path=owner enter=skip` — **must not appear** (all callers gated); its presence flags an
  ungated caller. Existing `[PedCutLight] path=span/…spanpin` lines unchanged.
- `[CutsceneLight]`/`[CutsceneLightSum]` (lane 2) unchanged and now fed a **stable** frozen ambient via
  `PipelineAmbientFrozenGameAmbient()`; `[PedAmbientSum]` silent during cutscene (lane 4 gates the span)
  and unchanged in gameplay.
- No `CRASHED`/`FAULT`; `[PedFillPerf]`, `[PedDirect]`/`[PedDirectSum]` unchanged in gameplay windows.

## 3. Validation performed

- **Syntax check (ran):** `cl /Zs` (VS2022 Enterprise vcvars32, project include paths from
  `build/skygfx.vcxproj`, `/DNDEBUG` + project defines) over all three files →
  `pipeline_ambient.cpp / chars_ambient.cpp / vehicle_specular.cpp` parsed clean, **`CL_EXIT=0`**
  (only C4005 `_CRT_SECURE_NO_WARNINGS` redefinition from the command line — `skygfx.h:2` defines it
  itself; not a code issue). Batch: `%TEMP%\opencode\zs_check.bat`.
- **Symbol/link sanity (static):** `CutsceneLight_GateActive` (`main_lights.cpp:634`) and
  `CutsceneLight_Enforce` (`main_lights.cpp:781`) are non-static with signatures matching the externs
  added here (same pattern as `weather_dir.cpp:30` / `main_scene.cpp:417-418`). Full link is the
  orchestrator's build (not run per instructions).
- **Build wiring (static):** all three files already listed in `build/skygfx.vcxproj` (`ClCompile` rows
  214/277/352).
- **Skipped by instruction:** `tools/fast_build.py` (any mode), taskkill, game-dir writes, runtime log
  verification (requires the next intro run), shader check (no HLSL touched → `--check-shaders` moot for
  this lane).
- **Quiet-window/bounds audit:** every new receipt is capped and change/throttle gated
  (`[AmbCut]` 48 + 2 s; `[VehAmbientSum]` 24 + 2 s; `[PedCutLight] path=owner` 8; `[VehSpecRange]
  site=sunpin` shares the existing global cap); gameplay produces zero new lines.

## 4. Residuals / notes for the orchestrator

- If lane 2's detours fail closed (`hooks=0/3` receipt), the vehicle sun pin still stabilizes the
  uploaded colour, and `CutsceneLight_Enforce("spanfill")` still covers crossing spans; pDirect
  cross-frame baseline would otherwise follow lane 2's receipts.
- `[PedAmbientSum] flips=0` acceptance during cutscene is now vacuous (lane 4 gates the span Enter);
  use `[CutsceneLightSum]` + `[AmbCut]` + `[VehAmbientSum]` as the cutscene stability proof.
- The 500 ms dwell delays a genuine cutscene darkening by ≤500 ms (plan P0 risk, accepted); tune
  `kCutsceneAmbDipHoldMs` (`pipeline_ambient.cpp:330`) / `kVehSunPinDwellMs`
  (`vehicle_specular.cpp:269`) if a shot fade must be faster.

Fix type: implementation | Duration: 2026-12-26 04:57-05:10 UTC (research, interrupted by network outage), resumed 19:49-20:13 UTC | Files: src/render/pipeline_ambient.cpp, src/entities/chars_ambient.cpp, src/render/vehicle_specular.cpp, docs/reports/intro-flash-exec-ambient.md