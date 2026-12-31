# CJ flicker + ped-span contract verify (Mini-Team B lane)

Date: 2026-12-26. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Write scope honoured: `src/entities/chars_ambient.cpp`, `src/entities/chars_contract.cpp`, this report only.
Build: **not run** (`fast_build.py` explicitly out of scope) → no DLL produced, nothing deployed. Validation = syntax-only `cl /Zs` (§6).

Evidence: fresh log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`, session `02:14:04.905 → 02:15:39.738` (94.833 s, 6457 lines, 1,011,558 B), build `skygfx.asi` 2,735,104 @ 02:11:15; screenshots `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12\` (10 shots 02:14:29–02:15:31) + `Temp\opencode\cj_02h14_sheet.png`; cross-check `Temp\opencode\perf_console.txt` (independent perf-lane parse of the same log).

---

## TL;DR

| # | Question | Answer |
|---|----------|--------|
| 1 | Why 160 `[PedDirect]` > cap 128? | **Miscount.** 128 `[PedDirect]` + 32 `[PedAmbPin]` = 160. The cap held exactly (n=1..128, one session-global counter, no per-context counter, no reset on area change). |
| 1b | Was the budget still wasted? | **Yes (C-4 confirmed):** all 128 lines in **0.266 s** of the first cutscene, **zero** receipts for the remaining 76 s → no `ctx=gameplay` line existed to verify against. Fixed: per-tick + 250 ms gate, 128 kept as backstop, one `[PedDirectSum]` marker. |
| 2 | Per-span save/restore cost | `chars_PedFillLeave` issued **3 unconditional writes/span** (RpLightSetColor + RpLightSetFlags + LTM `at` store) over **190,596 spans / 94.8 s ≈ 2.0k spans/s (peak 10.7k/s)** → ~4k–21k RW calls/s. Now compare-before-write per field: common path = **0 writes**; `[PedFillPerf]` measures the real skip rate next run. |
| 3 | Is CJ flicker fixed? | **Not verified.** Cutscene receipts are stable where the pin acts (flags, ambient) and heading holds in 4–16-span blocks (no per-span flip), but `col` alternates 0.498↔0.523 (+12×0.996), `frameAt` still switches up to **3× per game tick**, and there is **no gameplay evidence at all** (budget burned). Stills can't settle it either. |
| 4 | Hardening done | 5 entries (§4). |
| 5 | C-5 (`chars_render.cpp:718-720`) | **Not touched — outside write scope.** Reported in §5. |

---

## 1. Audit: the "160 > cap 128" report

### 1.1 Arithmetic

```
grep -c "\[PedDirect\]"  skygfx_dbg.log  ->  128   (n=1..128, all unique, monotonic)
grep -c "\[PedAmbPin\]"  skygfx_dbg.log  ->   32   (cap-32 receipt, chars_render.cpp/main_ped.cpp)
                                              ---
                                              160
