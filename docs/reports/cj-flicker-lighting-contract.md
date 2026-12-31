# CJ/ped per-frame brightness flicker — lighting contract fix (lane 2: lighting/contract)

Date: 2026-12-26. Lane: fixer (lane 2 of 10). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Scope edited: `src/entities/chars_ambient.cpp`, `src/entities/chars_contract.cpp` only
(`chars_ambient.h` / `chars_contract.h` unchanged - public API unchanged).
Report: this file. No INI, no other lanes' files touched.

## 1. Evidence (run pid 9572, build 2,716,160 B @01:18:32 UTC)

- Screenshots `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\` 01:20:34-42
  (CJ's house living room, gameplay interior): CJ-only brightness toggle ~1.31x.
  Torso mean BRIGHT (156,150,151) vs DARK (119.5,116,117); head (77,64,51) vs
  (60,51,53). Dark frames: `gta_sa_52vNAEfZle` 01:20:39, `gta_sa_zSoUVoxMtM`
  01:20:41, `gta_sa_R8XPkh1dFq` 01:20:42. Room/background pixel-identical.
  Cross-lane input (lane 10 audit `docs/reports/cj-flicker-ped-hardening.md`,
  lane 7 `docs/reports/cj-flicker-lighting-audit.md`, lane 9
  `docs/reports/cj-flicker-log-forensics.md`, `tools/analyze_cj_flicker.py`):
  pixel analysis gives exactly two deterministic states with per-part ratios
  (tank 1.305x, torso 1.287x, jeans 1.433x, arms 1.425x, shoes 1.386x,
  head 1.206x; room control 1.002x) - a directional N.L term toggling,
  not a uniform ambient. Dark frames do not track fps stalls (65->32/37).
- Live log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` (flicker window
  01:20:34-44):
  - `[PedAmbientSum] n=415 in=[0.000..0.125] out=[0.150..0.150] uniqIn=2
    uniqOut=1 flips=0 src=tc out=(0.150) frozen=(0.125)` (355/298/321/273 in
    adjacent windows) - the ambient override is constant across bright AND
    dark frames. The flicker is NOT pAmbient.
  - `[PedAmb] frame=1109 interior=1 in=(0.000) out=(0.150) world=(0.150)
    bld=(0.150) match=1 raise=0 frozen=(0.125)` at 01:20:41.202 (a dark frame)
    - cache/world/building all agree; the ambient lane is clean.
  - `[PipeLights] ... col0=(0.000,0.000,0.000) anyZero=1` in 10/10 windows
    across the whole interior stay; exterior windows show col0=(0.498..1.044).
    The colour policy is unchanged; the measured toggle is not the colour.
  - `[PipeLights] dir0=` toggles within the interior stay between the
    interior vertical override `(-0.020,-0.020,1.000)` (the [SunBasis]
    override, `override=1 latched==stencil0` constantly) and the outdoor
    heading `(-0.650,0.406,-0.643)` (several v/d windows).
  - `[PedOwnerOrder]`: game per-entity lighting state alternates across
    passes/frames (pAmb=0.103 vs 0.000), i.e. the state the ped spans must
    not depend on.

## 2. Root cause

The ambient latch (`pipeline_ambient.cpp` GameAmbientThisFrame +
`chars_PedAmbientEnter`) removed the pAmbient half of the per-entity lighting
toggle. The remaining FFP lighting input on CJ's skin-pipe draw is the
**directional term (pDirect)** and its **frame heading (LTM `at`)**, which
the ped span never owned in gameplay:

- `chars_PedFillEnter` was `if(!knobsActive && !cutsceneStabilize) return;`
  - i.e. a **no-op on every gameplay span** (default INI has `pedLight*` = 0).
  The `rpLIGHTLIGHTATOMICS` activation and pDirect save/restore only ran
  during `CCutsceneMgr__ms_running` (the 2026-12-25 airport cutscene fix,
  `docs/reports/airport-cutscene-flicker.md`).
- In gameplay, per-entity `CPed::SetupLighting` /
  `SetLightColoursForPedsCarsAndObjects(fMult)` toggles the pDirect active
  flag per entity per pass, and the pDirect frame heading (`dir0`) flips
  between the interior vertical override and the outdoor heading while the
  span exists (log: dir0 alternation). With the whole direct term
  (flag + heading) dropping on sporadic frames, CJ toggles with
  non-uniform bright/dark ratios = N.L-dependent, matching the screenshot
  photometry.

## 3. Fix (minimal, deterministic)

### 3.1 `src/entities/chars_ambient.cpp` - pDirect span contract (gameplay + cutscene)

`chars_PedFillEnter` / `chars_PedFillLeave` (invoked from the outermost
`chars_PedAmbientEnter/Leave`, i.e. once per ped span - clump span in
`chars_contract.cpp` and the `main_ped.cpp` skin / cutscene-default branch):

1. **Enter now always saves pDirect colour, flags and frame heading** (the
   zero-knob early return is gone). The `rpLIGHTLIGHTATOMICS` re-assert runs
   for every span (gameplay included).
2. **Leave restores all three saved values verbatim** (colour via
   `chars_SetLightColor`, flags via `RpLightSetFlags`, frame heading via
   `ltm->at = s_pedFillSavedDir`). The span owns the pDirect state for its
   draws, so a heading/flag toggle landing mid-span does not leak past the
   span.
3. **No colour raise, ever** (whiteout guard preserved from the airport
   fix: `pDirect->color = DirectionalLightColourForFrame` doubled building/
   sky lighting). The knobs fill (`pedLight*`) keeps its exact previous
   behaviour as the only colour/direction writer; the stabilisation path
   never writes colour. `col` in the receipt equals the game colour unless
   the knobs fill ran.
