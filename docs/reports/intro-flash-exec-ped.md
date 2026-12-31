# Intro-cutscene flashing lights — ped-span execution lane (write scope: chars_render.cpp / main_ped.cpp / chars_contract.cpp)

Lane: implementation (P2 ped-side). Reads first: `intro-flash-lighting-plan.md` (rank 1/2/3),
`intro-flash-log-forensics.md`, `intro-flash-render-state-plan.md`, `cj-flicker-draw-path.md`,
`cj-flicker-verify-02h14.md`. Rules kept: `tools/fast_build.py` NOT run, no taskkill, no writes
to `E:\games\gtasa_skygfx_plus\`, game not launched (orchestrator owns the single build once
lanes settle). Validation = `cl /Zs` + `cl /c` only, output to the session temp dir.

Write scope respected: only the three source files below + this report. `chars_ambient.cpp`
and `main_lights.cpp` (sibling lanes) untouched; no cross-lane symbol is referenced (verified:
`chars_CutsceneLightAssert` / `PostFxCutsceneActive` do not exist in the tree at edit time, so
this lane uses only raw `CCutsceneMgr__ms_running`).

---

## 1. Root-cause mapping (what THIS layer contributed)

The lighting plan's writer C is *this lane's* code. Per span/atomic the ped draw path did:

| mechanism | where (pre-edit) | rank it feeds |
|---|---|---|
| `chars_PedAmbientEnter()` per **clump span** (saves pAmbient + pDirect colour/flags/`ltm->at`, force-activates `rpLIGHTLIGHTATOMICS`, writes pinned ambient) + `chars_PedAmbientLeave()` at span close **restores the per-entity game churn** for the next draw | `chars_contract.cpp chars_pedSpanOpen/Close/Abort` → `chars_ambient.cpp` | rank 1 (flags churn, `flagW` 35–71 %), rank 2 (heading restore), rank 3 (ambient 3-state reinstated at Leave) |
| `chars_PedAmbientEnter/Leave` **per atomic** for cutscene default-pipe actors AND per atomic for skinPipe when the span hook is not installed | `main_ped.cpp myDefaultCallback` (old :711-729) | rank 1+3 at *atomic* granularity — the worst strobe: Enter/Leave save+restore around every single atomic of the intro's ~1000s of prop/ped spans/s |
| `chars_pedDrawAmbPin`/`pedDrawAmbPin` **per atomic**: 2×`GetRenderState(AMBIENT)` + dirty re-arm (`RpLightSetColor` perturb on `pAmbient`) + L2/L3 force of `D3DRS_AMBIENT` | `chars_render.cpp` / `main_ped.cpp` | overhead per atomic during cutscene; with Enter skipped it would force the *game's per-entity* ambient into the device per atomic (re-asserting the churn) |

Prolog makes it pathological: the game churns `pDirect`/`pAmbient` per entity
(`SetLightColoursForPedsCarsAndObjects` / `DeActivateDirectional`, plan §2.3) and our Enter/Leave
pair *saved that churn at Enter and re-instated it at Leave* — a per-span ping-pong against the
game's own per-draw writes (`[PedOwnerOrder]` 0.150/0.103/0.000, 15 flips in 19 ms;
`[PedDirectSum] suppressed=194175`).

**Fix (this lane): during `CCutsceneMgr__ms_running` the ped spans take NO light debt and make
NO light writes — assert-only (one bounded edge receipt). Gameplay (flag false) is
byte-identical to before.** Canonical cutscene light state is owned by the sibling lanes
(main_lights.cpp choke-point hooks + chars_ambient.cpp canonical state/assert); this lane only
stops the span layer from fighting it. No per-atomic overhead in cutscene: the gate is one
global read + two compares, and the pin/Enter bodies are never entered.

## 2. Edits (file:line, current tree)

### `src/entities/chars_contract.cpp`
- `:8` — `#include "diagnostics.h"` (for `g_diagLevel` in the bounded receipt gate; same
  include the other entity TUs already use).
- `:566-599` — new static `chars_cutsceneLightNoop()`: raw `CCutsceneMgr__ms_running`, edge
  detection (`s_cutLightPrev`), bounded `[PedCutLight] path=span engage ambNoop=1 pin=0`
  (cap 8/TU, `g_diagLevel < 2`), returns the flag. Comment block documents the strobe, the
  debt-flag balance and the gameplay/lf invariance.
