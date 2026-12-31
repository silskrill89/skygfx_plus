# CJ flicker — lighting/shader audit (read-only, lane 7)

Run audited: pid 9572, build `DrawSMAA-hoist d0886dd+1` (2,716,160 B @ 01:18:32 UTC),
log `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` = session `2026-12-26 01:20:06` →
`01:24:05` (contains the screenshot window 01:20:34–44).
Evidence: 11 screenshots `2026-12/ gta_sa_*.jpg` (mtime 01:20:34.915 → 44.555) +
live log. No source/shaders/INI/game files were touched by this audit.

## TL;DR (verdict)

1. The CJ-only toggle is **not** ambient: `pAmbient` is pinned to 0.150 for every ped span
   (log `[PedAmb] out=(0.150,0.150,0.150) match=1 raise=0`, `[PedAmbientSum] out=[0.150..0.150] uniqOut=1 flips=0`),
   and the room/building ambient (`bld=(0.150…)`, `[PBR-Ambient] … interior=1 -> 0.125`) is constant.
   It is **not** postfx colour-filter/grading (filter=8 constant, grading 0.940→0.942 over the
   whole run = clock drift), **not** SSS (`sssEnable=0`, pass bails every frame), **not** SunShadow
   (off: `[SunShadow] wiring: enable=0`), **not** skin-PBR shader (`SkinPBR` is parked:
   `src/render/pipeline_shaders.cpp:509` `//ownPS(IDR_SKINPBR…) // Unused`; ped path is FFP/RW skin VS).
2. Pixel analysis of the 11 screenshots shows exactly **two deterministic states**, and the
   changed pixels are **sun-facing surfaces only** (floors, CJ, stove front, table leg), while
   walls/ceiling/wood doorframe are unchanged. That is the signature of the **directional light
   (`pDirect`) on/off-or-direction** term toggling — PBR building and FFP ped both read it, the
   building wall normals simply have NdotL≈0 for the toggling direction.
3. In gameplay our code does **not** touch `pDirect` at all: `chars_PedFillEnter` is an exact
   no-op outside cutscenes when the `pedLight*` knobs are 0, and these knobs are **never parsed
   or menu-exposed** (not in `main_config.cpp`, not in `menu_settings.cpp`; `configs[10]` is a
   zero-initialised static global, `src/core/main.cpp:46-47`), so `knobsActive == false`
   (`src/entities/chars_ambient.cpp:337-340, 350-352`). The cutscene-only stabilization is
   therefore **off for gameplay CJ**, and the game's own shared, per-entity, un-restored
   `pDirect` state is what CJ inherits each frame. Meanwhile the log proves `pDirect` **is**
   changing frame to frame in this interior: `[PipeLights] dir0` alternates between the
   interior-bracket direction `(-0.020,-0.020,1.000)` and the outdoor sun direction
   `(-0.65,0.40,-0.64…)`, and `col0=(0.000,0.000,0.000)` on every window.
4. Ranked root candidates: **H1** pDirect direction/colour/flag alternate at CJ's draw via the
   game's per-entity `SetupLighting`/`RemoveLighting` shared-state contract + the interior sun
   bracket's frame-inconsistent `m_VectorToSun` override; **H2** `fMult` from
   `CPed::SetupLighting` toggling (observed: game `pAmbient` at span entry alternates
   0.000 ↔ 0.125 in the same frame) with our fixed-0.150 ambient override breaking vanilla's
   ambient+directional pairing so only the directional half flickers; **H3** `rpLIGHTLIGHTATOMICS`
   left off for CJ on some frames (no gameplay ped equivalent of the vehicle 1-frame VehSun
   hold); **H4** prelit/stage-0 combine alternatives — ruled low.

---

## 1. Screenshot pixel analysis (what actually changes)

Coordinates native 1920x1080; 8-bit JPEG means; bright = e.g. `7ME0xKxgal` (01:20:38.938),
dark = `52vNAEfZle` (01:20:39.751), `zSoUVoxMtM` (41.511), `R8XPkh1dFq` (42.051). All 3 dark
frames are byte-for-byte the same state; the 8 bright frames the other state.

