# light-fmult-pin — vanilla per-entity light-colour swing pinned in gameplay

**Lane:** pin the vanilla per-entity light-colour swing (measured root cause of camera-turn two-state brightness jumps, `docs/reports/aces20-official-alignment.md` §13 / §13.4 follow-through).
**Date:** 2026-12-31
**Write scope used:** `src/core/main_lights.cpp` (fix + receipts), `src/render/pipeline_lights.cpp` (receipt field only), `docs/reports/light-fmult-pin.md` (this), appended `docs/reports/aces20-official-alignment.md` §13.6 (pointer).
**Not touched:** any INI / `gta_sa.set`, `weather_dir.cpp`, `main_scene.cpp`, `pipeline_ambient.cpp`, `chars_ambient.cpp`, `vehicle_specular.cpp`, `postfx_*`, HLSL. No build / deploy / taskkill; game left running, logs read only.

---

## 1. Root cause (file:line)

| Piece | Location | Behaviour |
|---|---|---|
| `SetLightColoursForPedsCarsAndObjects(fMult)` hook | `src/core/main_lights.cpp:1023-1034` (was `:909`) → engine `0x735D90` | gameplay: `orig(fMult)` only; **no pin** |
| `SetAmbientColours()` hook | `src/core/main_lights.cpp:1043-1054` (was `:924`) → `0x735D30` | gameplay: `orig()` only |
| `DeActivateDirectional()` hook | `src/core/main_lights.cpp:1063-1072` (was `:943`) → `0x735C70` | gameplay: `orig()` only |
| Canonical ONE-state pin | `CutsceneLight_Enforce` `main_lights.cpp:809-879` (was `:796`) | early-returns on `!clsGateWanted()` (`:812`) → **cutscene-gated** |
| Gate | `CutsceneLight_GateActive` `main_lights.cpp:634-655` | true only while `CCutsceneMgr__ms_running` + 750 ms sticky hold (`:647`), false under `legacyFaithful` (`:636`) |
| Receipt sampled | `pipeline_lights.cpp:8,46` `[PipeLights] col0` = first slot-0 colour upload per 1 s window | recorded `1.000 ↔ 0.096` at dusk (`skygfx_dbg_2026-12-31_082750.log` 08:22:55–08:23:20) |

**What writes `pDirect->color` in gameplay** (gta-reversed `app_light.cpp:306-323`, `Renderer.cpp:446-458`, `Entity.cpp:680-687`; verified against the live log):

| Writer | fMult / colour | Observed class (`dir=(1.00,1.00,1.00)` at that dusk) |
|---|---|---|
| `CRenderer::SetupLightingForEntity` (physicals: peds, vehicles, objects) | `(GetLightingFromCol(true)*0.95+0.05) * generatedLightings` — `GetLightingFromCol` is timecycle-ambient derived (`Physical.cpp:1317-1326`), so dusk `≈ 0.1` | `0.096 … 0.251` |
| `CEntity::SetupLighting` (map objects/buildings) | `generatedLightings * 0.5` (no point lights → `0.5`) | `0.500` (the 0.498 modal class) |
| `CTimeCycle`/`SetLightsWithTimeOfDayColour` + `weather_dir.cpp:52-57` `Weather_SyncDirectionalLight` (frame-start, `!clsGate` only) | full `DirectionalLightColourForFrame` (`1.0×`) | `1.000` (e.g. `RenderRoads` starts with `DeActivateDirectional + SetAmbientColours` and renders road buildings with **no** `SetupLighting`, so its PBR upload samples the frame-start full write — `app_game.cpp:149`, `Renderer.cpp:341-364`) |

Which class a draw observes depends on **render order**, and turning the camera reorders the frame → whole-frame jump between discrete `pDirect` states. Vehicles (`[VehSun] used=pin col=0.260`) and peds (`chars_ambient` span) are already insulated; vanilla/world draws were not.

## 2. Gate history (why the canonical pin was cutscene-only)

- Git history is a single squashed commit (`870acce`, 2026-12-31) — no per-line blame. The gate's origin is documented in the file header (`main_lights.cpp:452-499`) and the cutscene reports (`docs/reports/intro-flash-lighting-plan.md` §4, `intro-flash-exec-lighting.md`, `intro-flash-residuals-final.md`): the canonical pin was built as a **cutscene** fix ("crazy flashing lights": per-entity `fMult` colour spread, `RemoveLighting` DeActivate flag churn, interior-sun vs clock-sun 2-heading alternation).
- It is a **shared project gate** (`CutsceneLight_GateActive`) consumed by other lanes: `weather_dir.cpp:40` (skip the full-strength `pDirect` write), `weather.cpp:170`, `pipeline_ambient.cpp:565,680` (cutscene ambient branch), `vehicle_specular.cpp:654`, `diagnostics.cpp:1113` (`cutscene` flag in `[SysDump]`).
- **Why a plain ungate of the shared gate is unsafe:** flipping `CutsceneLight_GateActive()` to true in gameplay would switch `pipeline_ambient`'s gameplay ambient policy to the cutscene branch, skip `weather.cpp`'s gameplay path, change `[SysDump] cut=`, and turn on the **pAmbient** + **flags** + **heading** writes of `CutsceneLight_Enforce` at every entity draw — gameplay ambient is deliberately owned by the `pipeline_ambient` dwell latch (`ambient-flicker-regression-fix.md` §2.1) and `chars_ambient`'s span pin. That is exactly the kind of "specific code separates them" divergence the lane must not introduce.
- `legacyFaithful` must stay byte-identical → the gameplay path has to fold away under `legacyFaithful` too.

