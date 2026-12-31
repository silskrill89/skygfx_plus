# Intro cutscene "crazy flashing lights" — root-cause + permanent-fix plan

Scope: cutscene lighting / FFP / pAmbient / pDirect / timecycle / cutscene-object lighting.
Read-only analysis of build 2,742,272 B @03:52:36 UTC, run pid 23660 (03:59:11 start, intro
03:59:34–04:00:20, log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log`).

---

## 1. Verdict (lead)

The intro flash is NOT postfx and NOT a tint. It is **per-object direct-light state
churn**: the game rewrites the *global* `pDirect` colour/flags/heading and `pAmbient`
colour **per entity draw** (`SetLightColoursForPedsCarsAndObjects`, fMult 0.35–1.0 →
2.8x brightness spread; `DeActivateDirectional` → light OFF between entities), and the
skygfx span layer saves/restores that churn per atomic instead of owning one state. The
intro makes it pathological because (a) the interior sun bracket gives pDirect a
**vertical** heading while the clock sun gives a **second, drifting** heading — the
heading alternates between draws, and (b) the cutscene runs 1000s of prop/ped spans per
second, so the dual state strobes across the whole scene. "Crazy flashing lights" is the
correct percept for this class: luminance flips 2x AND the shading direction flips
90–180° per object, per frame. Postfx/tonemap fired 2 clamp events in 46 s — ranked last.

Single-owner fix: one per-frame canonical cutscene light state, enforced at the game's
own per-entity lighting choke point (hook `0x735D90`/`0x735C70`/`0x735D30`), all cutscene
atomics (ped objects, props, vehicles, default pipe) read the same deterministic
colour+flags+heading. Colour pinned at the modal game value (0.5x, NOT the 0.996 raise —
that is the known whiteout). Detailed edit shapes in §4.

---

## 2. Evidence — the four writers and what alternates

### 2.1 Receipt timeline (current log, intro window)

| time (UTC) | receipt | state |
|---|---|---|
| 03:59:34.353–.355 | `[PedDirect] n=1..16` (burst, tick=3238) | col=(0.498,0.498,0.498) flags=1 frameAt=(-0.842,0.378,-0.385) amb=(0.150,...) ctx=cutscene cutscene=1 |
| 03:59:34.353 | `[PedLight] ctx=cutscene-default atomic=191DE348 clump=0` | amb=0.150 area=14 |
| 03:59:34.353 | `[PedFillPerf] spans=1 colW=0 colS=1 flagW=0 flagS=1 dirW=0 dirS=1 frameSwap=0` | |
| 03:59:34.391 | `[PipeLights] n=1 dir0=(0,0,0) col0=(0.498,...)` | PBR upload sees ZERO dir on first sample |
| 03:59:34.424 | `[Tonemap] TC sceneLuma=0.000 amb=(0,0,0) dir=(0,0,0) ... cutscene=1 interior=1` + `cutscene exposure clamp 1.500 -> 1.000` | 1 of only 2 tonemap events |
| 03:59:34.467 | `[InteriorSun] active=1 reason=interior transitions=0` | |
| 03:59:34.477 | `[SunBasis] idx=14 sun0=(0.019992 0.019992 -0.999600) ... override=1` | bracket vertical override |
| 03:59:34.511 | `[SysDump] ... tcSkyTop=(255,255,255) tcSkyBot=(5,5,5) pAmb=(0,0,0) pDir=(0,0,0) pDirAt=(-0.02,-0.02,1.00)` | SysDump samples the ZERO state |
| 03:59:36.012 | `[SysDump] pAmb=(0.15,0.15,0.15) pDir=(0.50,0.50,0.50) pDirAt=(-0.02,-0.02,1.00)` | vs 03:59:42.012 `pAmb=(0,0,0) pDir=(0,0,0)` vs 03:59:43.510 `pDir=(0.52,...) pDirAt=(-0.83,0.38,-0.40)` — SysDump state flips between samples |
| 03:59:34.606–40.388 | `[PedDirect] n=17..128` (250 ms burst gate) | col alternates 0.498/0.996/0.523/...; frameAt alternates vertical vs sun |
| 03:59:44.355 | `[PedFillPerf] spans=38274 colW=0 colS=38274 flagW=14499 flagS=23775 dirW=0 dirS=38274 frameSwap=0` | **38% of spans found pDirect DEACTIVATED at Enter** |
| 03:59:54.354 | `[PedFillPerf] spans=62872 flagW=22207 (35%)` | |
| 04:00:04.363 | `[PedFillPerf] spans=150972 flagW=106687 (71%)` | area 14→0 transition window |
| 04:00:14.363 | `[PedFillPerf] spans=125790 flagW=60309 (48%)` | |
| 03:59:38–56 | `[PedAmbientSum] n=4940..19789 per 2s in=[0.000..0.103] uniqIn=3 out=0.150 flips=0 frozen=0.103` | game per-entity ambient 3-state; our pin flat |
| 04:00:00.373 | `[PedAmbientSum] in=[0.055..0.426] uniqIn=8 out=0.426` | regime change (exterior) |
| 04:00:10.376 / 04:00:12.377 / 04:00:20.381 | `flips=9 / flips=4 / flips=49`, last: `out=[0.233..0.383] uniqOut=6` | ambient derivation itself flips 49x/2s at intro end |
| 03:59:46.139→55.004 | `[VehSun] flag=1 used=live col=` 0.996→0.498→0.996→0.523→0.523→0.996→...→0.371/0.896/0.355... | vehicle pipe reads the churn live, 1s samples alternate |
| 03:59:35.388–54.994 | `[PipeLights] dir0/col0` alternate: dir0 `(-0.842,0.378,-0.385)` ↔ `(-0.020,±0.020,1.000)`, col0 0.498/0.523/0.996 | **what the PBR shaders upload — alternating every sample** |

Full `[PedDirect]` 128-sample distribution (intro):
- col: 0.996×37, 1.000×6, 0.498×23, 0.523×10, 0.896×4, 0.577×4, 0.354–0.356×3 → **2.8x spread**
- frameAt: (-0.020,-0.020,1.000)×74 [vertical], (-0.909,0.376,-0.178)×24 [fixed 2nd basis],
  (-0.842,0.378,-0.385)×17 [clock sun 08:03], drift (-0.819..-0.841, -0.429..-0.385)×13 [clock sun 08:03→08:19]
- flags=1 on every line **because the receipt runs after `chars_PedFillEnter` force-activated
  `rpLIGHTLIGHTATOMICS`** (chars_ambient.cpp:550-555) — the `flagW` counter is the honest
  signal (the game had it OFF at 35–71% of spans).

`[PedAmbPin]` = 0 lines this run: `D3DRS_AMBIENT` was constant in the intro (first-call
value equals the 0xFFFFFFFF seed → change-only receipt never fires). The ARCHIVE gameplay
run (`skygfx_dbg_2026-12-26_035911.log`) has 32 [PedAmbPin] lines with
`devPre=FE1419CA↔FF1419CA↔FFFFFFFF` — the FFP device-ambient flip channel is real in
gameplay (alpha byte differs) and the pin is load-bearing there; keep it.

### 2.2 Writer A — per-frame baseline: `SetLightsWithTimeOfDayColour` (0x7354E0)

Call order (gta-reversed `app_game.cpp:292-312` `Idle`):
1. `CGame::Process()` (`Game.cpp:714`; `Game.cpp:794` `CTimeCycle::Update()`)
2. skygfx `CTimeCycleUpdate_InteriorSunHook` (`src/core/main_scene.cpp:422-445`) runs after
   Update returns → `InteriorShadows_FrameEnter()` writes the **vertical** override
   `(0.019992,0.019992,-0.999600)` into `m_VectorToSun[16]` + 6 basis arrays
   (`src/render/interior_shadows.cpp:199-213`, receipt `[InteriorSun]`/`[SunBasis]`
   `override=1` at :378-410). Bracket still OPEN.
3. `SetLightsWithTimeOfDayColour(Scene.m_pRpWorld)` (`app_game.cpp:311`) — runs INSIDE the
   bracket (bracket closes later at RenderScene entry, `main_scene.cpp:647-651`):
   - pDirect colour = `m_fIllumination × 0.99609375 × CCoronas::LightsMult` — the grey
     scalar → **the 0.996 value** (`app_light.cpp:141-147`)
   - pDirect frame `at = -dir` (`app_light.cpp:157-166`) — while bracketed this is the
     **vertical** `(-0.020,-0.020,1.000)`; outside the bracket it is the clock sun from the
     16-entry ring `m_VectorToSun[m_CurrentStoredValue]` (`TimeCycle.cpp:371-377`, one slot
     written per Update; ring index `[SunBasis] idx=14→12→...→0` at ~30 fps = +30/s mod 16).
   - pAmbient colour = `AmbientLightColourForFrame` (world ambient).

So the *frame baseline* is: colour 0.996 grey, heading = bracket-or-sun, ambient = world.
The bracket restores the real ring AFTER this function consumed the override — and render
draws then see **both** headings (74 vs 54 of 128 samples) → something re-transforms or
re-reads the sun mid-render; the per-draw choke-point assert in §4 makes the fix
independent of which consumer does it.

### 2.3 Writer B — per-ENTITY toggles (the primary flash source)

`CRenderer::RenderOneNonRoad` (`Renderer.cpp:126-166`): for EVERY entity
`entity->SetupLighting()` → draw → `entity->RemoveLighting()`:

- **Physicals (peds/vehicles)**: `CRenderer::SetupLightingForEntity` (`Renderer.cpp:446-459`):
  `fMult = (GetLightingFromCol(true)×0.95+0.05) × CPointLights::GenerateLightsAffectingObject(...)`
  → `SetLightColoursForPedsCarsAndObjects(fMult)` (`app_light.cpp:306-322`):
  `pDirect = fMult × DirectionalLightColourForFrame` (= fMult×0.996),
  `pAmbient = fMult × AmbientLightColourForFrame_PedsCarsAndObjects + BrightnessAddedToAmbient`.
  fMult 0.35–1.0 → **the observed 0.354…1.000 colour spread** and the `in=[0.000..0.103]`
  ambient spread.
- **Map objects with `m_bLightObject`** (`Entity.cpp:675-695`): `fLight =
  GenerateLightsAffectingObject×0.5` → **the 0.498/0.523 pair** (0.5×0.996).
- **Map objects without it**: `SetupLighting` returns false — **no setup at all**; the draw
  inherits whatever the previous entity's `RemoveLighting` left.
- **`RemoveLighting`** (`Entity.cpp:697-704`): `SetAmbientColours(); DeActivateDirectional();`
  → `RpLightSetFlags(pDirect, 0)` (`app_light.cpp:45-47`) — **the direct light is OFF between
  entities**, and pAmbient jumps to the *world* ambient (a different base than the
  per-entity one) → the 3-state `in=[0.000..0.103] uniqIn=3`.
- **`DeActivateDirectional`** also runs for scorched entities (`Renderer.cpp:448-450`).

Consequence: within one frame, adjacent atomics are drawn with direct colour 0.35 / 0.5 /
0.996 / 1.0 and often with the direct term entirely disabled. On FFP (default pipe) that is
a per-object brightness/shading strobe; on the PBR pipes `pipeUploadLightColorForcePS`
reads `pDirect->color` live per draw (documented at `src/entities/chars_ambient.cpp:468-478`)
— proven by `[PipeLights] dir0/col0` alternating on every sample and `[VehSun] used=live`
alternating 0.355…0.996.

Cutscene objects (`CCutsceneObject`): no lighting overrides exist in gta-reversed
(`CutsceneObject.cpp` has none) — they are ordinary CObjects riding the same churn, which
is exactly what `src/core/main_ped.cpp:705-733` documents ("cutscene default-pipe atomics
… inherit per-entity/game lighting toggles frame-to-frame") and why `[PedLight]
ctx=cutscene-default` exists (5 lines, 10s throttle: 03:59:34.353, 44.340, 54.340,
04:00:04.346, 14.339).

### 2.4 Writer C — the skygfx span layer (third state; save/restore ping-pong)

`chars_PedAmbientEnter/Leave` (`src/entities/chars_ambient.cpp:645-778`) + nested
`chars_PedFillEnter/Leave` (:464-637) run per ped-pipe and per cutscene-default atomic
(`main_ped.cpp:724` branch, `chars_render.cpp` twin). Per span they:
1. save pAmbient + pDirect colour/flags/ltm->at (Enter :480-495),
2. write the pinned ambient `max(GetTimecycleAmbientPBR(), frozenGameAmb)` (:700-712),
3. force `rpLIGHTLIGHTATOMICS` ON when the game left it off (:550-555) — this is what
   `flagW` counts; 35–71% of spans need it,
4. restore the *per-entity* game state at Leave (:573-637) — i.e. **reinstating the churn**
   for the next draw.

`[PedFillPerf] colW=0 flagW=14499..106687 dirW=0 frameSwap=0` proves: colour/heading never
move inside a span (compare-before-write works), but the FLAG channel is a per-span
battleground. The lane-7 burst gate (chars_ambient.cpp:397-420) only bounds the *log*; the
writes still toggle every span (128 lines = 128 states in 0.27s in the 02:14 run).
The draw-boundary FFP pin `pedDrawAmbPin` (`main_ped.cpp:181-267`, `chars_render.cpp:748-880`)
handles only `D3DRS_AMBIENT` + the pAmbient dirty-flag re-arm — the pDirect churn is
untouched. Dirty-flag mechanics: `RpLightSetColor` marks the RW light dirty only on a
colour CHANGE (`chars_render.cpp:655-715` comment) — stale FFP uploads land outside the
span; that is why the pin exists and why a *single owner* must write stable values
(compare-before-write, no needless re-writes) rather than per-span oscillation.

### 2.5 Writer D — timecycle/weather/sky, interior sun bracket, tonemap

- Clock: cutscene fast-forwards 08:03:24→08:19:53 in ~45s (`[SysDump] clk=`), sun ring
  drifts (-0.842,0.378,-0.385)→(-0.814,0.372,-0.401) — a *smooth* drift, fine by itself.
- `tcSkyTop=(255,255,255) tcSkyBot=(5,5,5)` steady through the interior window — the
  whiteout-adjacent sky values from `cutscene-whiteout-lightfix.md`, stable this run.
- `Weather_SyncDirectionalLight` (`src/core/weather_dir.cpp:27-52`) never touches pDirect
  indoors (early return :30) — not a writer in this intro. `Weather_ApplyDirColumn` and the
  pDirect-seeded fallback (`weather.cpp:304-321`) are outdoor-only.
- `src/core/main_lights.cpp:48-51` writes pDirect only for PIPELINE_MOBILE; the wrapper is
  NOT wired (`main_lights.cpp:14-28`) — not a runtime writer here.
- `[Tonemap]` fired 7 times in the whole run, only 2 `cutscene=1` lines (03:59:34.424,
  03:59:54.684), both `sceneLuma=0.000 amb=(0,0,0) dir=(0,0,0)` + one exposure clamp
  1.5→1.0. Postfx is *not* toggling per frame.
- `[InteriorSun] active=1 transitions=0 selfheal=0` every 1s — bracket itself is stable;
  its interaction with Writer A's call order is the heading-dual-state root (§2.2).

---

## 3. Flashing vs tint — and ranking

FFP vertex lighting computes `I = ambient + dot(N, dir)·directColour` per draw call. The
observed churn changes **all three** terms per object per frame:
1. directColour 0.354↔1.000 (2.8x luminance),
2. dir vertical↔sun (shading pattern flips top-lit ↔ side-lit; for a face/prop that is a
   bright-dark sweep, not a hue shift),
3. the direct term's ON/OFF flag (35–71% of spans).

That is perceived as **flashing lights** (per-object strobing across many props/peds =
"crazy flashing throughout"), not a tint shift. A tint would require constant-luminance
hue motion; all values here are grey scalars — there is almost no hue in the churn at all.
Whole-frame uniform flashes would come from postfx exposure/colourfilter — the log shows
2 clamp events in 46 s and steady `sceneLuma=0`, so:

| rank | cause | presents as | confidence |
|---|---|---|---|
| 1 | per-entity pDirect colour+flags (`SetLightColoursForPedsCarsAndObjects` 0x735D90 + `DeActivateDirectional` 0x735C70 + `RemoveLighting`) | per-object strobe | **proven** (PedDirect spread, PedFillPerf flagW 35–71%, VehSun live churn) |
| 2 | pDirect heading dual-state (bracket vertical vs clock sun, re-transform vs bracket open/close) | per-object shading flip | **proven** (frameAt 74×vertical vs 54×sun, PipeLights dir0 alternation); exact mid-render re-transform call site not pinned |
| 3 | per-entity pAmbient 3-state (0.000/0.05/0.103) + our span reinstating it at Leave | ambient strobe on FFP objects between spans | proven (`in=[0.000..0.103] uniqIn=3`) |
| 4 | ambient derivation flips at intro end (out-flips 49/2s, 6 unique written values) | second-order brightness wander | proven in log, regime after 04:00:00 |
| 5 | D3DRS_AMBIENT stale FFP uploads | gameplay flicker channel (archive proof), quiet in this intro | proven in archive run only |
| 6 | postfx/tonemap | uniform frame flash | **not supported** by this log |

---

## 4. COMPREHENSIVE PERMANENT FIX PLAN

### 4.0 Design principle

**One owner, one per-frame state, one choke point.** During a cutscene every consumer
(FFP default pipe, skin pipe, building PBR, vehicle PBR, cutscene props) must observe the
same pDirect colour+flags+heading and the same pAmbient colour at every draw. Per-object
save/restore of the *churn* is removed; per-frame smoothness (the slow sun drift) is kept.

### 4.1 P0 — canonical cutscene light state (new, small)

- `src/entities/chars_ambient.h`: declare
  `struct CutsceneLightState { RwRGBAReal dirCol, ambCol; RwV3d dirAt; RwUInt32 flags; bool valid; }`,
  `void chars_CutsceneLightBeginFrame();`, `void chars_CutsceneLightAssert();`,
  `void chars_CutsceneLightEndFrame();`.
- `src/entities/chars_ambient.cpp` (next to the PedDirect receipt, ~:370-460):
  derive ONCE per frame when `CCutsceneMgr__ms_running`:
  - `dirCol = DirectionalLightColourForFrame × config->cutsceneLightFmult` with
    **`cutsceneLightFmult` default 0.5** → 0.498 = the modal game value and the value the
    whiteout audit proved safe (`chars_ambient.cpp:468-478`: 0.996 raise = whiteout, 0.498 =
    game). NEVER 1.0, NEVER a raise above the per-frame game scalar.
  - `dirAt = the bracket vertical (-0.020,-0.020,1.000)` while `[InteriorSun] active=1`,
    else `-m_VectorToSun[m_CurrentStoredValue]` (the clock sun) — chosen ONCE per frame,
    smooth (no per-draw flip).
  - `flags = rpLIGHTLIGHTATOMICS` (always on while cutscene runs).
  - `ambCol = max(GetTimecycleAmbientPBR(), frozenGameAmb)` — the exact value the current
    span pin already writes (0.150 in this intro; proven non-whiteout all run).
- `chars_CutsceneLightAssert()`: compare-before-write (same idiom as
  `chars_ambient.cpp:595-630`) of pDirect colour (via `chars_SetLightColor`, dirty-flag
  safe), pDirect flags, `ltm->at`, pAmbient colour. Cheap: steady state = 0 writes.
- Bounded receipt `[CutsceneLight]`: cap 16 change-only lines (col/dir/flags/amb + writer
  tag) + 1 summary/10s (`n=, writes=, stateChanges=`). This replaces guesswork about which
  writer moved the state.

### 4.2 P1 — choke-point enforcement in `src/core/main_lights.cpp` (the single owner)

`main_lights.cpp` is the designated "lights" TU. Add three byte-verified `InterceptCall`
hooks (same install pattern as `main_scene.cpp:452-482`), all gated on
`CCutsceneMgr__ms_running` (full no-op otherwise; `legacyFaithful` = full no-op too):

| hook site | function | cutscene behaviour |
|---|---|---|
| `0x735D90` | `SetLightColoursForPedsCarsAndObjects(fMult)` | call orig, then `chars_CutsceneLightAssert()` — every entity draw (physicals `Renderer.cpp:457` AND map objects `Entity.cpp:685`) gets the canonical colour+heading regardless of its fMult |
| `0x735C70` | `DeActivateDirectional()` | no-op while cutscene (keep the light active; scorched path `Renderer.cpp:448` keeps orig behaviour — gate on `bRenderScorched` caller state or accept the small over-light on scorched cutscene objects) |
| `0x735D30` | `SetAmbientColours()` | orig + assert canonical ambient (kills the world-ambient vs obj-ambient 3-state at `RemoveLighting`) |

This kills Writer B for **every** pipe and FFP draw that passes the entity lighting path —
including building/vehicle PBR uploads, which read `pDirect` live and need no source edit.
The mid-render re-transform residual (§2.2) is also neutralised because the assert runs at
every entity draw; the only uncovered draws are the no-setup paths
(`CRenderer::RenderOneRoad`, `Renderer.cpp:121-127`) — acceptable residual, see risks.

**Do NOT re-wire the unwired `SetLightsWithTimeOfDayColour` wrapper**
(`main_lights.cpp:11-28` — its 184-byte memsets would zero the timecyc ambient columns).
Add the hooks as new functions beside it.

### 4.3 P2 — span layer becomes assert-only during cutscenes

- `src/entities/chars_ambient.cpp` `chars_PedFillEnter/Leave` (:464-637): when
  `CCutsceneMgr__ms_running`, skip the save/restore entirely and only
  `chars_CutsceneLightAssert()` (Leave = nothing to hand back; the canonical state IS the
  state). Gameplay path byte-identical to today.
- `src/entities/chars_ambient.cpp` `chars_PedAmbientEnter/Leave` (:645-778): same —
  cutscene writes the canonical ambient (same value it writes today) but does not restore
  the per-entity `in` value at Leave (that restore is what reinstates the churn).
  `chars_PedAmbientOverrideWritten()` semantics unchanged (frame latch must not ingest our
  output).
- `src/core/main_ped.cpp:705-733` (cutscene-default branch): keep entering the span (it
  gives the [PedLight] receipt), but the span is now assert-only; extend the receipt with
  the canonical fields. `pedDrawAmbPin` (:786/:801) stays as-is (D3DRS_AMBIENT channel).
- `src/entities/chars_render.cpp:1031/1053` (ped pipe): same assert-only rule for
  cutscene; keep `chars_pedDrawAmbPin` unchanged.
- `src/entities/chars_contract.cpp` / `chars_contract.h`: no behavioural change expected —
  only verify the enter/leave contract balances with the new no-restore Leave (add the
  canonical-state invariant to the contract assertions).

### 4.4 P3 — optional follow-ups (outside the named file scope; orchestrator-owned)

- `src/render/vehicle_specular.cpp:220-260` (`[VehSun] used=live`): read the canonical
  colour in cutscenes (`used=pin`) so vehicle specular tracks the pinned state even if a
  vehicle draw misses the choke point.
- `src/render/pipelinecommon.cpp` (`pipeUploadLightColorForcePS` / light upload): if P1
  receipts still show residual alternation, clamp the uploaded colour/dir to the canonical
  state while cutscene (last resort; keeps shaders untouched).
- Ambient derivation flips (rank 4): freeze `GetTimecycleAmbientPBR()` per game frame
  while cutscene (the `chars_frameAmbNeedsUpdate` cache at `chars_ambient.cpp:670-680`
  should then key on the frame tick only during cutscene — kills the 49 flips/2s).

### 4.5 Anti-regression rules (non-negotiable)

1. **No colour raise**: canonical direct colour is 0.5x of the game per-frame scalar
   (=0.498 class). The 0.996 raise is the documented whiteout
   (`chars_ambient.cpp:468-478`, `cutscene-whiteout-lightfix.md`) and must not return.
   `cutsceneLightFmult` INI knob (0.0–1.0, default 0.5) + menu slider; NaN/inf folded to
   0 (`chars_FiniteOrZero` idiom, `chars_ambient.cpp:365-373`).
2. **Gameplay unchanged**: every new write gated on `CCutsceneMgr__ms_running`;
   `legacyFaithful` (`chars_lf()`) = complete no-op in every new path (P1 hooks return
   orig immediately). Receipts in the archive gameplay run must be reproducible.
3. **Bounded receipts**: `[CutsceneLight]` ≤ 16 change lines + 1/10s summary; existing caps
   (`[PedDirect]` 128, `[PedAmbPin]` 32) untouched.
4. **Fault safety**: asserts run under the same SEH + publish-before-write debt pattern as
   `chars_PedFillEnter` (`chars_ambient.cpp:495-505`); a fault leaves no half-applied state.
5. **Bracket hygiene**: do not alter `InteriorShadows_FrameEnter/Leave` or the
   `0x53C0DA` hook; the canonical heading *consumes* their output, it does not replace it.

### 4.6 Risks

| risk | mitigation |
|---|---|
| hooks at 0x735D90/0x735C70/0x735D30 affect gameplay if the gate misfires | gate on `CCutsceneMgr__ms_running` read fresh each call (0xB5F851, same probe as `main_lights.cpp:90`); add `[CutsceneLight] writer=gate` receipt proving hooks no-op outside cutscene |
| scorched-entity look changes (DeActivate suppressed) | exempt `WorldReplaceNormalLightsWithScorched` (`app_light.cpp:230-236`) path or accept +1 residual |
| 0.5x canonical makes peds slightly darker than their brightest per-entity frames | that is the deterministic trade; knob tunes it; acceptance uses *stability*, not brightness |
| residual flash on no-setup draws (roads, direct RpAtomicRender effects) | P3 pipeline upload clamp; receipts will show it (`[PipeLights]` samples) |
| heading choice wrong for outdoor cutscenes | derive per-frame from the bracket state (`InteriorSun` active → vertical, else clock sun); smooth and observable in `[CutsceneLight]` |
| double-pinning with the existing spans | P2 makes spans assert-only in cutscene — the two layers write identical values (compare-before-write = zero redundant writes, no dirty-flag churn) |

---

## 5. Acceptance criteria (next run, same intro 03:59:34–04:00:20)

1. **[PedDirect]** (or its cutscene successor): across the intro, col and frameAt are ONE
   state per game frame; the only movement is the smooth clock-sun drift (|ΔframeAt| < 0.01
   per second) — no vertical↔sun alternation, no 0.498↔0.996 alternation. Target: 128
   samples ⇒ ≤ 2 distinct cols (start/end drift) and 1 heading family.
2. **[CutsceneLight]**: `stateChanges=0` frames ≥ 95% of the cutscene; `writes=` small
   (compare-before-write working); `writer=` proves P1 hooks active and gates closed
   outside cutscene.
3. **[PedFillPerf]** during cutscene: `flagW=0` (no mid-span flag churn), `frameSwap=0`.
4. **[PedAmbientSum]** during cutscene: `uniqOut=1`, `flips=0` in every 2s window (also at
   the 04:00:00 regime change — P3 freeze) .
5. **[PipeLights]** 1s samples: `dir0/col0` constant across seconds (modulo drift);
   `anyNaN=0 anyZero=0` retained; no dir0=(0,0,0) first-sample zero.
6. **[VehSun]**: `used=pin` and col equals the canonical value on every sample.
7. **No whiteout regression**: `[Tonemap]` sceneLuma > 0 in interior frames (it was 0.000
   with timecyc blind — acceptable only if screenshots show non-blown walls); interior
   wall screenshots < 250/255 modal; no new exposure-clamp spam; `tcSkyTop=(255,255,255)`
   may persist (timecyc data) but must not reach the frame.
8. **Gameplay parity**: after the cutscene (and in a separate gameplay session) the
   receipt ranges match the 03:26–03:47 archive (`[PedAmb]` in/out, `[PedAmbPin]` devPre
   flips still fixed by the existing pin, `[PedDirect]` burst gate unchanged).
9. **legacyFaithful=1**: zero new writes, zero new receipts beyond one `[CutsceneLight]
   gate=lf` line.
10. **Visual**: user confirms intro plays with stable lighting end-to-end (the actual
    complaint), and receipts stay within caps (≤ 128 [PedDirect], ≤ 32 [PedAmbPin],
    ≤ 16+1/10s [CutsceneLight]).

---

## 6. Implementation order (for the executing lane)

1. P0 state + `[CutsceneLight]` receipts (chars_ambient.h/.cpp) — observability first.
2. P1 hooks (main_lights.cpp) — the actual fix.
3. P2 span assert-only (chars_ambient.cpp, main_ped.cpp, chars_render.cpp) — remove the
   ping-pong; keep gameplay byte-identical.
4. Run the intro; read receipts against §5. Only then consider P3.

Fix type: analysis+plan | Duration: 04:02-04:15 UTC | Files: docs/reports/intro-flash-lighting-plan.md