| region | bright (B,G,R order shown B=[R,G,B]) | dark | dark/bright |
|---|---|---|---|
| CJ tank top (torso) | [175.4, 177.0, 184.0] | [137.8, 141.8, 148.8] | **0.786–0.809** (display) |
| CJ jeans | 81.8 | 63.0 | **0.770** |
| far-room floor (through doorway) | [121.7, 105.2, 91.2] | [96.6, 81.8, 69.3] | **0.779** |
| doorway/kitchen floor | [77.8, 72.4, 65.4] | [66.4, 60.1, 51.8] | **0.827** |
| foreground floor right | [119.8, 113.4, 90.1] | [106.1, 99.6, 78.0] | **0.877** |
| foreground floor left | [92.9, 89.0, 71.2] | [89.8, 85.7, 68.5] | **0.964** |
| stove front (right) | 61.5 | 56.1 | **0.912** |
| table side/leg | [94.4, 73.0, 52.2] | [89.4, 68.1, 48.6] | **0.938** |
| blob shadow under CJ | [75.7, 80.7, 83.1] | [60.6, 64.0, 64.2] | **0.788** |
| left wall | [88.1, 84.5, 70.0] | [88.1, 84.5, 70.2] | 1.001 |
| wainscot left | [52.6, 43.8, 25.1] | [52.5, 43.8, 25.3] | 1.000 |
| wooden door frame | [77.9, 63.6, 37.1] | [77.6, 63.4, 37.0] | 0.997 |
| right wall above stove | [124.2, 121.0, 107.4] | [123.8, 120.7, 107.4] | 0.998 |
| far-room ceiling top | [122.8, 113.7, 106.4] | [122.7, 113.8, 106.9] | 1.001 |
| far-room blue wall | [184.5, 182.7, 182.6] | [183.9, 182.2, 182.4] | 0.998 |
| kitchen ceiling top band | [96.1, 91.3, 74.2] | [94.6, 89.9, 73.0] | 0.985 |
| yellow scene marker cone | [167.1, 167.2, 69.6] | [173.4, 173.3, 56.3] | R/G ~1.0, **B 0.81** |

Reading:
- The toggle is **multiplicative, neutral-direction** on CJ only in the sense that the
  tank top is neutral grey/white; head/skin adds a warmer delta (skin texture tint) —
  consistent with an *added neutral/grey* light term (SA's directional colour is a grey scalar,
  `SetLightsWithTimeOfDayColour`: `color = illumination*0.99609375*LightsMult` for R=G=B,
  `gta-reversed app/app_light.cpp:146-150`), **not** a texture/vertex-colour swap (which would
  not preserve the room and would not change the floor/stove).
- Floors, stove front, table side and CJ all lose the same light in the dark state; walls,
  doorframe, wood trim and ceilings do not. That is exactly **NdotL≈0 on vertical walls**
  for the toggling sun direction, with horizontal floors losing 12–22 % and vertical-facing
  CJ back losing ~20–23 %.
- In linear terms (display^2.2) CJ torso is ~1.65x from dark to bright: i.e. the missing term
  is ~0.65× the ambient-only light (see §5 for the pDirect-colour arithmetic).

There is no single-frame-interleave pattern in the 1 Hz screenshots: A→B at 38.94→39.75,
B→A at 39.75→40.45, A→B 40.45→41.51, B persists ≥0.54 s (41.51, 42.05), A again by 42.84.
So the toggle is a state that stays for tens of frames, not a per-frame alternation — which
matches a **per-frame game state** flipping (shared `pDirect` written per entity / bracket
open-vs-restored) rather than a per-draw race.

## 2. Log receipts in the screenshot window (01:20:30–45)

- Ambient is constant every window:
  `[PedAmbientSum] n=321 in=[0.000..0.125] out=[0.150..0.150] uniqIn=2 uniqOut=1 flips=0 src=tc out=(0.150,0.150,0.150) frozen=(0.125,0.125,0.125)` (01:20:40.021),
  `[PedAmb] frame=1109 interior=1 in=(0.000,0.000,0.000) out=(0.150,0.150,0.150) world=(0.150,0.150,0.150) bld=(0.150,0.150,0.150) match=1 raise=0 frozen=(0.125,0.125,0.125)` (01:20:41.202).
  Note the **input** `in` alternates 0.000 ↔ 0.125 between spans (`uniqIn=2`) — that is the
  game's `pAmbient` value at ped-span entry, i.e. the output of the game's
  `CPed::SetupLighting` → `SetLightColoursForPedsCarsAndObjects(fMult)` for that entity.
  Our override masks it for the FFP ambient, so `out` is flat; **the same `fMult` also scales
  `pDirect->color` in the game code**, which we do not mask.
- `[PipeLights]` (first forced pDirect colour/direction upload per 1 s window, from building
  PBR, `src/render/pipeline_lights.cpp:6-37, 207-237`; `buildingPipe.cpp:3795-3822`):
  - `01:20:30.792 … dir0=(-0.020,-0.020,1.000) col0=(0.000,0.000,0.000) anyZero=1`
  - `01:20:36.818 … dir0=(-0.658,0.405,-0.635) col0=(0.000,0.000,0.000)`
  - `01:20:38.819 … dir0=(-0.655,0.405,-0.638) …`
  - `01:20:42.011 … dir0=(-0.649,0.406,-0.643) …`
  - `01:20:43.114 … dir0=(-0.647,0.407,-0.645) …`
  `(-0.02,-0.02,+1.0)` is exactly `-kVerticalSun` (interior override vector,
  `src/render/interior_shadows.cpp:155` `{0.019992, 0.019992, -0.999600}`), and
  `(-0.658,0.405,-0.635)` is exactly `-m_VectorToSun` of the outdoor sun at 10:18
  (`CTimeCycle::Update`, `gta-reversed game_sa/TimeCycle.cpp:375-379`:
  `(+0.7+sin, -0.7, +0.2-cos)` normalised → (0.658,-0.405,0.635)). So **`pDirect`'s frame
  `at` (light direction) is alternating per frame between the interior-bracket override and
  the true outdoor sun**; and at the sampled first building-PBR upload of each window
  `pDirect->color` reads as 0.000.