4. Debt/fault-cleanup preserved: `s_pedFillApplied = true` is published
   BEFORE the first mutation; `chars_PedFillLeave` no-ops at zero depth; the
   SEH abort path still releases everything.
5. legacyFaithful preserved (P7 gates at `chars_lf()` before the depth
   increment; Leave no-ops at depth 0).
6. **Bounded `[PedDirect]` receipt** (cap 128 lines/session; first 16 spans
   unconditionally, then only on state change): fields `col=(...)`,
   `flags=%d`, `frameAt=(...)` (heading toggle proof: vertical override
   `(-0.020,-0.020,1.000)` vs outdoor `(-0.650,0.406,-0.643)`), plus
   `ctx=cutscene|gameplay`, `amb=`, `area=`, `cutscene=`, `depth=`,
   `tick=` (CTimer tick). `rw=1`: every colour write in this TU goes
   through `chars_SetLightColor` (RpLightSetColor dirty flag contract).

### 3.2 `src/entities/chars_contract.cpp` - entry balance bits (lane 10 HIGH finding, verified)

`chars_PedEntryContract`: the entry-capture balance bits
(`s_opCapValid/s_alphaTouched/s_cullTouched`) and snapshot seeds
(`s_savedAlpha/s_savedCull`) were reset **after** `ZState_Save` /
`chars_opaqueCapture` / `pipeEnterAlphaMode` / `pipeEnterCullMode`. A SEH
fault in that window left the previous span's bits live, and
`chars_PedExitContract` replayed the **previous span's alpha/cull/opaque
snapshot** into the device. Fixed: the reset block (plus
`s_zwriteWasDesync`/`s_depthWasDesync = false`) now runs immediately after
`s_contractDepth++`, before any faultable call. The rest of the entry
(order, seeds, Z capture contract) is unchanged.

`chars_PedExitContract`: the replay balance bits are now consumed after the
hand-back (idempotence) so an abort->close chain can never replay the same
snapshot twice. Sticky Z policy (`ped_exit_sticky`) unchanged.

## 4. What this fixes / what it does not

- **Fixed deterministically**: the flag/heading-toggle class (rpLIGHTLIGHTATOMICS
  clears + frameAt flips between passes) on CJ's skin-pipe spans, in gameplay
  interiors as well as cutscene; plus the stale-snapshot replay on entry faults.
- **Not changed**: ambient latch (proven stable: `flips=0`, `out=(0.150)`), the
  zero-knob colour policy (no blind colour raise), receipts of
  `[PedAmb]/[PedAmbient]/[PedAmbientSum]`, INI, look/config.
- **Frame-level heading consistency** (the interior sun/pDirect direction being
  held for the whole frame; cross-lane suspect:
  `main_scene.cpp:645-653` restores the outdoor heading in
  RenderScene_before) is outside this lane's scope. The `[PedDirect]`
  `frameAt=` fields will show whether spans now pin the heading they entered
  with; if the heading still alternates between consecutive spans, that is
  the remaining frame-level owner (other lane).

## 5. Next-run verification checklist

1. Build (orchestrator; game was running during this lane - see §6) and
   reproduce in CJ's house interior ~10 s at day time.
2. `grep "\[PedDirect\]"` - expect `ctx=gameplay` lines; `col=` constant
   (game colour, =0 in this run's interior since col0=(0,0,0) policy) and
   `flags=` stable (either already active, or toggled `->8`/`8->X` pairs);
   `frameAt=` should now be constant per consecutive span pair (no
   alternating `(-0.020,-0.020,1.000)` <-> `(-0.650,0.406,-0.643)`
   between spans) if the span pin+restore holds; PASS = CJ no longer
   toggles AND `[PedDirect]` shows one frameAt.
3. `grep "\[PedAmbientSum\]"` in the same window - expect `flips=0` and
   `out=(0.150)` (ambient lane unchanged).
4. If the flicker persists with stable `[PedDirect]` fields, the residual is
   not pDirect: route to the remaining ped lanes (texture/white, postfx).

## 6. Validation

- Quiet-window confirmed: scope files' mtimes identical across two checks
  1049 s apart (chars_ambient.cpp 1798241566, chars_ambient.h 1797933188,
  chars_contract.cpp 1798243199, chars_contract.h 1797933257) before editing.
- **Build SKIPPED**: `gta_sa.exe` (pid 9572) was running during this lane;
  `python tools/fast_build.py` kills the game, so the build is left to the
  orchestrator as instructed. Not run, not retried.
- Edits reviewed for compile-consistency only (no syntax/semantic issues
  found: no new includes needed - `sqrtf` via existing `<math.h>`; all
  symbols already declared in the TU; `chars_ambient.h` /
  `chars_contract.h` API unchanged).

## 7. Changes by file

| File | Change |
|---|---|
| `src/entities/chars_ambient.cpp` | pDirect span contract: Enter saves colour/flags/frameAt for EVERY ped span; activation re-assert of `rpLIGHTLIGHTATOMICS`; Leave restores colour/flags/heading verbatim; bounded `[PedDirect]` receipt (col/flags/frameAt, cap 128, change-triggered). |
| `src/entities/chars_contract.cpp` | `chars_PedEntryContract`: balance bits + seeds + desync bits reset before any faultable call; `chars_PedExitContract`: consume replay bits (idempotence). |
| `src/entities/chars_ambient.h` | unchanged (API stable) |
| `src/entities/chars_contract.h` | unchanged (API stable) |
| `docs/reports/cj-flicker-lighting-contract.md` | this report |

Fix type: flicker | Duration: 2026-12-26 01:33-02:07 UTC | Files: src/entities/chars_ambient.cpp, src/entities/chars_contract.cpp, docs/reports/cj-flicker-lighting-contract.md
