# Distance fog far-edge swallow + native cloud blend (14:17 aerial evidence)

Date: 2027-01-01 (UTC) · Lane: distance fog + native cloud blend · Status: code complete,
`cl /Zs` + `--check-shaders` green, runtime capture pending next build
Evidence: @448@ / `tod-evidence-map.md` row 16 (in-game 14:17, aerial rural, helicopter):
(1) hard line where the world ends — distance fog NOT deploying at the draw-distance edge;
(2) natural in-game clouds missing — only our smooth layer renders, the clear WHITE cloud
outlines gone. Also in shot: neon-yellow trees (fix B, other lane — untouched) and the blue
mid-frame band (`screen-seam-line.md`, fix in tree — verified composing, not duplicated).

## 1. Root causes (file:line)

### (a) Far-edge fog absent — three cooperating causes

| # | Root cause | Proof |
|---|---|---|
| A1 | **Viewport leak clipped the fog quad.** `DrawHeightFog()` never set the D3D9 viewport before its fullscreen draw, so a leaked half-res viewport (bloom extract/normal buffer `960x540`, `postfx_fx_passes.cpp` `FxPassToRT`) painted fog only inside rows/cols of the leaked rect — everything outside (in the aerial shot: the terrain edge) got **zero** fog → hard line at the world's end. | `docs/reports/screen-seam-line.md` §2-§4 (proven); fix already in tree: `src/render/postfx_atmos.cpp:761-765` (`hfVP` force-full) + `src/render/postfx_fx_passes.cpp:356-362` (`FxFramePass` full VP). **Verified present, not duplicated.** |
| A2 | **Far-field ceiling never swallows the edge.** Hybrid curve segment B + `kFogMax = 0.94` → fog at `distEnd` = 0.92–0.94 (live receipt `fogFracFar=0.940`, log 11:40:56). Vanilla `rwFOGTYPELINEAR` reaches **exactly 100 % at FarClp** (the geometry ends there, so 100 % = seamless); our 94 % left 6 % of scene visible at the edge. | `fog-vanilla-match.md` §1 (vanilla law) + §3 (`kFogMax 0.94`); `postfx_atmos.cpp` `kFogMax` / `HeightFog.hlsl:172`. |
| A3 | **Fog colour ≠ sky-horizon colour.** Ours = skyBot +35 % skyTop, desat 25 %, ×0.85, plus rain/sand/smog grading → measured **−13 % luma vs vanilla's horizon** (`fog-vanilla-match.md` §7.1, deferred). Vanilla fog = **pure skyBot** (`gta-reversed TimeCycle.h:165-167` `GetFogRed()=GetSkyBottomRed()`), and `RenderSkyPolys` paints the sky's horizon band from the same FOGCOLOR=skyBot — so any fog-coverage step at the world edge renders as a colour line. | `fog-vanilla-match.md` §7.1 (0.36 vs 0.41 luma; raw skyBot luma = 0.414 = vanilla's final 0.41 → Δ≈0 when unmodified); old recipe `postfx_atmos.cpp` colour block (pre-edit :606-645). |

A1 alone explains "not deploying **at all**" (near-field fog is 1–12 %, invisible; the far
edge is the only place thick fog shows — and it sat outside the leaked viewport). A2/A3
explain why even a correctly covered edge would still read as a line.

### (b) Native clouds missing — fog wash + alpha-cut drift (no draw is suppressed)

| # | Root cause | Proof |
|---|---|---|
| B1 (primary) | **Our HeightFog post pass fogs the composited scene, including clouds.** Sky/cloud pixels all take `t = distEnd` → `tau0 ≈ 2.99`, `horizon ≈ 1` at the horizon → **92–94 % fog over every horizon-hugging pixel** (receipt `fogFracFar=0.940`). The native `cloudmasked` deck (28 Im3D quads **"around the horizon"** + 30 billboards, `CClouds::RenderBottomFromHeight`) is dissolved to ~6 % contrast = "missing completely". Vanilla **never fogs clouds** — clouds/sky draw outside the fog window with `FOGENABLE=0` (`fog-vanilla-match.md` §1). Our smooth `cloud1` cards (CloudsPS-shaped) survive because they are large/elevated: the `exp(-z·8)` elevation fade drops their fog to 10–40 % → "our smooth clouds work perfectly". | Shader math `HeightFog.hlsl:161-172` (pre-fix) + live receipt; deck geometry `blue-block-artifact.md` §3 (`0x7154B0`, 28 quads at horizon, `cmp edx,0x1c`); vanilla fog-off contract `fog-vanilla-match.md` §1 last row. |
| B2 (crispness) | **Alpha-cut state drift on the deck.** Verified authored state = `atest=1 afunc=5(GREATER) aref=100` (`angel-night-cloud-band-verify.md` §3, `blockgrid-receipts.md`); live log now shows `afunc=8(ALWAYS) aref=0` at the same flush (`[SfFlushAddSample] caller=00715EFB … tex=cloudmasked atest=1 afunc=8 aref=0`, 11:36:07; `[FlushDraw] … aref=0`, 12:22). The GREATER@100 cut **is** the clear white outline; without it edges go soft. The layer still flushes every frame (`[SfFlushAddSum] cls=cloudalpha forced=0 already=119..218 fail=0`, `diffA=[5..255]`, `src=5 dst=6`) — this is inherited-state drift (the CClouds hygiene's ALWAYS/ref0 force replaying through its capture), **not** a suppressed draw. | log receipts above; `main_scene.cpp:1375-1377` (the ALWAYS/ref0 force), capture/restore `:1439/:1506`. |
| B3 — not implicated | **No hook removes geometry and there is no overdraw/z-fight.** `disableClouds=0` (INI absent → default 0, `main_config.cpp:1849`), `cloudsEnable=1`, CloudsPS *modulates* the vanilla batches and never replaces geometry (`cloud-system.md` §3), draw order = billboards (`0x53DCA2/0x53DFA0`) → world → deck (`0x53E121`, after the world pass — `blue-block-artifact.md` §3) with authored `ZTEST=on/ZWRITE=off` on the deck and `ZTEST=off` on the cards: layered correctly, no z-fight. | `main_hooks.cpp:555-569`; `cloud-system.md` §3. |

## 2. Fixes implemented

| # | File:line | Change |
|---|---|---|
| F1 | `src/render/postfx_atmos.cpp:761-765`, `src/render/postfx_fx_passes.cpp:356-362` | Viewport-leak fix **already in tree** (seam lane) — verified composing with this lane's edits (the family split uses the same `w×h`; no interaction). Not duplicated. |
| F2 | `shaders/ps/HeightFog.hlsl:174-189` (+ header `:39-51`) | **Family split.** `geoFam = planeHit * step(tPlane, dEnd)` — a downward ray whose ground-plane hit lands *inside* the far clip can only be showing world geometry (anything past the clip is sky/cloud), no depth needed. Geometry: `farRamp` = one-sided smoothstep over the last 15 % of `[dStart, dEnd]` (C0/C1 at its start edge → mid-field hybrid calibration untouched) lerps fog **to 1.0** → the draw-distance edge is swallowed (vanilla law at FarClp). Sky/cloud: `fog = min(fog, skyCap)` → native clouds keep ≥60 % contrast over the horizon haze. Pure ALU (step/lerp/saturate), SM3.0-safe, no fetches. |
| F3 | `src/render/postfx_atmos.cpp:506-512, 536, 707-717` | `kSkyFogCap = 0.40` → `fp.skyCap` → uploaded as **`c3.w`** (was dead 0; shader reads it with a `>0.01` fallback to 0.94 so a stale constant degrades to the old ceiling). |
| F4 | `src/render/postfx_atmos.cpp:591-624` | **Fog colour = pure timecycle skyBot** (config RGB override kept). Removes the skyTop mix / desat / ×0.85 / rain-sand-foggy-smog grading — the −13 % luma delta vs vanilla that made every coverage step a visible line (§1 A3). Vanilla law `TimeCycle.h:165-167`; weather character still arrives through the timecycle row's own skyBot. |
| F5 | `src/render/postfx_atmos.cpp:397-402` | Receipt appends `skyCap=%.2f` (legacy field order preserved, appended per the grep contract). |
| F6 | `src/core/main_scene.cpp:1146-1190` | **Authored alpha-cut pin** in `CClouds__RenderBottomFromHeight_hygiene`: save → `setAlphaTestTwoLayer(rwALPHATESTFUNCTIONGREATER, 100)` (3 layers: rw cache + driver cache + raw device) around the body → restore the caller's exact rw pair and the device's own captured pair. Gated `!(config && config->legacyFaithful)` (same convention as `sceneStage0RestoreCanonical`); SEH around the body so a fault still restores. Re-creates the verified `afunc=5 aref=100` cut → crisp white outlines. |

Interaction with the in-tree blue-band fix: none — F2/F3/F5 change *how much* fog each
pixel gets, F1 changes *where* the quad can draw; the `hfVP` force runs immediately before
the draw that F2's shader executes.

## 3. Night golden reference + legacyFaithful impact

**legacyFaithful: byte-identical.** All fog edits sit after the `postfx_lf()` early return
(`postfx_atmos.cpp:411` gate, untouched); the alpha-cut pin early-outs on
`config->legacyFaithful`. No menu/INI/config files touched; no INI keys added.

**23–05 night: NOT byte-identical — bounded, quantified, vanilla-direction.** Deltas (from
live night values `skyTop=(0,20,20) skyBot=(0,31,32)` @04:08, log 12:22):

| Change | Night effect | Magnitude |
|---|---|---|
| F4 fog colour (old ≈ 0.85×(skyBot+0.35(skyTop−skyBot)) ≈ (0,23,24) → pure skyBot (0,31,32)) | far-field/horizon fog band brightens toward vanilla | **+8 levels G/B at full fog** (~+3 % luma); 200 m (fog≈24 %) → +2 levels; night mid/near field effectively unchanged |
| F3 sky cap 0.94 → 0.40 on sky-family rays | night horizon band = 0.4×fog+0.6×sky ≈ (0,27,28) vs old (0,23,24) | **+4 levels** in the horizon band |
| F3 (same) on clouds | night native cloud band near the horizon is **no longer dissolved** (was 94 % fogged) | night clouds *more* visible — this **restores** the `angel-night-cloud-band-verify.md` contract's intent (its receipts `cls=cloudalpha forced=0 fail=0` stay green, unchanged); the 23–05 *receipt* anchor is untouched, the *pixels* reveal the band the contract says should be there |
| F2 far ramp | only pixels with `t ≥ 0.85·span` (far band) | ≤ +6 % fog → **≤ +5 levels** at night's far edge |

Everything else in the 23–05 anchor (colourcycle ease endpoints, eye-adapt dark-latch,
tonemap/exposure, grade) is untouched — no edits to `postfx_colorcycle.cpp`,
`postfx_colourfilter_modern.cpp`, `Tonemap*`. Daylight delta is larger and intentional:
mid-field haze becomes pure skyBot (vanilla-bright/blue instead of the −13 % muted tone) —
this is the fog-vanilla-match §7.1 deferred item, now executed because the seam evidence
requires it.

## 4. Receipts to expect

* `[PostFX] DrawHeightFog: density=… maxFog=0.94 dist=… fogFracFar=0.940 … colour=timecycle (skyBot/255 …) … fVan=… fKosch=… skyCap=0.40` — change-only, 96-line cap, legacy field order preserved (`skyCap` appended). `fogFracFar` keeps its *curve* meaning (segment-B value at distEnd, pre-ramp); the shader ramp then forces 1.0 for the geometry family.
* Colour on that line becomes the **raw skyBot** triple (e.g. day clear ≈ `(0.14,0.46,0.78)`) instead of the muted `(…×0.85)` values.
* `[HeightFog] depth src=none (analytic …)` unchanged; `[Atmos]` unchanged.
* Clouds: no new lines by design; preserved: `[Clouds] master=1 style=1 blend=…`,
  `HOOK: CClouds::RenderBottomFromHeight hygiene -> 0x53E121`,
  `[SfFlushAddSum] cls=cloud forced=… lastCaller=0071422A`,
  `[SfFlushAddSum] cls=cloudalpha forced=0 already=… fail=0 lastCaller=00715EFB`,
  `[CloudShield] ZFUNC guard …`. New, fault-only: `[CloudShield] RenderBottomFromHeight FAULT code=… inside 0x7154B0 - alpha cut restored`.
* `[WfStage]` may arm `heightfog` more often on aerial frames (far edge now reaches 1.0 → `p99>0.98`); diagnostic receipt only, no rendering effect (`postfx_wfreceipt.cpp:185`).
* Visual: no line at the world's edge; native white-outlined deck visible *and* our smooth layer visible, layered (deck depth-tested after world, cards additive before world — order unchanged).

## 5. Validation

| Check | Command | Result |
|---|---|---|
| Syntax, edited `.cpp` | `cl /nologo /Zs /std:c++17 …` (VS2022 x86, vcxproj include set, `%TEMP%\opencode\zs_fogcloud.bat`) | **ATMOS_EXIT=0**, **SCENE_EXIT=0** (only pre-existing C4005 + C4805 in DrawGodRays) |
| Shaders | `python tools/fast_build.py --check-shaders` | **113 passed, 0 failed** — `PASS: HeightFog.hlsl` |
| Full build / deploy / taskkill / INI write | not run (lane rules) | — |
| `E:\games` | untouched (INI/log read-only) | — |

No forbidden file edited: `postfx_colourfilter_modern.cpp`, `postfx_luminance.cpp`,
`Tonemap*`, `postfx_colorcycle.cpp`, `envmap.cpp`, `vehicle_glass.cpp`, `vehiclePipe.cpp`,
`VehiclePBR_Modern.hlsl`, `Glass_Vehicle.hlsl`, water files, `shaders/include/SpecCommon*`
— untouched (`git status` guard). Neon-yellow trees (fix B) noted only.

## 6. Risks / knobs / open items

* **`kSkyFogCap` = 0.40** (`postfx_atmos.cpp:506`, rides `c3.w`): raise toward 0.55 if a faint edge step shows where the tonemap response makes skyBot ≠ sky-horizon pixels; lower toward 0.25 if native clouds still read washed. Day Δ is ~0 (§1 A3 proof), so 0.40 should be seam-free at noon.
* **`0.15` far-ramp width** (`HeightFog.hlsl:183`): shrinks the swallow band (0.10) or widens it (0.20) if the far field reads as a band instead of a gradient; C0/C1 holds at the start edge either way.
* **Fog-colour revert risk**: if the user rejects vanilla-bright day haze, restoring the old recipe re-opens a ≈8 %-luma step at the geo/sky boundary under the 0.40 cap — colour and cap must be tuned together.
* **No-depth approximations** (documented): elevated terrain above the camera classifies as sky → far fog ≤ 0.40 near the edge; a low cloud whose plane hit lands inside the clip takes the geometry family (partially fogged). Both are rare view geometries; a full depth source would resolve them (out of lane — prepass mosaic history, `heightfog-mosaic-fix.md`).
* **Still open (seam lane)**: `FxPassToRT` restore-path hardening (`screen-seam-line.md` §Not changed) — the two fullscreen defenses neutralise the visible symptom.

---
Fix type: distance fog + native cloud blend | Duration: ~80 min | Files: shaders/ps/HeightFog.hlsl, src/render/postfx_atmos.cpp, src/core/main_scene.cpp, docs/reports/fog-cloud-blend.md (this report)