- `[InteriorSun] active=1 reason=interior transitions=2 selfheal=0` constant; `[SunBasis]`
  constant (`sun0=(0.019992 0.019992 -0.999600)`, `override=1`) — the bracket itself is not
  flipping its own decision (transitions=2 for the whole session).
- No `[PedLight]` lines after 01:20:21.316 (cutscene ended; `[PtLightDiag] … cutscene=0`,
  `[CutsceneHook]` only once at 01:20:21.203); i.e. `chars_PedFillEnter` **returns at the
  cutscene gate on every gameplay ped span** (`chars_ambient.cpp:350-352`).
- Ped draw path: `[PedMultiMat] atomic=1F9E1928 mats=6 … t0='torso' t1='head'`,
  `[PED] dual pass skipped: zwrite=1 hasAlpha=0 pipe=075A6020` (default pipe for a non-skin
  atomic), `skinPipe=075A6088` (`[CutsceneHook]`); no PedShader desync receipts.
- Env capture (`[NeoRender] RenderReflectionScene enter` every ~2.05 s: 29.903, 31.964,
  33.981, 36.109, 38.203, 40.296, 42.358) and mirror composite (`[MirrorPass] gates passed`
  every ~2.05 s, `TypeOfMirror=2`) are periodic; the dark screenshots do not line up with
  them deterministically (dark at 39.75, 41.51, 42.05 vs captures at 38.20, 40.30, 42.36),
  so they are not the direct trigger but supply extra `RenderOneNonRoad`/`SetLights` passes.
- PostFX: `filter=8 pipeline=0` constant; `ColourFilter_Modern ENTER rgba1=(68,68,68,32)` at
  31 s → `(73,73,73,32)` at 41 s and `grading r=0.940 → 0.942` (clock interpolation, not a
  toggle); `chars_drawSSSBlur` bails `sssEnable=0`; IVGrade `-> RUN`; Radiosity `doRad=1`.
  `ForwardPlus collected 7 lights`, `BldBlack c4=(0.1500…)` constant.

## 3. Code audit — every writer of the ped-path lighting inputs

### 3.1 `pAmbient`
- Game (vanilla, reference): `SetLightColoursForPedsCarsAndObjects(fMult)`
  (`gta-reversed app/app_light.cpp:306-324`) writes `AmbientLightColour =
  fMult*AmbientLightColourForFrame_PedsCarsAndObjects + m_BrightnessAddedToAmbientRed`;
  `SetAmbientColours()` writes `AmbientLightColourForFrame`; `RpLightSetColor(pAmbient, …)`.
- Ours: `chars_ambient.cpp:17-23 chars_SetLightColor` → `RpLightSetColor` (0x751A90,
  sets the RW `dirty` flag — `chars_ambient.cpp:11-16`).
  - `chars_PedAmbientEnter` (chars_ambient.cpp:447-562) saves `pAmbient->color` (line 455),
    derives `GetTimecycleAmbientPBR()` cached per frame (lines 56-78, 466-477), raises against
    `PipelineAmbientFrozenGameAmbient()` (pipeline_ambient.cpp:502-505), writes
    `applied` (0.150, line 524) and sets `s_pedAmbWritten` (525).
  - `chars_PedAmbientLeave` (564-581) restores `s_pedAmbSaved` via `chars_SetLightColor`.
  - `chars_PedAmbientOverrideWritten` (119-122) excludes our write from
    `GameAmbientThisFrame`'s observation (pipeline_ambient.cpp:476-486).
- Our other pAmbient writers: none. `pipeline_ambient.cpp` only reads it (484, 688);
  `env_capture.cpp:60-62` reads it; `postfx_colourfilter_modern.cpp:575` reads it;
  `main_lights.cpp` wrapper is NOT wired (comment at main_lights.cpp:14-19) and only writes
  `DirectionalLightColourForFrame*1.5` for PIPELINE_MOBILE.
- Conclusion: pAmbient is pinned 0.150 per ped span; log confirms flips=0. **Not the flicker.**

### 3.2 `pDirect` — colour / direction / flags (`rpLIGHTLIGHTATOMICS`)
Game writers (source of truth `E:\SDKs\gta-reversed\source`):
- `ActivateDirectional()` 0x735C80: `RpLightSetFlags(pDirect, rpLIGHTLIGHTATOMICS)`
  (app_light.cpp:40-42). Called by `CPed::SetupLighting()` 0x553F00
  (Entity/Ped/Ped.cpp:3884-3887, always), `CEntity::SetupLighting()` when `m_bLightObject`
  (Entity/Entity.cpp:678-688), `CObject::SetupLighting`, `CCutsceneObject::SetupLighting`,
  `CVehicle::SetupLighting`, `3dMarkers.cpp:99`.
- `DeActivateDirectional()` 0x735C70: `RpLightSetFlags(pDirect, 0)` (app_light.cpp:45-47).
  Called by `CPed::RemoveLighting()` **unconditionally after every ped render, even when
  SetupLighting returned false** (Ped.cpp:3892-3902: `SetAmbientColours();
  DeActivateDirectional();`), `CEntity::RemoveLighting(reset)` (Entity.cpp:693-699),
  `CRenderer::RenderRoads/RenderFadingInEntities/RenderFadingInUnderwaterEntities`
  (Renderer.cpp:105,112,348), `CVisibilityPlugins::RenderReallyDrawLastObjects`
  (VisibilityPlugins.cpp:808-809), scorched-entity replace (app_light.cpp:175).
