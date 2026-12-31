# Crash / black-mass location history

Lane: RR1 (read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Date: 2026-12-21.
Inputs: `gta_sa_S8TTCmJUnh.jpg` (newest), `gta_sa_u5O5pt7Zku.jpg`, `gta_sa_i3mDJw8uX1.png`
(all read from `C:\Users\aaaaaaaaa\Documents\ShareX\Screenshots\2026-12`).

---

## 1. Location verdict

| Capture | HUD overlay | Verdict | Evidence |
|---|---|---|---|
| `gta_sa_S8TTCmJUnh.jpg` (newest) | `B 12-21 17:18 \| T 17:53:23.546 \| 140 FPS \| F 0 \| C 0x0000` | **Los Santos International Airport, arrivals-hall interior** (baggage carousel) | CJ in white tank top + jeans in the carry pose over a luggage carousel with an orange suitcase; "Arrivals / Legadas" flight board listing LIBERTY, VICE, CARCER, LEIT…, TO…NG, …OP flights; ceiling-panel interior. Identical composition to `gta_sa_d7czO0jzON.jpg`, catalogued as "Los Santos airport arrivals hall interior; CJ in the carry pose, suitcase on the baggage carousel" (`docs/artifacts/shot-batch-S7.md:14`). |
| `gta_sa_u5O5pt7Zku.jpg` | `B 12-21 14:59 \| T 15:09:23.786 \| 34 FPS \| F 0 \| C 0x0000` | **Same airport arrivals hall**, same pose/camera, earlier capture | Same frame content as above (board, carousel, suitcase, CJ carry pose). |
| `gta_sa_i3mDJw8uX1.png` | `B 12-21 02:27 \| T 02:31:19.905 \| 20 FPS \| F 0 \| C 0x0000` | **Jefferson (Los Santos) residential alley, night**, third-person camera behind CJ | Two walls, road, street lamp, palm/trees, dark passage ahead. The same capture is dissected in `docs/artifacts/scour-1.md:6-8` and `docs/artifacts/poolbatch-P1.md:14,18`; the alley is named in the intro sequence as "Jefferson alley" (`docs/artifacts/intro-alpha-analysis.md:10`) and a sibling alley capture carries a "Jefferson watermark" (`docs/artifacts/screenshot-catalog-2026-12.md:39`). |

**Key fact for the airport:** it is a *real map interior*, not a test cell -
`levelmap.ide:3967-3969 AIRPORT_int2/AIRPORT_FRONT/BAG_BELT2, interior 14`
(cited at `.serena/memories/round6-directives-2026-10-08.md:501`). "Airport interior"
in this corpus therefore means the intro-cutscene / free-roam airport cell, and the
S7/S8 captures and the intro batch are the same location class.

> The two airport captures themselves are **not individually catalogued** - the
> catalog only carries the sibling files (S7 `d7czO0jzON`, S8 `CSzG8VVGFT`, and
> the 01:17 rows `zJ634uJb3C` / `SGO64ERZjY` / `4P19UGBF5c`). The findings below
> apply to them by scene identity.

**No crash is tied to either location.** The only airport-adjacent crash in the
corpus is the `0x7F9A3C` NULL read at a device reset during the loading→game
transition; it was root-caused and fixed (`fix-21`) and the user retest confirmed
no crash (`.serena/memories/round6-directives-2026-10-08.md:484,487`). It is not
location-specific. The one attempt to analyse the alley capture for crash
content was BLOCKED because the lane was text-only (`docs/artifacts/crashbatch-5.md:5`).

---

## 2. Every prior mention (file:line)

### 2a. Airport interior scene

| # | Mention | What it says |
|---|---|---|
| 1 | `docs/artifacts/shot-batch-S7.md:14` | Scene = LS airport arrivals hall; carry pose, suitcase on carousel |
| 2 | `docs/artifacts/shot-batch-S7.md:35` | D1 - CJ under-lit vs the room (ped-ambient class) |
| 3 | `docs/artifacts/shot-batch-S7.md:36` | D2 - ceiling fixture is the *dimmest* bright object; bright-rectangle family |
| 4 | `docs/artifacts/shot-batch-S7.md:37` | D3 - no contact shadow under suitcase / CJ / sign posts |
| 5 | `docs/artifacts/shot-batch-S7.md:38` | D4 - no ambient occlusion at corners/contacts |
| 6 | `docs/artifacts/shot-batch-S7.md:39` | D5 - aliasing / moiré on ceiling, ropes, CJ edges |
| 7 | `docs/artifacts/shot-batch-S7.md:41` | D7 - right-hand wall/opening hard-edged dark mass (L 52) - watch list |
| 8 | `docs/artifacts/shot-batch-S8.md:25` | Scene = airport terminal, Juank Air ticket counter |
| 9 | `docs/artifacts/shot-batch-S8.md:45` | D1 - dark recess masses (conveyor opening, right doorway), near-featureless |
| 10 | `docs/artifacts/shot-batch-S8.md:46` | D2 - untextured flat-shaded grey blocks |
| 11 | `docs/artifacts/shot-batch-S8.md:49` | D5 - no contact/blob shadows |
| 12 | `docs/artifacts/shot-batch-S8.md:65` | "This frame's only real 'black mass' candidates are these two rows" (D1, D2) |
| 13 | `docs/artifacts/shot-batch-S8.md:76` | Partial matches: BLD black-mass, TEX, AMB-PED, HUD |
| 14 | `docs/artifacts/screenshot-catalog-2026-12.md:22` | #12 airport arrivals - ceiling light black rectangle + blown glow, sev 3 |
| 15 | `docs/artifacts/screenshot-catalog-2026-12.md:23` | #13 airport - same ceiling-light artifact |
| 16 | `docs/artifacts/screenshot-catalog-2026-12.md:24` | #14 airport arrivals luggage - grey/black smudges, sev 2 |
| 17 | `docs/artifacts/light-defects.md:28` | Airport ceiling light = black rotated rectangle + glow blob, sev 3 |
| 18 | `docs/artifacts/intro-shadows-analysis.md:38` | #23 airport interior - clean reference, no shadows expected/broken |
| 19 | `docs/artifacts/intro-pbr-analysis.md:36` | #9 airport walls/railings - flat, no specular, no env |
| 20 | `docs/artifacts/intro-lights-analysis.md:17` | Airport interior - no light feature on screen |
| 21 | `docs/artifacts/intro-lighting-analysis.md:43` | Airport interior - flat but clean, no black crush |
| 22 | `docs/artifacts/intro-geometry-analysis.md:60` | Airport interior - clean, letters and pillars intact |
| 23 | `docs/artifacts/intro-materials-analysis.md:100` | Airport interior - sign text, skin, wall, railing, stairs correct |
| 24 | `docs/artifacts/intro-alpha-analysis.md:10` | Intro order: airport cutscene → LS PD arrest → night drive → Jefferson alley |
| 25 | `docs/reports/shad-A1-captures.md:28` | #14 airport interior - no contact shadows (low conf., may be expected) |
| 26 | `.serena/memories/round6-directives-2026-10-08.md:422` | User symptom: overbright airport interior |
| 27 | `.serena/memories/round6-directives-2026-10-08.md:431` | User: interior airport part looks CORRECT; remaining = outdoor cutscene dark (do not conflate) |
| 28 | `.serena/memories/round6-directives-2026-10-08.md:434` | exp-12 - interior area from `CGame__currArea` poisons timecycle during cutscene |
| 29 | `.serena/memories/round6-directives-2026-10-08.md:488` | exp-19 - washed-out interiors: postfx skipped on cutscene frames |
| 30 | `.serena/memories/round6-directives-2026-10-08.md:499` | User: opaque walls/signage ghosted semi-transparent (airport cutscene interior) |
| 31 | `.serena/memories/round6-directives-2026-10-08.md:501` | Airport = real map interior (levelmap.ide:3967-3969); ghosting = wrong blend on OPAQUE geometry |
| 32 | `.serena/memories/round6-directives-2026-10-08.md:502` | exp-20 - overexposure: IVGrade 2.5 + double grading during cutscene |
| 33 | `.serena/memories/round6-directives-2026-10-08.md:503` | exp-21 - default-pipe (pipe==NULL) has no entry contract = most plausible ghosting path |

### 2b. Jefferson alley scene (`i3mDJw8uX1` and the same-minute cluster)

| # | Mention | What it says |
|---|---|---|
| 1 | `docs/artifacts/scour-1.md:6-8` | Image identity: i3mDJw8uX1, 02:31:21, night |
| 2 | `docs/artifacts/scour-1.md:26` | D3 - giant black mass over the sky, upper-left, 100 % `(2,2,2)`, sev 5 |
| 3 | `docs/artifacts/scour-1.md:27` | D4 - pure-black facade + black garage interior |
| 4 | `docs/artifacts/scour-1.md:28` | D5 - pure-black object/ped silhouette on pavement |
| 5 | `docs/artifacts/scour-1.md:30` | D7 - night exposure/ambient crush |
| 6 | `docs/artifacts/poolbatch-P1.md:14` | Same file under review |
| 7 | `docs/artifacts/poolbatch-P1.md:54` | D4 - alley passage black void; `[BldBlack] tcAmb=0.041-0.048 floored=0`; STILL-OPEN |
| 8 | `docs/artifacts/crashbatch-5.md:5` | Attempt to analyse i3mDJw8uX1 - BLOCKED (text-only lane) |
| 9 | `docs/artifacts/screenshot-catalog-2026-12.md:39` | #29 alley dawn (Jefferson watermark) - back wall pitch black, sev 3 |
| 10 | `docs/artifacts/shadow-brightness-defects.md:138` | Same alley capture - back wall black, side walls lit, BLD class |
| 11 | `docs/artifacts/intro-alpha-analysis.md:10` | Names the alley as Jefferson |
| 12 | `docs/reports/log-mining-0231.md:1` | Log mining of the 02:28-02:31 session that contains the capture |
| 13 | `docs/reports/black-mass-log-reconciliation.md:1` | Black-mass reconciliation of the same 02:28-02:31 session |
| 14 | `docs/reports/black-mass-log-reconciliation.md:163-203` | 24 captures >40 % black in that session; per-capture table |
| 15 | `docs/reports/black-mass-consolidation.md:26` | M1 giant world wedge = dominant class; (a) building PBR zero-output best fit, (b) stencil volume un-excluded |
| 16 | `docs/reports/black-mass-consolidation.md:236-271` | Verdict + exact §4 discrimination plan (never executed at this corner) |
| 17 | `docs/artifacts/poolbatch-P2.md` … `poolbatch-P9.md` | Same-minute alley-corner cluster (P7 `:13` "residential alley at dusk - two walls, street lamp, road"); each repeats the M1/M3 classes |

No location-relevant entries exist in `.opencode/memory-bank/*` (grep for
airport/juank/carousel/arrivals/alley/Jefferson/black mass → no matches), nor in
`docs/MASTER-TODO.md` or `docs/plans/backlog-100.md` under those terms.

---

## 3. Prior attempts count

Counting one attempt per distinct document or fix wave that investigated/fixed a
crash or black-mass sub-defect at these scenes (mentions above collapse):

| Location | Attempts | Breakdown |
|---|---|---|
| Airport interior | **19** | 6 intro-analysis docs (clean reference), catalog #12-14, light-defects, S7, S8, shad-A1 #14, exp-8, exp-12, exp-19, exp-20, exp-21, fix-5..7, fix-9..11, fix-17..20, fix-21, fix-22, fix-23, fix-25, fix-26..30 |
| Jefferson alley | **14** | catalog #29, shadow-brightness #29, scour-1, poolbatch-P1, crashbatch-5 (blocked), poolbatch-P2..P9 (8), log-mining-0231, black-mass-log-reconciliation, black-mass-consolidation |
| **Total** | **33** | |

---

## 4. What was tried

### 4a. Airport interior

| Theme | Fixes tried | Result |
|---|---|---|
| Ambient / timecycle | 0.85 mult, `ClampAmbientToSky`, 0.05 floor, `kNightAmbientFloor=0.35` (`pipelinecommon.cpp:175,224`), `ambientMult` INI, `dnBal` repair (`fix-11`), alt timecyc disabled (`fix-23`) | Interior still flat/no specular; the cutscene interior-block source (exp-12) was diagnosed but the camera-outdoors fallback was only *proposed* |
| Cutscene postfx gating | `fix-25` - HeightFog / GodRays / IVGrade / PipeChain no longer skipped on cutscene frames | Overexposure addressed; double-grading bounded by `fix-30` exposure clamp |
| Blend / render-state leaks | `fix-5..7`, `fix-17..20`, `fix-22`, `fix-26..30` (RW cache vs raw L3 desync, corona exit restore, default-pipe contract, flush→L3→L2 doctrine) | Ghosting class root-caused; the shield still leaks `zf=8 ALWAYS` at some flushes (`poolbatch-P1.md:52`) |
| Corona black-quad (ceiling light) | `fix-17..20`, `fix-22` ZTEST enforcement | `light-defects.md:28` still lists the airport ceiling black rectangle; **no re-capture after the fixes** |
| Contact shadows / SSAO / AA | None - only diagnosed (`shot-batch-S7.md:37-39`, `shot-batch-S8.md:49`, `shad-A1-captures.md:28`) | Never tested |
| Crash | `fix-21` (`0x7F9A3C` NULL read at device reset) | Fixed, user retest confirmed no crash - not location-specific |

### 4b. Jefferson alley

| Theme | Fixes tried | Result |
|---|---|---|
| Ambient floor / night crush | `kNightAmbientFloor=0.35`, `LiftAmbientToFloor`, absolute floors (`pipelinecommon.cpp:137,175,224,409-412,471`) | Floor only lifts `c4` (0.202); `tcAmb` stays 0.041 and multiplies - class survives (`poolbatch-P1.md:54`) |
| Shadow contract | `shadowContractEnable=1` was live for the first time in this session (`poolbatch-P6.md:40`); `SP_ShadowVolume` still had no caller | M1 mass persists with the contract ON |
| Corona depth shield | `coronaBlendShield=1`, `coronaZtest=1`, `spriteStateShield=1`, `spriteFlushShield=1` | Still leaks `zf=8 ALWAYS`; enforcement only at window close |
| Ped texture (D1) | W4 peds backport, `pedTexResync=1` | FIXED-EXPECTED but does not take |
| `[BldBlack]` receipt | Now exists in the GTAIV path (88,758 lines, `poolbatch-P1.md:39`) | Inputs clean (`rawAmb=0.202`, `matCol>=128`, texture bound) → black is downstream |
| Black-mass discriminators §4 | Never executed at this corner | - |

---

## 5. What remains untried

1. **The consolidation §4 A/B matrix at either location.** No capture in the corpus
   was re-shot with `buildingPipe=BUILDING_PS2` and with `stencilShadows=0` at the
   airport or the alley. This is the single test that separates hypothesis (a)
   building-PBR zero-output from (b) opaque stencil volume - the two survivors.
2. **Force-IBL-white test (hypothesis e).** Bind a known-white cubemap or toggle
   `bldEnvReflect` and re-shoot. Never tried anywhere.
3. **`[BldBlack]` probe in the PS2 callback.** The receipt exists in the GTAIV path
   only; `newbatch-8` D1 and `newbatch-10` #1 both ask for it at
   `buildingPipe.cpp:1585` / `:3611`. The airport S7/S8 frames ran the PS2/Xbox
   building path, so the receipt is missing exactly there.
4. **Depth/viewport dump at the first world draw** (hypothesis d) at the alley -
   only B7 showed that signature; never checked here.
5. **`SP_ShadowVolume` actually applied** via `stateTxnBegin` (`statecontract.cpp:250-289`)
   - it has zero callers to this day.
6. **Interior contact-shadow logging** - whether `CShadows::RenderStaticShadows` /
   `RenderStoredShadows` run in interiors and whether the decal projection is fed
   (`shot-batch-S7.md:37`, `shot-batch-S8.md:49`). Never instrumented.
7. **SSAO interior depth verification** (`shot-batch-S7.md:38`) - never done.
8. **Re-capture the airport ceiling fixture** after `fix-17..22` to see whether the
   black rectangle is gone, and read `[CoronaShield] / [CoronaBlend] / [CoronaZ]`.
9. **SMAA on + anisotropic filtering on the airport ceiling texture**
   (`shot-batch-S7.md:39`) - never A/B'd.
10. **Per-material stage-0 re-validation for the ped** (`scour-1.md:24`,
    `poolbatch-P1.md:51`) - the resync runs once per atomic, not per material bind.
11. **Extend the ambient floor to the final composite (tcAmb term)** rather than `c4`
    (`poolbatch-P1.md:54`).
12. **Camera-outdoors timecycle fallback** during the airport cutscene (exp-12
    minimal fix) - proposed, never implemented.

---

## 6. Ranked next tests

| Rank | Test | Where | Why it wins |
|---|---|---|---|
| 1 | **§4 A/B discriminator**: identical camera, baseline vs `buildingPipe=BUILDING_PS2` vs `stencilShadows=0`; read `[BldBlack]` + `[ShadowState] bld_shadow_in/out` | Airport arrivals camera **and** the Jefferson alley corner | Decides (a) vs (b) for the dominant M1 class in one run; every other fix is a guess until this is read |
| 2 | **Extend `[BldBlack]` to the PS2 callback** (`buildingPipe.cpp:1585` after `bldUploadAmbient`, `:3611`) and re-capture both locations | Airport (PS2/Xbox path) + alley | The receipt is silent exactly where the airport frames run; without it the mass cannot be attributed in that pipe |
| 3 | **Force IBL white / toggle `bldEnvReflect`** at the same two corners | Airport + alley | Tests hypothesis (e) - a zero IBL multiply downstream of the ambient floor would explain why every ambient fix is masked; never tried |
| 4 | Interior shadow instrumentation + `pedShadows=1` re-shoot | Airport S7/S8 cameras | Settles the missing contact shadows (both lanes flagged it, nobody logged the CShadows passes) |
| 5 | Re-capture the ceiling fixture, read corona receipts | Airport | Confirms whether `fix-17..22` actually removed the catalogued black rectangle |
| 6 | Apply `SP_ShadowVolume` via `stateTxnBegin` | Alley | Only if test 1 shows the mass survives `stencilShadows=0` while the volume state is implicated |

---

## 7. Summary

- **Location:** Los Santos airport arrivals-hall interior (newest two captures; real map interior `AIRPORT_FRONT/BAG_BELT2`, interior 14) and Jefferson residential alley at night (`i3mDJw8uX1`).
- **Prior attempts:** **33** (19 airport-scene, 14 alley-scene) across docs, reports, memory-bank and `.serena/memories`.
- **Top 3 untried tests:** (1) the black-mass §4 A/B discriminator (`BUILDING_PS2` vs `stencilShadows=0`) at both corners; (2) extend the `[BldBlack]` receipt to the PS2 callback and re-capture; (3) force the IBL white / toggle `bldEnvReflect`.
- **Crash note:** no crash is tied to either location; `0x7F9A3C` was a location-independent device-reset NULL read, fixed and retest-confirmed.