## 3. Fix choice + justification

**Chosen:** the canonical ONE-state value (`0.5 × DirectionalLightColourForFrame`, finite-guarded — the 0.498 modal class, already proven in cutscenes) becomes THE `pDirect` **colour** in gameplay too, applied **after** the byte-exact original at the game's own per-entity lighting choke points:

- `CutsceneLight_SetLightColours.hook` (`0x735D90`): `orig(fMult)` → `glpGameplayPin("setlcol")` (`main_lights.cpp:1029`)
- `CutsceneLight_SetAmbientColours_hook` (`0x735D30`): `orig()` → `glpGameplayPin("setamb")` (`main_lights.cpp:1049`) — covers the render passes that begin with `SetAmbientColours` (`RenderRoads`, `RenderFadingInEntities`, `RenderFadingInUnderwaterEntities`, `RenderReallyDrawLastObjects`) so the frame-start `1.0×` write can never be sampled by world/road draws.
- `glpGameplayPin` (`main_lights.cpp:944-980`): `pDirect->color := clsFiniteOrZero(0.5 × DirectionalLightColourForFrame)`; compare-before-write through `RpLightSetColor` (RW dirty flag safe), keeps the game's `alpha`, SEH guarded, self-healing.
- `Lights_DirPinMode()` (`main_lights.cpp:918-921`) exposes the mode to the receipt; `s_glpMode = 1` is stamped when the cutscene pin runs (`main_lights.cpp:814`).
- `CutsceneLight_Enforce` / `CutsceneLight_FrameBegin` / `clsDerive` are behaviourally untouched (cutscene path byte-identical; gameplay callers of `Enforce` — `"frame"`, `"spanfill"` — still early-return on the closed gate).

**Why not the fMult clamp fallback:** clamping `fMult` to `≥ 0.95 × canonical` can only bound the low side; the game's own `1.0×` frame-start write and the map-object `0.5×` class are not `fMult`-driven at all, so the two-state jump would persist. Pinning the exact canonical value removes *all* classes with one rule and needs no threshold.

**Why the pin value is still correct for day/night:** `DirectionalLightColourForFrame` is timecycle-owned (`CTimeCycle::CalcColoursForPoint`, and `weather_dir.cpp:42-44` writes the interpolated Dir column into it every frame). `glpGameplayPin` re-reads it on every call — the pin follows the day cycle exactly; only the **per-entity micro-swing inside one moment** (the fMult 0.05..1.0 scatter) is removed. Never `1.0×` (the documented whiteout raise, `main_lights.cpp:507-510`).

**Why not a new hook on `RpLightSetColour`:** global interception would also catch infrared/night-vision heat colours (`SetLightsForInfraredVisionHeatObjects`), ped-light knob fill (`chars_ambient`) and every restore path; the choke-point pin touches only the two vanilla per-entity writers and leaves every other owner alone.

## 4. Preserved behaviours

| Behaviour | How preserved |
|---|---|
| Cutscene canonical pin (colour + flags + heading + `pAmbient`, `[CutsceneLight]`/`[CutsceneLightSum]` receipts) | gate-active branch of both hooks unchanged; `CutsceneLight_Enforce`/`FrameBegin` bodies unchanged |
| `legacyFaithful` | `clsGateWanted()` false → `glpGameplayPin` returns at `main_lights.cpp:947-950` before any read/write (`s_glpMode = 0`) — byte-identical |
| Vehicle sun pin (`[VehSun] used=pin`) | untouched (`vehicle_specular.cpp`); live feed becomes constant → the 500 ms dwell finally adopts the canonical value instead of holding a stale latch (see §6) |
| Ped pins (`chars_ambient` spans, `[PedDirect]`, `[PedAmbientSum]`) | untouched; `chars_PedFillEnter` saves the already-pinned colour and `chars_PedFillLeave` hands it back |
| Gameplay `pAmbient` owner | **not touched** in gameplay (colour-only pin); `SetAmbientColours` orig still writes `pAmbient`; `pipeline_ambient` dwell / `AmbFrozen` unaffected |
| `rpLIGHTLIGHTATOMICS` flags in gameplay | untouched — vanilla `ActivateDirectional`/`DeActivateDirectional` per entity; `0x735C70` stays orig-only in gameplay |
| Heading (`m_VectorToSun` / interior-sun bracket) | untouched in gameplay (frame-level owner, `interior_shadows.cpp`); cutscene heading pin unchanged |
| Shadows / `kStencilPassAddr` clusters | no render-state, no D3D9 state, no stencil touched (only `RpLightSetColor` on `pDirect` when the value differs) |
| Night look / interiors | canonical = `0.5 × 0` = `0` where the game already zeroes `pDirect` in interiors (`[PedDirect] col=(0.000) area=3`, `[SysDump] pDir=(0.00)`) |
| SM3.0 / shaders | none touched |
| Receipt formats | `[PipeLights]` fields keep order/meaning, `pin=<n>` appended (key=value parsers by name: `tools/intro_flash_check.py:543-551` reads `dir0`/`col0`/`anyZero`/`anyNaN`, unaffected); `[CutsceneLight*]` unchanged |