- Per-entity colour: `CRenderer::SetupLightingForEntity` 0x553E40 (Renderer.cpp:446-459):
  `generatedLightings = CPointLights::GenerateLightsAffectingObject(&pos,
  &entity->m_fDynamicLighting, entity); lightingMultiplier = (entity->GetLightingFromCol(true)*0.95
  + 0.05) * generatedLightings; SetLightColoursForPedsCarsAndObjects(lightingMultiplier);`
  → `DirectionalLightColour = fMult * DirectionalLightColourForFrame; RpLightSetColor(pDirect,
  &DirectionalLightColour)` (app_light.cpp:306-324); `pAmbient` gets the same `fMult` scaling.
  `CRenderer::RenderOneNonRoad` (Renderer.cpp:129-167) wraps EVERY non-road entity as
  `SetupLighting() → entity->Render() → RemoveLighting(bSetup)`.
  Note `RemoveLighting` never restores the previous `pDirect` colour — it only sets ambient
  to the frame colour and clears the flag. So between entities **`pDirect->color` and the
  frame LTM keep the last entity's values, and the atomics flag is 0**.
- `SetLightsWithTimeOfDayColour` 0x7354E0 (app_light.cpp:122-167, called once per Idle frame
  after `CGame::Process`, app_game.cpp:311) sets the frame colour
  `DirectionalLightColourForFrame = m_CurrentColours.m_fIllumination * 0.99609375 *
  LightsMult` and the pDirect frame; in the shipped 1.0 exe the frame direction follows
  `m_VectorToSun` (proved by `[PipeLights] dir0`, §2 — both values match `-m_VectorToSun`
  and `-kVerticalSun` exactly; gta-reversed's `m_vecDirnLightToSun` is the mobile/Android
  reconstruction and does not match the logged vectors).
- `WorldReplaceNormalLightsWithScorched` → `RpLightSetColor(pAmbient, lighting);
  DeActivateDirectional()` (app_light.cpp:170-177); `SetAmbientAndDirectionalColours`/
  `SetBrightMarkerColours`/etc. unused paths.

Our writers (all of them; verified by grep over `src/`):
- `chars_ambient.cpp` `chars_PedFillEnter` (333-420) / `chars_PedFillLeave` (422-439):
  - `fr/fg/fb = pedLightR/G/B * pedLightMult` (337-339); `knobsActive` false unless non-zero
    (340). **These fields are never parsed (`main_config.cpp` has no `pedLight` key; grep shows
    only chars_ambient.cpp uses them) and never menu-exposed (`menu_settings.cpp` has none),
    so they are always 0** (static `Config configs[10]`, main.cpp:46).
  - `cutsceneStabilize = (CCutsceneMgr__ms_running != 0)` (350). `if(!knobsActive &&
    !cutsceneStabilize) return;` (351-352) → **exact no-op in gameplay**.
  - Cutscene path only sets `rpLIGHTLIGHTATOMICS` if missing (392-395); colour is never raised
    here anymore (comment 386-391: the raise was removed after the airport whiteout).
  - Save/restore: saves `pDirect->color`, `ltm->at`, flags (356-358); restore on Leave via
    `chars_SetLightColor(pDirect, savedColor)` + `RpLightSetFlags(pDirect, savedFlags)` +
    `ltm->at = savedDir` (429-437). Only active while `s_pedFillApplied` (cutscene/knobs).
- `vehicle_specular.cpp:296-330` (vehicles): `sunActive = flags & rpLIGHTLIGHTATOMICS`;
  1-frame hold (`s_vehSunHoldFrames`) that temporarily sets the atomics flag for the
  colour/direction upload and restores it (321-328). **Vehicles have a 1-frame un-flicker
  guard; peds have none.**
- `envmap.cpp:416-436` `CRenderer::RenderFadingInBuildings` (our env-capture renderer):
  `DeActivateDirectional(); SetAmbientColours(); …; if(dirWasActive) RpLightSetFlags(… |
  rpLIGHTLIGHTATOMICS)` — restores only when it was active, and only for that pass.
- `weather_dir.cpp:33-47` `Weather_SyncDirectionalLight`: `if(currArea != 0) return false;`
  → **interiors never get the Dir column synced**; writes `RpLightSetColor(pDirect,
  &DirectionalLightColourForFrame)` outdoors only.
- Readers (never write): `buildingPipe.cpp:3054-3068` fingerprint, `3817-3826`;
  `vehiclePipe.cpp:1352, 1401-1405, 1941`; `sunShadow.cpp:346-356` (off);
  `postfx_colourfilter_modern.cpp:251-257`; `pipeline_lights.cpp` upload core
  (159-190: gated on `rpLIGHTLIGHTATOMICS` unless `force`), `buildingPipe.cpp` uses Force.