- `:628-631` — `chars_pedSpanOpen`: `chars_PedAmbientEnter()` + `ambOverridden = true` now run
  only when `!chars_cutsceneLightNoop()`. **Balance by construction:** `ambOverridden` is set
  in the same branch as the Enter, and all three Leave sites (`:666` orphan, `:684` normal
  close, `:720` abort) are already guarded by `ambOverridden`, so a cutscene span owes nothing
  and a span opened before the flag rose still releases normally (mid-span flag flip is safe
  in both directions).
- **Not touched:** lane-7 entry-reset/balance-bit blocks (`s_opCapValid`/`s_alphaTouched`/
  `s_cullTouched`/`s_pedZCapValid` reset at `:350-363`, idempotence consume at `:549-551`),
  the Z/alpha/cull/opaque contract, `[PedOwnerOrder]` receipts, SEH abort/close paths.

### `src/entities/chars_render.cpp`
- `:744-766` — new static `chars_cutsceneLightNoop()` twin (receipt `path=spanpin`).
- `:777-778` — `chars_pedDrawAmbPin()`: cutscene early-out immediately after the
  `chars_lf() || !pAmbient` guard — **before** any state is touched (no save, no receipt, no
  `RpLightSetColor` re-arm, no force, no claim) → caller's `ambPinned` stays false → the
  `__finally` unpin/defer never runs; balance holds by construction. The C-5 machinery
  (`s_ambPinTarget`, `s_ambPinPertLive`, depth counter, `__finally` rollback, span-held
  defer/drain, `chars_pedDrawAmbReleaseAll`) is unchanged and still fully exercised in gameplay.
- **Not touched:** dual-leg force gating (`ambPinned`), claim/defer/drain model, clump-span
  wrapper, `[PedAmbPin]` receipt code + cap 32, frame-boundary `chars_pedDrawAmbReleaseAll`,
  hygiene/stage-0/cull blocks.

### `src/core/main_ped.cpp`
- `:164-191` — new static `pedCutsceneLightNoop()` twin (receipt `path=defcb`).
- `:215-218` — `pedDrawAmbPin()`: same cutscene early-out as the span twin (no claim/force;
  `ambPinned=false` in `__finally` balance).
- `:745-774` — `myDefaultCallback` ambient block restructured:
  - `bool csNoop = pedCutsceneLightNoop();` once per callback;
  - `isPedPipe` branch: Enter + `[Ped] pAmbient override` receipt only when `!csNoop`
    (cutscene → no per-atomic Enter/Leave, receipt suppressed because nothing is overridden);
  - `else if(CCutsceneMgr__ms_running)` (cutscene default-pipe actors): **receipt only** —
    the per-atomic `chars_PedAmbientEnter()` + `ambOverridden` are gone; `[PedLight]
    ctx=cutscene-default ... noop=1` keeps the audit receipt (same fields + `noop=1`), throttled
    by the existing `dbglogThrottleCached` (10 s lane).
  - `__finally` (`:874`) unchanged: `if(ambOverridden) chars_PedAmbientLeave();` — guarded,
    so no Leave runs for a cutscene callback.
- **Not touched:** entry contract (Z/alpha/cull), dual pass, shader hygiene, `[CutsceneObj]`
  receipt, `pedDrawAmbUnpin`/C-5 rollback, `[PedAmbPin]` cap 32, `pedDrawAmbForce`.

### legacyFaithful
`chars_pedSpanOpen`, `chars_pedDrawAmbPin` and `pedDrawAmbPin` all test `chars_lf()` **before**
the new helper, and the ambient block is already inside `!chars_lf()` → under
`legacyFaithful=1` the helper is never called: **zero new receipts, zero new writes** (P1
invariant holds).

## 3. Expected receipts / acceptance (next intro run)

New (bounded, ≤8 per TU, realistically 1–3 lines total):
- `[PedCutLight] path=span|spanpin|defcb engage ambNoop=1 pin=0` — fires on each
  false→true edge of `CCutsceneMgr__ms_running` (intro: prolog1 entry; a second edge if the
  prolog1→prolog3 `cut=0` gap is spanned by a call).

Changed meaning, same throttle:
- `[PedLight] ctx=cutscene-default ... amb=(...) area=... noop=1` — now proves a *no-mutation*
  cutscene-default draw (was: Enter taken).