## 5. Expected receipts (next run)

- `[PipeLights] n=… dir0=… col0=(≈0.500,0.500,0.500) anyNaN=0 anyZero=0 pin=2` — `col0` **stable** through the dusk window (it only walks slowly with the day cycle via `DirectionalLightColourForFrame`), no `1.000 ↔ 0.096` alternation; `pin=2` in gameplay, `pin=1` during a cutscene, `pin=0` under `legacyFaithful`.
- `[DirPin] pin=1 mode=gameplay col=(≈0.500,0.500,0.500) pins=… corr=…` (new, throttled 2 s, own tag `dirpin`): `col` = the pinned canonical value; `corr > 0` proves the pin is actively overwriting the per-entity `fMult` write (a `0.096`-class write is undone to `0.500` on every draw); `pins`/`corr` reset per window.
- `[CutsceneLight*]`/`[CutsceneLightSum]` unchanged in cutscenes (`hooks=3/3`, `writer=install`).
- `[VehSun]` `used=pin` stays; its `col` will move from the stale latch (`0.260`/`0.328`) to the canonical `0.5 × D` (e.g. `0.500` at that dusk) once the live feed holds still for 500 ms, and then track day/night — expected consequence of the upstream fix, not a regression.
- `[SysDump] pDir=` sampled at a tick may still read `(0.00,0.00,0.00)` (sampled between passes where the game's `DeActivateDirectional`/ambient-only phase leaves no setup write) — `col0` in `[PipeLights]` is the proof line.

## 6. Residuals / out of scope

- `weather_dir.cpp:52-57` still writes the full `1.0 × DirectionalLightColourForFrame` to `pDirect` at `Weather_Update` each frame in gameplay (it only skips under the cutscene gate). The pin at `0x735D30` re-asserts the canonical colour right after (`RenderRoads`); draws that happen between `Weather_Update` (`main_scene.cpp:551`) and the first render pass hook (clouds/moving things at `app_game.cpp:142-143`) still sample the frame-start value — one constant per frame, not an order-dependent jump. Routed (not edited): skip that write when `Lights_DirPinMode()==2`, or move `CutsceneLight_Enforce("frame")` after `Weather_Update`.
- `main_scene.cpp:538` `CutsceneLight_Enforce("frame")` still early-returns in gameplay before `Weather_Update`; extending the pin there would be overwritten by `Weather_Update`, so the pin lives at the choke points instead.
- Infrared/night-vision heat colours (`SetLightsForInfraredVisionHeatObjects`) are not intercepted; if a ped/vehicle render inside vision FX calls a lighting choke point, the pin would write the canonical colour for that draw (same as the cutscene pin already does). Not observed in logs; route if receipts show it.
- No INI key added (pin is unconditional for non-`legacyFaithful`).

## 7. Validation

| Check | Command | Result |
|---|---|---|
| `main_lights.cpp` syntax | `cl /Zs …` (`%TEMP%\opencode\zs_dirpin.bat`, VS2022 x86, Release\|Win32 includes) | **LIGHTS_EXIT=0** (only pre-existing `C4005` + `C4551` at `:298/:445`) |
| `pipeline_lights.cpp` syntax | same bat | **PIPELIGHTS_EXIT=0** (only pre-existing `C4005`) |
| Build / deploy / game | — | SKIPPED by brief (no `--fastest`, no taskkill; logs read only) |

---

Fix type: bugfix (vanilla light fMult swing pin) | Duration: ~50 min | Files: src/core/main_lights.cpp ([DirPin] gameplay pDirect colour pin @:564-577, :814, :883-980, hooks :1023-1054), src/render/pipeline_lights.cpp (`[PipeLights] … pin=%d` @:15-50), docs/reports/light-fmult-pin.md, docs/reports/aces20-official-alignment.md §13.6