`m_VectorToSun` / interior bracket (this is what makes the direction frame-inconsistent):
- `src/render/interior_shadows.cpp` `InteriorShadows_FrameEnter` (420-503) saves all 16
  `m_VectorToSun` entries (0xB7CA50) + 6 shadow-basis arrays and writes `kVerticalSun`
  `(0.019992,0.019992,-0.999600)` to every entry (476-481).
  `InteriorShadows_FrameLeave` (506-541) restores the outdoor snapshot.
- Hook site `main_scene.cpp:420-444` `CTimeCycleUpdate_InteriorSunHook` runs right after
  `CTimeCycle::Update` inside `CGame::Process`, so **`m_VectorToSun` is vertical during
  `SetLightsWithTimeOfDayColour`** (which runs next in Idle, app_game.cpp:311) → `pDirect`
  frame `at = -kVerticalSun = (-0.02,-0.02,+1.0)` = light travelling **upward** (from below).
- `RenderScene_before` (`main_scene.cpp:645-653`) calls `InteriorShadows_FrameLeave()`
  **before RenderScene runs** → during the actual scene render `m_VectorToSun` holds the
  outdoor vectors again. Every in-scene consumer of `m_VectorToSun` (e.g.
  `GetSunDirection` `src/rw/gta.cpp:54-60`, `Entity.cpp:1782`, `Shadows.cpp:434`) therefore
  sees the **outdoor** sun, while `pDirect`'s frame still holds the **vertical** direction
  set earlier in the frame. That is a confirmed same-frame split of the sun direction. The
  logged `dir0` alternation (vertical vs outdoor) is the direct consequence: depending on
  which frame-time the window's first building upload lands relative to the bracket state,
  pDirect reads vertical or the previous frame's outdoor frame.

### 3.3 FFP / ped shader path and D3D9 lighting states
- Ped draws are fixed-function/vertex-shader lighting, no pixel shader: `SkinPBR` is never
  created/bound (`pipeline_shaders.cpp:509`), and the skin node (exe
  `nodeD3D9SkinAtomicAllInOne.csl`, privateData +0x14 = 0x761030 mesh render) is hooked by
  `src/render/skinNodeHook.cpp:47-53, 291-300` only for stage-0 bind repair.
- Our code never writes `D3DRS_LIGHTING`, `D3DRS_AMBIENT`, `D3DRS_COLORVERTEX`,
  `D3DRS_DIFFUSEMATERIALSOURCE`, `D3DRS_SPECULARENABLE` (whole-`src` grep: only
  `fp_debug.cpp:250-331` saves/sets/restores LIGHTING+SPECULARENABLE around its own debug
  pass, `shadowContract.cpp:1746-1810` reads COLORVERTEX/DIFFUSEMATERIALSOURCE for a
  receipt, `neo_render.cpp:405` reads LIGHTING). `pipeline_state.cpp` lists its own state
  set (`D3DRS_ALPHABLENDENABLE/SRCBLEND/DESTBLEND/BLENDOP/ZENABLE/ZFUNC/ZWRITEENABLE/CULLMODE/
  ALPHATESTENABLE/ALPHAFUNC/ALPHAREF`, pipeline_state.cpp:260-270) — no light/ambient/
  colorvertex state is part of the L1/L2/L3 doctrine, so those stay RW/game-owned.
- So the only FFP lighting inputs on a ped draw are: `pAmbient` (0.150, ours), `pDirect`
  (game, flags+colour+direction = the shared mutable state above), `pExtraDirectionals`
  (not used in this interior: `ForwardPlus collected 7 lights` constant, no vehicles), stage-0
  combine (`chars_pedStage0ForceCombine`) and the per-material texture (resync).

### 3.4 Vertex colour / prelit / stage-0 / stage ops
- `chars_pedStage0ForceCombine` (chars_texture.cpp:121-174): reads 6 stage-0 states, and only
  when non-canonical parks+writes `D3DTOP_MODULATE/D3DTA_TEXTURE/D3DTA_DIFFUSE`. Never
  touches COLOROP/ALPHAOP args in a way that alternates brightness; log `[PedStage0] combine
  pre(cop=3 …)` only in the cutscene (8-cap), post canonical, `ok=1`.
- `chars_PedStage0Resync` (186-470) / `chars_PedStage0HandBack` (480-536) /
  `chars_PedPostDrawCheck` (544-581): texture raster only (park/set + `dev->SetTexture(0,
  …)`); no colour/material/vertex writes. `[PedTex] stage0 mismatch … -> mat='torso'`
  receipts show normal per-mesh binds.
- `chars_atomicHasAlpha` (chars_render.cpp:600-637) reads material colour alpha and
  `preLitLum` alpha only; nothing writes prelit or material colour anywhere in `src/`
  (grep `preLitLum`, `m->color` assignments: none).
- `Possibility of vertex-colour/prelight toggling from our resync`: **ruled out** — no code
  path writes prelit/vertex colours or material colours; the ped FFP colour comes from
  texture × material × FFP light.

### 3.5 Per-frame alternation in scene/postfx switches
- `main_scene.cpp` `RenderScene_before` (519-…): the only per-frame state changes are
  interior-bracket FrameLeave (650), `pipeApplyWorldBaseline("[Frame]")` (644), race tick,
  wind; no pipeline/lighting switch toggling. `RenderScene_hook` (1515-1545) just calls
  before/RenderScene/after.