```

`grep -c "PedDirect"` (no brackets) also returns 128, so no `[PedDirect…]` sibling tag exists. Independent confirmation from the perf lane's own parse (`perf_console.txt`, top-flood tag #7): `PedDirect 128 lines 24212 B 1.98% … max/s=128 act_s=1` — i.e. **128 lines inside 1 active second**.

### 1.2 Hypotheses from the task, ruled out

| Hypothesis | Result |
|---|---|
| per-context counters | **No** — one `static int s_pedDirectLogged`, no ctx/area key. |
| reset on area change | **No** — no reset path exists; n is strictly increasing 1→128. |
| repeated cutscene burst | **Yes** — this is the real story, see 1.3. |
| counter bug / double emission | **No** — 128 unique `n=` values, one emission site (`chars_ambient.cpp`). |

### 1.3 What actually happened (C-4)

* All 128 lines: `ctx=cutscene area=14 cutscene=1`, `02:14:23.228 → 02:14:23.494` = **266 ms**, ticks `3305, 3469, 3512, 3537, 3569` (5 game ticks).
* Cause: the receipt was *change-only* after the first 16 lines, and the cutscene changes `col` on **every span** (per-entity game lighting, 0.498 ↔ 0.523) — so "changed" was true ~100 % of the time and the 128 cap evaporated in the opening burst.
* Consequence: `02:14:23.494 → 02:15:39.738` (76 s, all gameplay) contains **0 `[PedDirect]` lines**, so the audit's own step 3 (`grep … expect ctx=gameplay lines`) was unrunnable.

### 1.4 Fix (in `chars_ambient.cpp`)

* `kPedDirectBurst = 16` first lines unchanged (instant first-N evidence).
* Past the burst a line now needs **all** of: a state change **AND** a **new** `chars_GameFrameTick()` **AND** ≥ `kPedDirectWindowMs` (250 ms) since the previous line — the exact gate the C-4 recommendation asks for.
* `kPedDirectCap = 128` kept as the session backstop; a burst now costs `16 + 1` lines instead of 128, and the remainder spreads at ≥4 change-lines/s.
* One `[PedDirectSum] cap=128 suppressed=<n> ctx=… tick=… note=budget_exhausted` line fires at the moment the cap is hit, so post-cap silence is attributable instead of reading as a dead receipt. `[PedDirect]` line format is **unchanged** (existing parsers keep working); only new tags were added.
* `suppressed` counts *changed* states dropped by the gate/cap (unchanged states are not eligible past the burst, as before).

Projected replay of the fresh log under the new gate: 16 burst lines (tick 3305) + at most 1 line per later tick with 250 ms spacing ≈ **17–20 lines** from that cutscene, leaving ≥108 for gameplay.

---

## 2. Per-span cost of `chars_PedFillEnter` / `chars_PedFillLeave`

### 2.1 Volume (measured, not estimated)

`[PedAmbient]` / `[PedAmbientSum]` each print `n=` = outermost-Enter count for the window and reset it, so the sum over the 48 receipt lines = spans:

```
totalSpans = 190,596 over 94.833 s  ->  2,011 spans/s average
peak window n=21,455 / 2 s          ->  10,728 spans/s
```

(One caveat: the final partial window is never printed, so the true count is ≥190,596.)

### 2.2 What each Leave used to cost (unconditional, every span)

| Step | Before | After |
|---|---|---|
| `RpLightSetColor(pDirect, saved)` | **always** | only if Enter mutated it, or live ≠ saved |
| `RpLightSetFlags(pDirect, saved)` | **always** | only if Enter mutated it, or live ≠ saved |
| `RpLightGetFrame` + `RwFrameGetLTM` | always | always (needed to compare / detect re-parent) |
| `ltm->at = savedDir` store | **always** | only if Enter mutated it, or live ≠ saved |
| — | **3 writes + 1 store** | **0 writes + 0 stores** in the common case |

Expected skip rate is very high in the shipping config, because:

* `pedLightR/G/B/Mult` are **never written by any config parser** (only declared `skygfx.h:562`), and `Config configs[10];` is a zero-init global (`main.cpp:46`) → `fr=fg=fb=0` → `knobsActive == false` → **Enter writes no colour and no heading at all**.
* The fresh log shows `flags=1` on 128/128 lines, i.e. `rpLIGHTLIGHTATOMICS` was already set → the re-assert (the only Enter-side flag write) rarely fires.

So the saved work is `2 × RpLightSetColor/SetFlags + 1 LTM store` per span ≈ **4k–21k RW calls/s** removed. Honest caveat: `RpLightSetColor` is a copy + dirty-flag set and the forced FFP light upload happens at most once per frame anyway, so this is a *modest* win — its value is that it stops the dirty-flag churn and it is **measurable**:

### 2.3 New `[PedFillPerf]` receipt (measurement)

One line per 10 s while ped spans run (≈6 lines/min, first Leave seeds it):

```
[PedFillPerf] spans=%u colW=%u colS=%u flagW=%u flagS=%u dirW=%u dirS=%u frameSwap=%u
```

* `*S` = writes skipped by the compare rule (proof the rule is doing work),
* `dirW` = spans where a **foreign write landed mid-span** and the heading pin had to undo it — this is the number that answers the flicker question on the next run (§3),
* `frameSwap` = spans where the light was re-parented mid-span (dir restore deliberately skipped, §4).

### 2.4 Bigger per-span cost found, **not changed** (out of requested scope)

`chars_contract.cpp`'s entry/exit runs once per span too, and is far heavier than the fill: `chars_opaqueCapture` alone issues **19 Gets** (5 `RwRenderStateGet` + 7 `RwD3D9GetRenderState` + 7 `d3d9device->GetRenderState`), plus the 6 zwrite Gets, `ZState_Save`, `pipeEnterCullMode/AlphaMode`, ~20 entry sets, then `ZState_Restore` + `pipeExitAlphaMode/CullMode` + `chars_opaqueRestore` (~9 sets) at exit — **on the order of 50–70 device/RW state calls per span ≈ 10⁵/s** at the measured span rate. The opaque enforce already has a net-cost early-out; the **capture has none**. Recommendation: a follow-up lane with a change-guard (skip the 19 Gets when a per-frame cached signature already matches) — deliberately not attempted here (task 2 named FillEnter/Leave only, and the capture feeds the exit's hand-back correctness).

Same-pattern follow-up also available in this file: `chars_PedAmbientLeave` issues one unconditional `RpLightSetColor(pAmbient, saved)` per span; it can use the identical compare rule (safe for the same dirty-flag reason). Not done — outside the requested function pair.

---

## 3. CJ flicker verification (task 3) — **NOT VERIFIED as fixed**

### 3.1 Log evidence (128 `[PedDirect]` lines, cutscene only)

| Field | Distribution | Reading |
|---|---|---|
| `flags=` | **128/128 = 1** | `rpLIGHTLIGHTATOMICS` held for every logged span → the span-local activation re-assert is in force; the "FFP loses the whole direct term" dark-frame mechanism is not firing. (Receipt prints *after* the re-assert, so this proves the in-force end state, not that the re-assert ran; `flagW` in `[PedFillPerf]` will show how often it actually fired.) |
| `amb=` | **128/128 = (0.150,0.150,0.150)** | No ambient flip inside the cutscene. |
| `col=` | 72×`0.498`, 44×`0.523`, **12×`0.996`** | **Not stable.** Alternates span-to-span after n=16. |
| `frameAt=` | 69×`(-0.020,-0.020,1.000)`, 59×`(-0.842,0.378,-0.385)` | Two headings, **block-structured**, not per-span: |

```
tick 3305: n=1..31    outdoor (-0.842,0.378,-0.385)  31 spans   1 block
tick 3469: n=32..47   vertical(-0.020,-0.020,1.000)  16 spans   2 blocks
          n=48..51    outdoor                        4 spans