Must hold:
1. **No strobe from this layer during cutscene:** zero `[Ped] pAmbient override`,
   zero `[PedAmbPin]` lines while `cut=1` (no claims → no pin traffic), no per-atomic
   Enter/Leave — `[PedOwnerOrder]` open/close stay balanced (cap 16, no `ev=orphan_*` growth).
2. **Gameplay parity:** after the intro (and in a gameplay session) `[PedAmbPin]`
   (`devPre` flip channel, cap 32), `[PedDirect]` (cap 128, burst gate), `[PedFillPerf]`,
   `[PedAmbientSum]` reproduce the archive ranges — the CJ flicker fixes are untouched
   gameplay code.
3. **Contract/lane-7:** `[PedOwnerOrder] cdepth` 1→0 per span unchanged; no new
   `[PedOwnerOrder] ev=abort` anomalies; `s_opCapValid`/`s_pedZCapValid` reset/idempotence
   behaviour byte-identical (code untouched).
4. **`legacyFaithful=1`:** zero `[PedCutLight]` lines, logs otherwise unchanged.
5. Receipt caps unchanged: `[PedAmbPin]` 32/TU, `[PedDirect]` 128, `[PedLight]` 10 s throttle,
   `[PedCutLight]` ≤8/TU.

**Coordination notes for the orchestrator / sibling lanes:**
- `chars_PedDirectReceipt` / `[PedFillPerf]` / `[PedAmbientSum]` are driven from
  `chars_PedAmbientEnter → chars_PedFillEnter`. With this lane's cutscene no-op they stop
  firing **from ped spans during cutscene** (they continue to fire normally in gameplay). The
  plan's §5 cutscene acceptance for those tags must be read from the sibling lanes' own
  cutscene receipts (`[CutsceneLight]` / choke-point asserts), not from ped spans.
- This lane depends on the sibling main_lights.cpp choke point for the canonical cutscene
  ambient/direct colour (esp. interior: game `tcAmb=(0,0,0)` — without the canonical write,
  cutscene peds fall back to game per-entity ambient; our span no longer raises it to the
  0.150 floor during cutscene by design).
- `[PedFillPerf] flagW=0` during cutscene is now satisfied *by absence* (no Fill spans from
  ped draws); if the orchestrator wants the counter live during cutscene, the chars_ambient
  lane must emit it from its own assert path.

## 4. Validation

| check | command | result |
|---|---|---|
| syntax | `cl /Zs` (VS2022 vcvars32, vcxproj include set, RW headers `external/d3d9`) on `chars_contract.cpp`, `chars_render.cpp`, `main_ped.cpp` | **ZS_EXIT=0** — only pre-existing C4005 `_CRT_SECURE_NO_WARNINGS` redefinition (`src/skygfx.h:2` vs the check's `/D`, artifact of the command line) |
| full compile + SEH semantics (C2712 class) | `cl /c /EHsc /W3 /D NDEBUG … /Fo<C:\...\Temp\opencode\zs_pedlane\>` per TU | **chars_contract EXIT=0, chars_render EXIT=0, main_ped EXIT=0**; same single pre-existing C4005 warning each |
| out-of-scope files | `git status` (note: the three sources are untracked `??` in this tree — pre-existing state, edits verified by grep + compile) | `chars_ambient.cpp`, `main_lights.cpp`, `pipeline_ambient.cpp`, postfx files, INI untouched by this lane |
| repo hygiene | `find . -name "*.obj" -newermt "-30 minutes"` | empty — all compiler output went to the session temp dir; no stray artifacts |
| fast_build / deploy / game | — | **skipped by brief** (`tools/fast_build.py` not run, no taskkill, no `E:\games\...` writes; game not launched) |
| runtime log verification | — | **skipped** — needs the orchestrator's single build + an intro run; acceptance in §3 |

Fix type: bugfix (cutscene ped spans assert-only: removed per-span/per-atomic pDirect+pAmbient save-force-restore strobe + cutscene pin overhead; gameplay CJ-flicker fixes and contract balance untouched) | Duration: 04:58-05:18 UTC | Files: src/entities/chars_render.cpp, src/core/main_ped.cpp, src/entities/chars_contract.cpp, docs/reports/intro-flash-exec-ped.md