- `postfx_colourfilter_switch.cpp` / `postfx_colourfilter_modern.cpp`: filter is 8 every
  frame (`[PostFX] CF-SRC: effective pipeline=0 override=-1 bp=3 vp=10 colorFilter=8`), the
  colour-filter input `rgba1/rgba2` drifts with the clock (68→73), not toggling. SSS bails
  (`chars_render.cpp:202-206`, `config->sssEnable == 0`); if it did run it would read
  `GetTimecycleAmbientPBR()` at c21 (chars_render.cpp:400-406) — constant, not involved.
- `src/rw/defaultFuncs.cpp` is a tombstone (21 lines, all legacy clones removed; no live
  symbol). `pipeline_state.cpp` has no light writes. `pipeline_shaders.cpp` does not create
  `SkinPBR`.

## 4. Ranked hypotheses

### H1 (top) — pDirect is shared, un-restored per-entity game state, and its direction/colour
### flip frame-to-frame in the interior; our ped span only stabilises it in cutscenes.
Evidence for:
- In gameplay `chars_PedFillEnter` is a no-op (`chars_ambient.cpp:350-352`, knobs always 0),
  so nothing pins `pDirect` across CJ's `RpClumpRender` span.
- The game's own contract makes `pDirect` a cross-entity scratch global:
  `CPed::RemoveLighting` always `SetAmbientColours(); DeActivateDirectional();`
  (Ped.cpp:3892-3902); `CEntity::SetupLighting` only runs `SetLightColours(PedsCars, fLight)`
  when `m_bLightObject` (Entity.cpp:678-688) and never restores; `CObject::RemoveLighting` is
  a no-op when `!bRemove` (Object.cpp:594-604); `RenderOneNonRoad` wraps every entity
  (Renderer.cpp:129-167). So whatever the last entity (or the last early-out) left in
  `pDirect` is what the next draw sees unless its own SetupLighting rewrites it.
- Log proves `pDirect`'s frame `at` alternates between `-kVerticalSun` (interior bracket)
  and the outdoor sun: `[PipeLights] dir0` = `(-0.020,-0.020,1.000)` vs
  `(-0.658,0.405,-0.635)` / `(-0.649,0.406,-0.643)` / `(-0.647,0.407,-0.645)`, and
  `col0=(0,0,0)` at the first building-PBR upload of every window.
- Log proves `CPed::SetupLighting`'s `fMult` is unstable between spans of the same frame:
  `[PedAmbientSum] in=[0.000..0.125] uniqIn=2` (`pAmbient` at span entry = fMult-scaled game
  ambient before our override). Since `pDirect->color = fMult * DirectionalLightColourForFrame`
  (`app_light.cpp:306-324`) and `pAmbient` gets the same `fMult`, our fixed 0.150 ambient
  breaks the pairing and exposes `fMult` on the directional side only.
- Screenshot diffs: sun-facing surfaces (floors −12…−22 %, CJ −20…−25 %, stove −9 %, table
  leg −6 %, blob shadow −21 %) toggle; walls/doorframe/ceilings unchanged. Both pieces that
  change are drawn by pipelines that read `pDirect` (PBR building Force upload,
  buildingPipe.cpp:3795-3826; FFP ped skin). `DirectionalLightColourForFrame` itself is
  grey (app_light.cpp:146-150) → the added light is neutral, matching tank-top delta
  (37.6, 35.0, 35.0 display) vs dark.
- The interior bracket's restore at RenderScene entry (`main_scene.cpp:645-653`) creates a
  documented same-frame split: `m_VectorToSun` = outdoor during render while `pDirect`'s
  frame = vertical from `SetLightsWithTimeOfDayColour` (called before RenderScene). Any
  path that re-derives direction from `m_VectorToSun` mid-scene (or a frame whose
  `SetLightsWithTimeOfDayColour` ran after a bracket close) gives the other direction. This
  is the plausible mechanism for the per-frame direction flip seen in `[PipeLights] dir0`.

Uncertainty to close with a probe (cheap): log `pDirect->color`, `RpLightGetFlags(pDirect)`,
`RpLightGetFrame(pDirect)->ltm.at`, `DirectionalLightColourForFrame`, `currArea`,
`CCutsceneMgr__ms_running` once per ped span (or change-only, bounded) inside
`chars_PedFillEnter` (or the span) and per-frame delta on `[PipeLights]` (increase dedupe
window to include a 2-frame min/max of colour/dir). That tells whether CJ's draw sees
flags=0, colour=0, or the outdoor direction on dark frames.

Rank: **most likely**; explains the direction evidence, the sun-facing-only pixel signature,
and why gameplay CJ is unprotected while cutscene was fixed before
(`docs/reports/airport-cutscene-flicker.md`).