tick 3512: n=52..55 / 56..59 / 60..71                4/4/12     3 blocks
tick 3537: n=72..88 / 89..92 / 93..108               17/4/16    3 blocks
tick 3569: n=109..112 / 113..128                     4/16       2 blocks
```

**What this supports**

* The old signature was heading flipping **between passes of the same ped**; now the heading holds for **4–16 consecutive spans** and `col`/`flags`/`amb` are constant *within* a span by construction (Enter captures → both dual passes draw → Leave hands back). No every-span alternation remains.
* Nothing in this TU creates the toggles: with `knobsActive == false`, `chars_PedFillEnter` writes **no colour and no heading**; `chars_PedFillLeave` only ever writes back the Enter-time value. The 0.498/0.523/0.996 values and the two headings are therefore **game/other-module driven** (per-entity lighting setup + the light frame's LTM between spans).
* `0.996` is **not** our old whiteout raise: the only mod writers of `pDirect` colour are `weather_dir.cpp:45` (gated `*CGame__currArea != 0` → returns before the write; the cutscene is `area=14`) and `main_lights.cpp:50` (PIPELINE_MOBILE only); `pedLight*` knobs are inert (§2.2). `0.996 = 2 × 0.498` and it lands on every 4th span (n=48,52,56,60,64,68 / 89,93,97,101,105,109) — a per-entity-type game colour, but it is the exact value the whiteout audit names, so it is flagged for the cutscene-whiteout owner (`visual-issues-02h14.md` F1).

**What this does NOT support**

* `frameAt` still switches **up to 3× inside one game tick** (ticks 3512/3537) — the inter-span heading toggle the lighting audit flagged is **still present**; only its rate dropped from every-span to block-wise.
* `col` is **not** constant, so the audit's criterion "`col=` constant" fails as written (it is game-driven per entity; the criterion should be re-scoped to "constant *within* a span", which the log cannot show — it prints Enter-time state only).
* **Zero gameplay receipts**: with the budget exhausted at 02:14:23.494 there is no `ctx=gameplay` line anywhere, so the run cannot confirm or deny gameplay stability at all. This is exactly what the C-4 fix restores.

### 3.2 Screenshot evidence

* 10 fresh shots exist (6 cutscene 02:14:29–38, 4 gameplay 02:15:02–31) plus `cj_02h14_sheet.png`.
* `docs/reports/visual-issues-02h14.md` (independent lane, same run) states explicitly: *"that run's per-frame CJ brightness flicker (`cj-flicker-*`) **cannot be confirmed or denied from stills** — status unchanged."* Its own findings are about **static** exposure (F1 cutscene whiteout `preClip=12.5%`, F2 gray veil), not frame-to-frame alternation.
* The contact sheet's `DARK lum=` / `BRIGHT lum=` labels compare **different** shots (different scenes/crops), so they are not a flicker pair and are not used as evidence here.

### 3.3 Verdict

**Not verified as fixed — and not verifiable from this run.** Stable where the contract acts (flags, ambient, intra-span pinning), but the two fields the audit asked to see constant (`col`, `frameAt`) still move, and there is no gameplay coverage. Next-run checklist (all now possible):

1. `grep "\[PedDirect\]" log | grep ctx=gameplay` → must be non-empty (C-4 fix).
2. `grep "\[PedDirect\]" log | grep -c "flags=0"` → must be 0.
3. `grep "\[PedDirect\]" log` → no *every-span* `frameAt` alternation (block-wise is currently the observed game behaviour; the audit criterion should be restated as "no per-span flip").
4. `grep "\[PedFillPerf\]" log` → `dirW` tells directly whether a foreign write lands **inside** a span (the only way the pin can be bypassed during the two dual passes); `colS/flagS/dirS` give the measured write savings.
5. `grep "\[PedDirectSum\]" log` → if present, silence afterwards is by design.

---

## 4. Hardening / fault cleanup (task 4)

| Where | Change | Why |
|---|---|---|
| `chars_ambient.cpp` `chars_PedFillEnter` | `s_pedFillWroteColor/Flags/Dir` reset **with the saves, before** `s_pedFillApplied = true`; each bit set **before** its write | Publish-before-write: a fault between the flag and the write still leaves `Leave` a debt to undo; a stale `true` from the previous span can never force a needless write. |
| `chars_ambient.cpp` `chars_PedFillLeave` | Frame-identity guard: the saved heading is only stamped back when `RpLightGetFrame(pDirect)` is **the same frame Enter captured** (`frameSwap` counted otherwise) | A light re-parented mid-span must not receive our old heading; the abandoned frame is simply left alone. |
| `chars_ambient.cpp` compares | `chars_FillColEq` / `chars_FillDirEq` are exact `==` | NaN ≠ NaN, so a poisoned field always reads as "differs" → the restore write runs (fail-safe direction). |
| `chars_contract.cpp` `chars_pedSpanClose` orphan branch | added `chars_PedExitContract();` (depth-gated, no-op at 0) | `chars_pedSpanOpen` runs the entry contract **before** it marks the ambient debt, so a span can own a live `s_contractDepth` while `open` is still false. `chars_pedSpanAbort` already balanced that; a frame-boundary close reaching the orphan branch would otherwise strand the depth and every forced Z/alpha/cull/opaque state for the session. |
| `chars_contract.cpp` `chars_PedEntryContract` reset block | `s_pedZCapValid = false;` added to the balance-bit reset | The Z bit was the only balance bit not reset with the others, contradicting the block's own rule ("only a capture THIS span completed may be handed back"): a stale `true` from a faulted previous exit survived into the window before `ZState_Save` and would push the pre-seeded canonical triple over a caller baseline this span never captured. |

Not changed (already sound, verified while auditing): entry reset-before-faultable-calls, `s_pedZCapValid` cleared immediately after its restore (before the later hand-backs), consume-after-replay idempotence (a defensive second exit cannot replay a snapshot twice), `s_pedAmbDepth`/`s_pedFillApplied` no-ops at depth 0.

---

## 5. Reported, NOT touched: C-5

`docs/reports/startup-issues-audit.md` **C-5** → `src/entities/chars_render.cpp:718-720` (+ `:690-737`): `chars_pedDrawAmbPin` re-arms `pAmbient` with a transient perturbation (`RpLightSetColor(pAmbient,&pert)` then `&target`) that `__finally` does not restore if a fault lands between the two calls, and the single `s_ambPinActive` flag assumes non-nested draws.

**Outside this lane's write scope** (`chars_render.cpp` is not one of the three writable files) → not modified. Recommended fix per the audit: save `pAmbient->color` and restore it in the pin/unpin pair (or SEH-wrap the perturbation), and convert `s_ambPinActive` to a depth counter. Note the pattern is the same family as §2's compare-before-write work, so it could be picked up by the same follow-up lane.

---

## 6. Checks run

| Check | Command / method | Result |
|---|---|---|
| Receipt count vs cap | `grep -c "\[PedDirect\]"` / `grep -oE "n=[0-9]+" \| sort -u \| wc -l` | 128 / 128 → **cap exact, no over-emission** |
| The reported 160 | `grep -c "\[PedAmbPin\]"` | 32 → 128+32 = **160, miscount confirmed** |
| Independent cross-check | `perf_console.txt` top-flood tag #7 | `PedDirect 128 lines … max/s=128 act_s=1` |
| Burst window | first/last `[PedDirect]` timestamps + `tick=` set | `02:14:23.228→.494` (266 ms), 5 ticks → **C-4 reproduced** |
| Gameplay coverage | `[PedDirect]` lines after `02:14:23.494` | **0** |
| Field stability | `grep -oE` distributions of `col=/flags=/amb=/frameAt=` | flags 128/128 `=1`; amb 128/128 constant; col 3 distinct + alternation; frameAt 11 blocks / ≤3 switches per tick |
| Span volume | sum of `n=` over 48 `[PedAmbient*]` lines | 190,596 spans / 94.833 s (≈2.0k/s, peak 10.7k/s) |
| Knob state | `grep pedLight` in `src/` + `skygfx.ini` + `Config configs[10]` zero-init | never parsed → **knobs inert**, Enter writes nothing |
| Mod writers of `pDirect` colour | `grep RpLightSetColor(pDirect\|pDirect->color\s*=` | only `weather_dir.cpp:45` (outdoor-gated) + `main_lights.cpp:50` (MOBILE) → `0.996` is not ours |
| **Compile (syntax only)** | `cl /Zs /nologo /EHsc /D NDEBUG … chars_ambient.cpp chars_contract.cpp` (VS2022 x86, vcxproj include set) | **`CL_EXIT=0`** — only pre-existing `C4005 '_CRT_SECURE_NO_WARNINGS' redefinition` from `skygfx.h(2)` |
| `fast_build.py` | — | **not run** (explicitly out of scope) |
| Deploy | — | **not run** (no DLL built) |
| Game/quiet window | `tasklist /FI "IMAGENAME eq gta_sa.exe"` @ 02:34 UTC | **not running** — checks performed in the quiet window |

Skips: no runtime verification (needs a fresh run after a build), no link/obj generation (`/Zs` only), no shader work, no measurement of the actual skip rate (that is what `[PedFillPerf]` collects next run).

---

Fix type: flicker+perf | Duration: 2026-12-26 02:27–02:54 UTC | Files: src/entities/chars_ambient.cpp, src/entities/chars_contract.cpp, docs/reports/cj-flicker-contract-verify.md
