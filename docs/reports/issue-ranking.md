# Issue ranking - every open visual class, one table, one order

Lane: doc-writer (read-only apart from this file). Project: `C:\Dev\shaisse_hub\skygfx_plus`. Date: 2026-12-23.

Sources read (67 docs): `docs/artifacts/intro-*.md` (10), `shot-batch-S1..S10.md`,
`shots-30min-B1..B10.md`, `poolbatch-P1..P10.md`, `newbatch-1..10.md`,
`crashbatch-1..5.md`, `scour-1.md`, and `docs/reports/{shad-A1-captures,
black-mass-consolidation, tenpenny-cutscene-audit, interior-shadows, cop-vs-taxi,
shadow-contract-review, pedwhite-master, corona-master, shadows-master,
quality-tiers}.md`. No source file was touched.

Tags as in the source docs: **[M]** measured pixels, **[V]** verified receipt/log/INI,
**[INF]** inference, **[U]** unverified.

Corpus span: captures from 2026-12-20 19:24 to 2026-12-21 17:53 (wall clock in the
frame overlay). The **last-30-min batch** is `shots-30min-B1..B10` (2026-12-21
00:45:48-00:46:31, build `B 12-21 00:37`).

---

## 0. Method

**Classes.** Every defect row in every source was mapped onto one class. The 12
suggested names are kept where they fit; `OTHER` was split into named classes
(`SKY-STATE`, `STRAY-FRAG`, `FOLIAGE`, `HUD-RADAR`, `WATER`, `AA-BANDING`) instead
of one bucket, because those six have different owners and different fixes. Result:
**17 classes**.

**Severity normalisation to one 1-5 scale (5 = worst).** The sources use three
conventions:

| Source convention | Docs | Rule used here |
|---|---|---|
| 1-10 (10 = worst) | `shots-30min-B*`, `poolbatch-*`, `newbatch-*`, `intro-geometry` | sev / 2 |
| 1-5 inverted (1 = worst, 5 = correct) | `shots-30min-B10` only | 6 - sev |
| 1-5 (5 = worst) | `shot-batch-S*`, `intro-*` others, `crashbatch-*`, `scour-*` | as-is |

Non-numeric scales (`intro-water` SEVERE/MAJOR/MINOR, `intro-shadows` CRITICAL/HIGH)
are mapped SEVERE/CRITICAL -> 4-5 and flagged in the table as "non-numeric".

**Counting.** "Captures" = distinct screenshot files evidenced for the class in the
artifact defect tables, deduped where one file is dissected by several lanes
(`i3mDJw8uX1` in P1 + crashbatch-5 + scour-1, `DSMC8ScNW3` in the intro batch + S8 +
crashbatch-2 + crashbatch-4, `TFBi0pHUMw` in S1 + shad-A1 + pedwhite-master).
Multi-image reports use their own affected-image count (intro batch 33,
`shad-A1` 20, `pedwhite-master` 57). Counts marked ~ are approximate because some
lanes name files and some give only batch totals.
"Reports" = of the 10 consolidated `docs/reports/*` docs, how many carry the class.

---

## 1. Class table

Ordered by the ranking rule in §2. Status is the corpus verdict read from the
statuses the artifacts assign (FIXED-EXPECTED / STILL-OPEN / NEW).