### H2 — `fMult` alternation with ambient override masking the ambient half.
Evidence: `in=[0.000..0.125]` in the log; `GetLightingFromCol(true)` = avg ambient
before-brightness + `m_fContactSurfaceBrightness` (`gta-reversed Entity/Physical.cpp:1317-1328`);
`generatedLightings = CPointLights::GenerateLightsAffectingObject(...)`
(`Renderer.cpp:452-458`, called per entity and stateful/light-register dependent); `CPed::
SetupLighting` always calls `ActivateDirectional()` then `SetupLightingForEntity`.
If `fMult` toggles between ~0 and ~1 on CJ spans and `pDirect->color` scales with it, the
directional term is the only one our fixed 0.150 ambient leaves visible. Magnitude check:
needs the directional term ≈ 0.65×ambient (linear) ≈ 0.0975 over 0.150 → e.g.
`fMult*DirectionalLightColourForFrame*NdotL = 0.10` → with DirFrame≈0.498 and NdotL≈0.4
fMult≈0.5, or DirFrame=0.15/NdotL=0.65. Plausible. This hypothesis and H1 are not exclusive —
`fMult` is exactly how the game writes `pDirect->color` per entity, so H1's colour half
*is* H2.

### H3 — `rpLIGHTLIGHTATOMICS` left off for CJ on some frames (FFP directional missing).
- `CPed::SetupLighting` activates the flag right before CJ's `entity->Render()`
  (`Renderer.cpp:129-167`, `Ped.cpp:3884`), so on the main `RenderOneNonRoad` path CJ's own
  flag is on. But `CPed::RemoveLighting` clears it after every ped, and paths that draw a ped
  clump **without** `SetupLighting` (e.g. `CVisibilityPlugins::RenderWeaponPedsForPC` at
  VisibilityPlugins.cpp:1028-1050 calls `ped->SetupLighting()` and never RemoveLighting;
  `CVisibilityPlugins::RenderReallyDrawLastObjects` clears it, VisibilityPlugins.cpp:808-809)
  can leave state off for following draws. Vehicles already needed a 1-frame hold for the
  same flag (`vehicle_specular.cpp:311-330`, hold at 313-328); peds have none outside cutscene.
- The `[PED] dual pass skipped … pipe=075A6020` lines show CJ's model also has a non-skin
  default-pipe atomic drawn via `myDefaultCallback` (`main_ped.cpp:534-552`), which enters
  `chars_PedAmbientEnter`; `in=(0.000,…)` spans are likely these (pAmbient after the
  previous RemoveLighting), not evidence about the skin atomics.
- Rank: plausible contributing mechanism; less likely to be the *only* cause because the
  floor PBR (Force upload, ignores the flag) also changes.

### H4 — vertex colour/prelit/material/stage-0 combine alternation — ruled out.
`chars_pedStage0ForceCombine` only enforces MODULATE/TEXTURE/DIFFUSE when non-canonical
(chars_texture.cpp:121-174); resync/handback/PostDrawCheck touch stage-0 texture raster
only; no `preLitLum`/material colour writer exists in `src/`; the added light is neutral grey
(FFP directional) while a texture/vertex change would be chromatic and would not touch the
PBR floor. Rank: very low.

### H5 — postfx / pipeline secondary effects — ruled out as cause, may be a small amplifier.
Colour filter constant (filter=8), grading drift 0.2 % over 10 s of clock; radiosity/AO are
screen-space and mostly depend on the same depth/normal buffer; SSS disabled; SunShadow
disabled; SSAO on. The blob shadow under CJ tracks CJ (FFP shadow quad lit by the same
lights), which is consistent with H1/H3. Rank: low.

## 5. Would `pDirect` colour ≈0.150 produce ~1.31x on the torso? (asked explicitly)

- Measured display means: tank top bright ~178.8 vs dark ~142.8 → display ratio 1.25–1.31
  depending on ROI; `dark/bright` ≈ 0.79. In linear light (sRGB^2.2, ignoring the postfx
  tonemap/grade) that is ≈1.6–1.65x. So the missing term is ≈ **0.65× ambient-only light**.
- FFP estimate: `I ∝ ambient + D*NdotL` with ambient = our `pAmbient` = **0.150**.
  `dark→bright = 1 + D*NdotL/0.150 = 1.65` ⇒ `D*NdotL ≈ 0.0975`.
  - With `D = 0.150` ("0.150-ish") that needs `NdotL ≈ 0.65` — exactly the sun-facing value
    of CJ's back for the outdoor sun direction `(0.65,-0.40,0.64)`; a torso facing the sun
    at ~50° elevation is the bright case and the vertical/upward override gives NdotL≈0.
  - With the cutscene-time `DirectionalLightColourForFrame ≈ 0.498` and `fMult≈1`
    (`[PedLight] … saved=(0.498…)` during the cutscene at 01:20:21), `NdotL ≈ 0.2` suffices.
- So **yes**: a `pDirect` colour in the 0.10–0.30 band (0.150 is right in it) with typical
  NdotL 0.2–0.65 and ambient 0.150 fully accounts for the observed ~1.31x display / ~1.65x
  linear torso ratio — and for the 0% on walls (NdotL≤0) and 12–22% on floors (NdotL ~0.64).

## 6. Concrete minimal fix proposal (for orchestrator / other lanes; not applied here)

Two small, independent changes; both are the "gameplay ped counterpart" of what cutscene and
vehicles already do. Recommend doing (A) first, then (B) if the probe still shows the
direction toggle.

**(A) Extend the existing ped-span `pDirect` save/restore (chars_ambient.cpp
`chars_PedFillEnter/Leave`) to gameplay, unconditionally for the span (not cutscene-only,
not knob-gated):**
1. Drop the `if(!knobsActive && !cutsceneStabilize) return;` early-out for the
   save/restore half (keep it only for the pedLight direction/colour fill knob branch,
   lines 366-384). Always save/restore `pDirect->color`, `pDirect` flags, `ltm->at` around
   the ped span (already implemented, lines 356-364, 429-437; `s_pedFillApplied` debt already
   SEH-safe).
2. Inside the span, if the saved state lacks `rpLIGHTLIGHTATOMICS` (i.e. the game's
   `RemoveLighting`/other pass cleared it before CJ's skin atomic, as cutscene already
   handles at 386-395) re-set it via `RpLightSetFlags(pDirect, saved | rpLIGHTLIGHTATOMICS)`;
   and if `pDirect->color` is (near) zero while `DirectionalLightColourForFrame` has luma
   > epsilon, raise the colour to `DirectionalLightColourForFrame` (bounded, finite-filtered,
   never darkens) — i.e. re-enable the cutscene stabilisation for gameplay peds, gated
   `!legacyFaithful`.
3. Keep it strictly per-span so PBR buildings drawn outside the span keep the game's value.
   Add a bounded change-only receipt `[PedDirect] flags=%d->%d col=(...) frame=(...) savedDir=(...)
   fade fMult?` (cap 64/session, throttled) so the next run proves flags/colour state at CJ's
   draw and whether the fix fires; this is also the probe that closes H1 vs H3.

**(B) Remove the same-frame `m_VectorToSun` split (interior_shadows/main_scene):**
- Either keep the interior override in `m_VectorToSun` for the whole RenderScene (move
  `InteriorShadows_FrameLeave()` from `RenderScene_before` to `RenderScene_after`, so
  `SetLightsWithTimeOfDayColour` and every in-scene `m_VectorToSun` reader agree), or, if the
  bracket must be restored before the scene, explicitly pin `pDirect`'s frame direction to the
  matching vector for the frame (save its LTM at bracket enter, restore together with the
  bracket, and apply it via `RpLightSetFlags/`RwFrameTransform` only on the outermost bracket
  — never halfway). The goal: **one sun direction per frame** for both `m_VectorToSun` and
  `pDirect`'s frame, so `[PipeLights] dir0` stops alternating between `(-0.02,-0.02,1.0)` and
  the outdoor vector. Note the current vertical vector `kVerticalSun=(+0.02,+0.02,-0.9996)`
  ends up as pDirect `at=(-0.02,-0.02,+1.0)` (light travelling upward) for FFP/PBR because
  `at = -m_VectorToSun`; if the intent is a top-down sun for lighting, the bracket will need
  to write the opposite sign for `pDirect`'s frame (or only the shadow basis arrays should
  get the down vector). Keep this decision with the orchestrator/designer: it changes the
  indoor look (floor currently flips between two looks; fixing to one picks one of them).

**Not recommended:** another ambient tweak (ambient is already constant 0.150, flips=0),
touching `SkinPBR` (pipeline_shaders.cpp:509 parked; adding a PS would replace FFP lighting
and is a feature, not a fix), or raising `pbrAmbientFloor`/colours (the room is already
stable; the toggle is directional).

## 7. Validation / skips
- Read-only audit: no build, no game run executed by this lane. All checks were source
  reading (`src/entities/chars_*.cpp`, `src/core/main_ped.cpp`, `src/core/main_scene.cpp`,
  `src/render/pipeline_{ambient,state,shaders,lights}.cpp`, `src/render/interior_shadows.cpp`,
  `src/render/skinNodeHook.cpp`, `src/render/envmap.cpp`, `src/render/vehicle_specular.cpp`,
  `src/render/buildingPipe.cpp`, `src/rw/gta.{h,cpp}`, `src/rw/defaultFuncs.cpp`), log
  reading, gta-reversed reference reading (`Renderer.cpp`, `app/app_light.cpp`,
  `app/app_game.cpp`, `Entity/Ped/Ped.cpp`, `Entity/Entity.cpp`, `Entity/Physical.cpp`,
  `TimeCycle.cpp`, `Mirrors.cpp`, `VisibilityPlugins.cpp`), and pixel analysis of the 11
  screenshots.
- Not verified (needs runtime): exact writer that leaves `pDirect->color` at 0 at the
  building-PBR upload (`[PipeLights] col0=(0,0,0)`), and whether CJ's skin atomics draw with
  flags on/off on dark frames; the one-line `[PedDirect]` receipt in §6(A) closes both.
- The exe itself is packed/obfuscated around 0x7354E0/0x757400; the direction-source claim
  relies on the log vectors matching `-m_VectorToSun` / `-kVerticalSun` exactly, not on a
  disassembly of the shipped binary.

Fix type: diagnosis | Duration: 2026-12-26 01:23-01:45 UTC | Files: docs/reports/cj-flicker-lighting-audit.md