| # | Class | Captures | Reports | Max sev (raw) | Latest capture | Best code-chain anchor |
|---|-------|----------|---------|---------------|----------------|------------------------|
| 1 | **BLACK-MASS** - giant flat `(2,2,2)` world mass/wedge over sky/buildings/road (M1 family; consolidation verdict: (a) building material zero-output best fit, (b) opaque stencil volume un-excluded) | ~60 | 4 | 5 (10/10, B1 D1, B6 D1, intro-geometry #1) | 2026-12-21 17:53 (weak interior); strong mass 02:31 | `src/render/buildingPipe.cpp:2847` `bldLegacyReceipt` (`[BldBlack]`; PBR `:3028-3055`); alt `src/render/statecontract.cpp:250-289` `SP_ShadowVolume` |
| 2 | **SHADOW-VOLUME** - stencil-volume geometry drawn opaque; `[SV-*]` state; `SP_ShadowVolume` never applied | ~40 (candidate; **0 proven**) | 5 | 5 (CRITICAL intro-shadows #1; B10 D1 sev 1 inverted) | 2026-12-21 17:53 (`[SV-*]` receipts, crashbatch-1) | `src/render/shadowContract.cpp:997` `StencilPass_hook` -> `src/render/statecontract.cpp:250-289`; exe `0x7113B0-0x7116D8` |
| 3 | **SHADOW-DECAL** - vehicle shadow skirt drawn opaque, hard `(2,2,2)` slabs, missing ground shadows; contract/decal profile (M2, proven (c)) | ~30 | 4 | 5 (B10 D2 sev 1 inverted; B6 D2 8/10) | 2026-12-21 15:09 (crashbatch-2 D4, no log); log-backed 03:53 | `src/render/statecontract.cpp:213-237` `SP_ShadowDecal`; `shadowContract.cpp:491-492`; skipped site A `0x53E0C3` -> `0x708300` |
| 4 | **NIGHT-CRUSH** - whole frame near-black at night/dawn, ambient collapse, day/night inconsistency (M3) | ~25 | 1 | 5 (CRITICAL intro-lighting #2; NB1 D1 sev 5) | 2026-12-21 14:42 (crashbatch-3 D1/D3) | `src/render/pipelinecommon.cpp:175` `kNightAmbientFloor`, `:224` clamp, `:264-274` `RaiseAmbientToVanillaAtNight` night gate, `:399` ZeroGuard |
| 5 | **PED-WHITE** - ped untextured grey/white mannequin; stage-0 (AMB-PED) | ~22 (+14 in `pedwhite-master`'s own scan, overlapping) | 2 | 5 (S4 #1 sev 5) | 2026-12-21 02:31 (P2-P5) | `src/entities/chars.cpp:924` `chars_PedStage0Resync`; per-material bind `:1527-1534` (invariant gap U9) |
| 6 | **SKY-STATE** - sky drawn black / sky-covering plane / clip lines / stale sub-rect | ~8 | 2 | 5 (B7 #1 sev 10) | 2026-12-21 14:42 (crashbatch-3 D2) | `src/render/envmap.cpp:768` `CClouds__RenderSkyPolys`, `SkyDrawStateSave/Restore` `:1272/:1392`; DS bind `src/render/depthPrepass.cpp:230-332` |
| 7 | **VEH-PAINT** - vehicle body/glass black, flat plasticky paint, no env lobe, opaque glass (MT-C/MT-F) | ~30 | 2 | 4 (B5 D4 8/10; P9 D1 4/5) | 2026-12-21 02:31 (P5/P9/P10) | `src/render/vehiclePipe.cpp:1635` `vehiclePipe_setupMaterial`; prelight floor `:1746-1748`; legacy ambient `:2283`; glass `src/extras/veh_shaders.cpp:256` |
| 8 | **CORONA-HALO** - light sprites: opaque squares/cones, oversized undefined glow, missing/detached halo, black quad+glow | ~30 | 2 | 4 (crashbatch-5 D1 sev 4/5) | 2026-12-21 17:53 (light card); sprite squares 02:31 | `src/render/coronaShield.cpp:1048-1219` (point-light window); colour wrapper `src/core/main.cpp:1684-1788` |
| 9 | **WATER** - mottled blotches, no sky/sun reflection, no foam, hard horizon, no shallows | ~14 | 0 | 4 (SEVERE, non-numeric) | 2026-12-21 00:46 (B6 D6, B9 D3) | `shaders/ps/Water_Parallax.hlsl:1387-1402`; `src/render/waterPipe.cpp:1723-1727` |
| 10 | **TEXDB-MISS** - flat/untextured world material, texdb lookup miss, missing stage-0 bind (MT-I/MT-H) | ~13 | 0 | 4 (B8 D1 8/10) | 2026-12-21 17:53 (crashbatch-1 #6) | `src/render/buildingPipe.cpp:286-320` (`bldSetTexture` doctrine), `:481`; `src/extras/texdb.cpp:120-152` |
| 11 | **STRAY-FRAG** - detached polygon fragments, shard families, floating props/arm (geometry class B/C) | ~11 | 0 | 4 (B3 #2 8/10) | 2026-12-21 00:46 (B8 D3) | `src/render/vehiclePipe.cpp:1469` dual-pass gate, `:1261-1271` vertex-alpha |
| 12 | **STATE-DRIFT** - device vs RW-cache vs driver desync (ZWRITE/ZFUNC/blend/alpha ref); `[FlushDraw3L]`, `[ShadowState]`, `[BUILDING] ZWRITE desynced` | ~9 | 2 | 4 (NB2 D3 sev 4) | 2026-12-21 17:53 (crashbatch-1) | `src/render/pipelinecommon.cpp:1418` `pipeDeviceStateSet`; one flush at `src/render/statecontract.cpp:457` |
| 13 | **HUD-RADAR** - radar content corrupt/blank, HUD absent, radar stretched (vanilla aspect) | ~12 | 1 | 3 (S9 D6 sev 3) | 2026-12-21 17:53 (crashbatch-1 #8) | `ColourFilter_switch` (`src/render/postfx.cpp`, hook `0x704D1E`); `texalpha` TAC classification |
| 14 | **FOLIAGE** - tree/palm canopy black or flat yellow, alpha erosion | ~8 | 0 | 2.5 (B6 D4 5/10) | 2026-12-21 00:46 (B10 D4) | `src/render/buildingPipe.cpp:44-46` `GetTreeAlphaPS`; alpha ref `src/render/pipelinecommon.cpp:1826-1831` |
| 15 | **BLOCK-GRID** - full-screen translucent grey block mosaic (postfx low-res buffer) | 2 | 2 | 5 (5/5, S9 D1, S10 D1) | 2026-12-20 21:17:50 | `src/render/postfx.cpp:1338-1450` (`Radiosity_VCS` low-res), `UpdateFrontBuffer` `:1246-1320` |
| 16 | **PERF** - frame rate below the 23.8 fps reference family | ~5 | 0 | 3 (P9 D2 sev 3) | 2026-12-21 02:31 (16-27 fps) | `docs/MASTER-TODO.md:32` (root cause not found); `src/core/debugmenu_ui.cpp:5544-5558` |
| 17 | **AA-BANDING** - moiré on thin geometry, SMAA temporal pass skipped, sky gradient banding | ~5 | 0 | 2 (S7 D5 sev 2) | 2026-12-21 17:53 (crashbatch-1 #7) | `src/skygfx.h:309` `smaaEnable`; colour filter `src/render/postfx.cpp:5272` |

Notes on the table:

- Rows 1 and 2 are the same visual family (M1) seen as symptom vs mechanism. They
  are counted separately because their next actions differ, but they must not be
  added together as independent bugs.
- Rows 3 and 2 overlap in the captures where a shadow slab cannot be told from a
  building mass in a still (`black-mass-consolidation` §1.5: `(2,2,2)` is shared).
- `PED-WHITE` is **not** reproduced in three interiors (crashbatch-1 #4,
  crashbatch-2, crashbatch-4 D4): it is conditional, not global, and those frames
  are the control.
- `BLOCK-GRID` is sev 5 but sits at #15 because it is absent from the last-30-min
  batch (§2).

---

## 2. Ranking rule and top 10

Rule, applied literally: **recency in the last-30-min batch > max severity >
frequency**. Every class seen in `shots-30min-B1..B10` ranks above every class not
seen there; within a tier, higher §1 severity wins; ties break on capture count.

Top 10:

| # | Class | Evidence count | Anchor | ONE next action (fix or falsify) |
|---|-------|----------------|--------|----------------------------------|
| 1 | BLACK-MASS | ~60 captures, 4 reports; 9 of them in the 30-min batch | `buildingPipe.cpp:2847` `[BldBlack]`; `statecontract.cpp:250-289` | One run at one deterministic daylight corner (B10 Las Colinas junction): baseline, then `buildingPipe=BUILDING_PS2`, then `stencilShadows=0`, reading `[BldBlack]` and `[ShadowState] bld_shadow_in/out`. This is the consolidation §4 matrix and it decides (a) vs (b) in a single run. |
| 2 | SHADOW-VOLUME | ~40 candidate captures, 5 reports; 3 in the 30-min batch; `[SV-IN] cfg=1 active=0 entered=0` [V] | `shadowContract.cpp:997` -> `statecontract.cpp:250-289` | Make the stencil span actually enter so `SP_ShadowVolume` is applied (crashbatch-1 proves it is refused today), then re-shoot the same corner with the volume on/off. |
| 3 | SHADOW-DECAL | ~30 captures, 4 reports; 5 in the 30-min batch | `statecontract.cpp:213-237`; site A `0x53E0C3` -> `0x708300` | Hook the callee `0x708300` at entry (call-site independent) instead of skipping the mismatched `0x53E0C3`, then A/B the car-skirt corner. |
| 4 | NIGHT-CRUSH | ~25 captures, 1 report; 2 in the 30-min batch; PBR ambient 0.202 vs game `pAmbient` 0.306 at dawn [V] | `pipelinecommon.cpp:264-274` | Drop the `SkyLuminance() >= kNightSkyEnd` early-out and max against `GameAmbientThisFrame()`. Raise-only, so no frame can darken. |
| 5 | PED-WHITE | ~22 captures + 14 in `pedwhite-master`; 2 in the 30-min batch; 9 patches applied yet peds still white [V] | `chars.cpp:924`; `:1527-1534` (U9) | Re-run `chars_PedStage0Resync(atomic)` after the per-material bind loop (or latch `m->texture` at the bind), after one A/B with `pedTexResync=0` to prove the lever is live. |
| 6 | SKY-STATE | ~8 captures, 2 reports; 1 in the 30-min batch (B7, sev 10) | `envmap.cpp:1272/:1392`; `depthPrepass.cpp:230-332` | On the B7 camera, dump `GetDepthStencilSurface()` + `D3DVIEWPORT9` at the first world draw. A foreign DS confirms the leak; then bisect the bind (`depthPrepass`, `postfx_temporal`, `envmap`). |
| 7 | VEH-PAINT | ~30 captures, 2 reports; 8 in the 30-min batch | `vehiclePipe.cpp:1635`, `:1746-1748`, `:2283` | Clamp `vehPrelightFallback` to `>= 0.15` in the IV branch (`:1747`) - the deployed INI sets it to 0, which disables the only shade-side lift - and re-shoot the same car. |
| 8 | CORONA-HALO | ~30 captures, 2 reports; 1 in the 30-min batch; 56 flat quads in one frame [M] | `coronaShield.cpp:1048-1219`; `main.cpp:1684-1788` | Log the bound `s0` raster pointer/size at the corona flush; if it is null or 1x1, bind a soft radial alpha texture. Blend-side repairs are already proven not to be the lever (crashbatch-5). |
| 9 | WATER | ~14 captures, 0 reports; 1 in the 30-min batch | `Water_Parallax.hlsl:1387-1402`; `waterPipe.cpp:1723-1727` | In one shoreline frame, log the depth-copy validity (`clipPlanes.z`) and the reflection mix; if the depth copy is invalid, fix the upload before touching colours or tile scale. |
| 10 | TEXDB-MISS | ~13 captures, 0 reports; 1 in the 30-min batch | `buildingPipe.cpp:481`; `texdb.cpp:120-152` | Log texdef name + raster + live sampler tuple once per distinct material at `bldSetTexture`, and bind a neutral textured fallback on a texdb miss. |

The **fastest-fix set** inside this top 10 is rows 2, 3, 5 and 8: each has a landed
fix that is demonstrably not taking (span never entered, site A skipped, stage-0
invariant unreachable, blend repaired but texture flat), so finishing the landed
work is cheaper than starting new work. Rows 1 and 6 are the expensive decisions
(one discriminator run each); rows 4, 7 and 10 have concrete one-line changes.

---

## 3. Caveats

- Severity is the class's **max** over the corpus, so a single worst capture sets
  it. If severity were taken only from the 30-min batch, NIGHT-CRUSH and PED-WHITE
  would drop below VEH-PAINT and STRAY-FRAG; the top 3 do not change.
- Recency-first is applied literally, so `BLOCK-GRID` (5/5, but last seen
  2026-12-20 21:17) ranks #15. If the recency tier were ignored it would rank in
  the top 6. It is a 2-capture class with a ready bisect (`grainEnable` ->
  `radiosityEnable` -> `ssaoEnable` -> `smaaEnable`), so it is the best
  out-of-batch candidate.
- Capture counts are approximate where lanes give batch totals instead of file
  lists; the relative order inside a severity tier is the part that matters.
- Several classes co-occur in one frame (one capture can be black-mass +
  shadow-decal + vehicle-black). Counts are per class, not exclusive.
- The statuses are those the sources assign; nothing here was re-tested in-game.

objective | Aggregate every open visual issue from 57 artifacts and 10 reports into one ranked class table and a top-10 action list | findings: 17 classes; top 3 = BLACK-MASS, SHADOW-VOLUME, SHADOW-DECAL; fastest-fix set = SHADOW-VOLUME, SHADOW-DECAL, PED-WHITE, CORONA-HALO; M1 (mass vs volume) is one discriminator run away from decision | file:line evidence: `buildingPipe.cpp:2847`, `:3028-3055`; `statecontract.cpp:213-237`, `:250-289`; `shadowContract.cpp:997`, site A `0x53E0C3` -> `0x708300`; `chars.cpp:924`, `:1527-1534`; `pipelinecommon.cpp:264-274`, `:1418`; `vehiclePipe.cpp:1746-1748` | status: docs written, no code changed

Fix type: docs | Duration: 05:21-05:26 | Files: docs/reports/issue-ranking.md

---

## 4. Fold-in: the five newest captures (2026-12-23)

Appended 2026-12-23 07:35 UTC. Source: the orchestrator read the five files below on
2026-12-23; no artifact doc was added, so these rows carry no `[V]` receipts, only
visual `[M]` readings plus the FPS text in the frame overlay. The corpus span now
ends **2026-12-23 05:15:11** (was 2026-12-21 17:53). The tables in §1 and §2 are left
as written; the deltas are here.

### 4.1 New rows, one primary class per capture

Sorted by capture time. Sev is on the same 1-5 scale (5 = worst). `-` = FPS not
supplied in the reading, so no PERF judgement.

| Capture | Time (wall) | FPS | Class | Sev | One-line descriptor |
|---|---|---|---|---|---|
| `085ndh4Vj8.png` | 2026-12-23 03:13:53 | - | VEH-PAINT | 3 | Cruiser tan paint + light-blue accents + blocky golden patches, while the LSPD decal is correct |
| `M56SsFacRh.png` | 2026-12-23 05:09:53 | - | BLACK-MASS | 4 | Black hard-edged slab at frame left in a warm sunrise police-car + taxi scene |
| `M56SsFacRh.png` | 2026-12-23 05:09:53 | - | VEH-PAINT | 4 | Taxi body flat orange, no env lobe |
| `M56SsFacRh.png` | 2026-12-23 05:09:53 | - | CORONA-HALO | 3 | Red glow, undefined edge |
| `J9gQGTMFTK.png` | 2026-12-23 05:10:47 | 37 | CORONA-HALO | 4 | A row of glow squares paints across CJ's torso by the Liquor Mart sign (two peds in frame) |
| `J9gQGTMFTK.png` | 2026-12-23 05:10:47 | 37 | BLACK-MASS | 3 | Black wedge at frame left |
| `F6b0wktRxK.jpg` | 2026-12-23 05:14:10 | **3** | BLACK-MASS | 4 | Skate-park bowl: bike + rider are a black silhouette mass while sand, wall and fence are normal |
| `F6b0wktRxK.jpg` | 2026-12-23 05:14:10 | **3** | PERF | 5 | **3 FPS** - worst frame in the corpus, ~8x below the 23.8 fps reference family |
| `5RmHEJUrmz.jpg` | 2026-12-23 05:15:11 | 26 | BLACK-MASS | 5 | ~60% flat black mass over an otherwise normal Grove Street scene (house, CJ, BMX textured) |
| `5RmHEJUrmz.jpg` | 2026-12-23 05:15:11 | 26 | VEH-PAINT | 2 | Cyan wheel rim |

### 4.2 Count deltas

"Captures" is the §1 column (one capture can carry several classes). Counts are ~
for the same reason as §0. The per-class maximum severity is the class's max over
the corpus, so a single capture can raise it.

| Class | Before | New | After | Max sev | Latest capture | Note |
|---|---|---|---|---|---|---|
| BLACK-MASS | ~60 | +4 | ~64 | 5 (unchanged) | **2026-12-23 05:15:11** (was 2026-12-21 17:53 weak interior) | 4 of the 5 new captures; now confirmed outdoors in daylight, not only interiors |
| VEH-PAINT | ~30 | +3 | ~33 | 4 (unchanged) | **2026-12-23 05:15:11** | Includes `085ndh4Vj8`, the decal-correct control |
| CORONA-HALO | ~30 | +2 | ~32 | 4 (unchanged) | **2026-12-23 05:10:47** | New symptom: squares paint onto a ped, not only the sky |
| PERF | ~5 | +1 | ~6 | **3 -> 5** (`F6b0wktRxK`, 3 FPS) | **2026-12-23 05:14:10** | Explicit 3 FPS frame |
| 13 other classes | - | 0 | unchanged | unchanged | unchanged | No evidence in these five captures |

`PED-WHITE` is not reproduced: the `F6b0wktRxK` rider is a **black** silhouette, not
a white/grey mannequin, so it is a control like the three interiors (§1 note). The
`085ndh4Vj8` golden patches are a `TEXDB-MISS` candidate only `[INF]` - the correct
LSPD decal argues the texture path is live - so they are counted under VEH-PAINT and
not added to TEXDB-MISS.

### 4.3 Top-10 action updates

The ranking rule (§2) is unchanged and the 30-min batch is still the recency tier,
so the order of the top 10 does not change. Per-row updates:

- **#1 BLACK-MASS** - 4 of 5 new captures. `5RmHEJUrmz` shows house, CJ and BMX
  textured *under* the mass, which weakens any "whole-frame texture loss" theory and
  favours a per-object mass. `F6b0wktRxK` localises it to a bike + rider while the
  static world is normal, which favours an object-level path over a global one. The
  §2 action (the one-run discriminator matrix at B10 Las Colinas) still decides
  (a) vs (b); run it first on a daylight outdoor corner, since that is where the mass
  now reproduces.
- **#8 CORONA-HALO** - 2 new frames, same action (log the bound `s0` raster
  pointer/size at the corona flush). `J9gQGTMFTK` adds a case where the quads land on
  a ped's torso, so the bound texture or the quad size is wrong in screen space, not
  just at the light positions.
- **#7 VEH-PAINT** - 3 new frames. `085ndh4Vj8` is the useful control: decal correct
  while body paint is wrong means texdb/sampler bind is fine and the fault is the
  paint/material stage. That strengthens the `vehPrelightFallback` clamp action at
  `vehiclePipe.cpp:1747` rather than a texture-side fix.
- **#16 PERF** (outside the top 10) - the 3 FPS frame raises the class max to 5 but
  the class is still not in the 30-min batch, so the literal rule keeps it out. If
  the recency tier were extended to the newest captures it would enter the top 10.
  Next action: profile the skate-park scene with the `debugmenu_ui.cpp:5544-5558`
  counters, and A/B it against `J9gQGTMFTK` (37 FPS) to bracket what changed; root
  cause is still unfound (`docs/MASTER-TODO.md:32`).

### 4.4 Caveats for this fold

- FPS is supplied for only 3 of the 5 captures; `M56SsFacRh` and `085ndh4Vj8` have no
  FPS reading, so PERF is `[U]` for them.
- No logs or receipts accompany the images: every class here is a visual `[M]`
  reading and every mechanism tag (M1/M2/M3 family) is `[INF]`.
- Severities were assigned in this fold on the §0 scale; they follow the §3 caveat
  that a single worst capture sets the class maximum.

objective | Fold the five newest captures (read 2026-12-23) into the issue ranking as appended sections, without rewriting the existing tables | findings: BLACK-MASS ~60 -> ~64 (4/5 captures, now daylight-outdoor), VEH-PAINT ~30 -> ~33, CORONA-HALO ~30 -> ~32, PERF ~5 -> ~6 with max sev 3 -> 5 (explicit 3 FPS frame `F6b0wktRxK`); top-10 order unchanged; `085ndh4Vj8` is a decal-correct VEH-PAINT control; PED-WHITE not reproduced | file:line evidence: `src/render/vehiclePipe.cpp:1747`; `docs/MASTER-TODO.md:32`; `src/core/debugmenu_ui.cpp:5544-5558`; existing anchors `buildingPipe.cpp:2847`, `coronaShield.cpp:1048-1219` unchanged | status: docs updated, no code changed

Fix type: docs | Duration: 07:34-07:36 | Files: docs/reports/issue-ranking.md
