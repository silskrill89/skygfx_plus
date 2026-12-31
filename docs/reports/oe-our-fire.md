# OE6 - Our fire / smoke / explosion effect handling (inventory)

Date: 2026-12-20. Lane: **OE6**. Project: `C:\Dev\shaisse_hub\skygfx_plus`.
Read-only inventory; the only file written is this report.

Search terms run over `src/`: `fire, smoke, explosion, flame, particle, FX_, CExplosion,
CBurst, CAlternating, CFire, molotov, flare, embers, heat haze` (plus `RenderEffects,
CPostEffects` for the effects integration). Every hit was inspected; the `fired[]`/`fires`
debug-latch hits and the `FX_QUALITY` enum hits are not effects code and are excluded below.

## 0. Headline

**This tree has no fire, smoke or explosion rendering code of its own.** There is no
`CExplosion` / `CBurst` / `CAlternating` / `CFire` hook, no fire/smoke particle shader, and
no soft-particle family module. What exists is a set of **state shields around the vanilla
effects phase** (RenderEffects, CPostEffects, CCoronas/CPointLights, the buffered-sprite
flush), one **CPU-side colour wrapper for CPointLights sprites**, and one **inert GPU
particle module**.

The lineage checkout at `E:/dev(dave)/skygfx_plus_expIV` carries the soft-particle family
that this tree does not: `src/render/fire.cpp`, `smoke.cpp`, `softparticles.cpp`,
`muzzleflash.cpp`, `watersplash.cpp` (recorded as ONLY-E in `docs/plans/merge-matrix-src.md`
lines 130-171). Nothing from that family is present or hooked here.

Evidence of absence:

- `grep -E "CExplosion|CBurst|CAlternating|CFire" src/` -> 0 hits (only comments naming
  `CWeaponEffects`/`CSpecialFX` inside `RenderEffects`, `src/core/main.cpp:2287-2288`).
- No `shaders/**/*{Fire,Smoke,Particle,Sprite,Ptfx,Corona}*` file and no matching `.cso`
  (`resources/cso/` has none; `resources/resource.h` has no `IDR_WAKEPARTICLEPS`).
- `resources/textures.txd` contains only `env_chrome`, `env_glass`, `env_paint`,
  `env_rubber` - no effect textures.

## 1. Inventory table

"Textures involved" names what the code in THIS tree names; where the tree names nothing,
the vanilla texture families are listed from the lineage policy tables and marked
*(lineage)* - they are not defined here.

| Effect | Code path (file:line) | Textures involved | Current shader | Defects / limits |
|---|---|---|---|---|
| **Fire / flames** (`prt_fire`, car fire, bike fire, flamethrower) | None in this tree. Vanilla `g_fx.Render` inside `RenderEffects` (0x53E170): phase bracket `src/core/main.cpp:2291-2311`, install `:5888`. State repaired only at phase enter/exit by `effectsForceAlphaBlock` (`src/core/main.cpp:2179-2284`). | Vanilla FX textures *(lineage fire family: `wjet6`, `fireball6`, `bullethitsmoke`, `waterspark_16`)*; `effectsPC.txd` is the only FX txd named here (`src/render/particles_gpu.cpp:10`). | Fixed-function sprite pipe. No particle PS, no VS. | No per-prim blend/alpha policy; additive ONE/ONE ignores source alpha for RGB; no soft particles; no lighting; no distortion; no heat shimmer. Only the phase-wide alpha sweep applies. |
| **Sparks / overheat** (`waterspark_16`) | Same as fire. | *(lineage)* `waterspark_16`. | FFP | Same as fire; sparks are additive and share the same unmodulated-RGB limit. |
| **Explosions** (`explosion_*`, `explosion_fuel_car`, fireballs) | None. Vanilla effects phase only (`src/core/main.cpp:2291-2311`). `CPointLights` raised by explosions go through the corona window (`src/render/coronaShield.cpp:740-864`). | *(lineage)* `fireball6`, `bullethitsmoke`, explosion textures in `effectsPC.txd`. | FFP | No explosion-specific hook at all. Light burst is only shaded as a point-light cone/glow; sprite layer has no opacity premultiply (see §3). |
| **Smoke** (white/grey: exhaust, skid, gunsmoke, dust, riot smoke, map smoke sheet) | None. Vanilla effects phase only. | *(lineage smoke family: `smoke`, `smoke4`, `smoke5`, `collisionsmoke`, `smokeII_3`)*. | FFP | No smoke-vs-fire blend discrimination; saturating alpha can draw opaque grey squares; no soft-particle fade against geometry. |
| **Muzzle flash / camflash** | None. | *(lineage)* `sphere`, `sphere_CJ`. | FFP | No flash-specific handling; shares the additive sprite limits. |
| **Molotov / flare / weapon + special FX** | None. Drawn inside `RenderEffects` (`g_fx.Render`, `CWeaponEffects`, `CSpecialFX` - named in `src/core/main.cpp:2287-2288`, `:2339-2341`). | *(lineage)* `smoke4` for flare; weapon FX textures unnamed. | FFP | No hooks; only the phase-wide resync. |
| **Heat haze** | Mirror only: `CPostEffects::m_bHeatHazeFX` / `m_bHeatHazeMaskModeTest` (`src/render/postfx.cpp:374-375`, declared `src/skygfx.h:1087-1088`). | None | **None** - no pass, no shader. | No consumer anywhere in `src/`; no distortion pass. PS2 reference behaviour is documented in `docs/PS2 Screen Effects.md:186-191` (24x24 scan/render, UV offset animation). |
| **Water splash / wake particles** (the one particle family with hooks) | `src/render/neoWaterdrops.cpp:183` `hookWaterDrops`; `CreateFxSystem` 0x4A10C9/0x4A1139/0x4A11A9 at `:223-225`; `AddParticle` 0x7294A6 etc. at `:253-289`; fire-hydrant audio at `:196-208`. `src/render/particles_gpu.cpp:217-297` spawn, `:299-351` flush. | Vanilla water FX systems (`water_splash_big/_splash/_sml` via CreateFxSystem; `prt_watersplash`, `prt_boatsplash`, `prt_wake` via AddParticle); their textures are not named in this tree. | FFP + `WakeParticlePS` **absent** (`IDR_WAKEPARTICLEPS` is not in `resources/resource.h`). | Hooks cover water only, gated on `neoWaterDrops` (`src/core/main.cpp:5685`). GPU module is phase 1: pool + age/expire, no draw (`src/render/particles_gpu.cpp:349-351`). |
| **Coronas / point-light glow** (lamps, traffic lights, pickups, vehicle lights, explosion light burst) | `src/render/coronaShield.cpp`: CCoronas::Render 0x6FAEC0 hook `:879-1020` (install `:1071-1124`); CPointLights::Render 0x7002D0 at 0x53E21D/0x53DE6B `:740-864` (install `:1126-1147`); CSprite 0x700B6B `:673-683` (install `:1149-1169`); per-draw force `:197-306`; depth force `:164-171`. | Vanilla corona/sprite textures (not named in this tree; `particle.txd` family). | FFP | Blend/ZWRITE forced to ONE/ONE + ZWRITE off; ZTEST forced on; alpha test normalised to `GREATEREQUAL@0` = pass-all (`:237-268`), so the sprite alpha cannot shape a soft glow. No cone fade, no screen-edge skip, no dynamic z-bias. Only the CPointLights wrapper gets an opacity premultiply (see §3). |
| **Sun / lens flare** | `CClouds::Render` hygiene hook `src/core/main.cpp:2647+`, installs `:5682-5683` (0x53DCA2 / 0x53DFA0); glare toggle `doglare` `:1546-1569`, install `:5686`. | Vanilla sky/cloud textures; `CloudsPS`. | `CloudsPS` (`IDR_CLOUDPS`, `resources/resource.h:133`) for clouds; flare is FFP. | Flare is only state-hygiened, not reshaped; intro captures show detached/oversized glow blobs. |
| **Vehicle light sprites** (head/tail/lightbar) | `src/extras/veh_shaders.cpp:323` `surfaceTypeClassify` (name -> surface); the intro artifacts' `vehiclePipe.cpp:2875-2913` / `veh_shaders.cpp:319-372` refs are stale (2875 now lands in the PBR material switch). | Vehicle light textures. | FFP / vehicle pipe. | Missing or flat lens sprites in 11 intro captures (see §4); classification/routing suspected, not proven. |
| **PS2 "Fx" shader entries (not particle FX)** | `src/render/buildingPipe.cpp:1654-1660` binds `ps2BuildingFxVS` / `ps2EnvSpecFxPS`; IDs `IDR_PS2BUILDINGFXVS` 223 / `IDR_PS2ENVSPECFXPS` 212 (`resources/resource.h:97,82`). | n/a | `ps2BuildingFxVS`, `ps2EnvSpecFxPS`. | Named "Fx" but these are PS2 specular/env-map effect entries, not fire/smoke. Listed so a later search does not mistake them for an effects path. |

## 2. Effects-system integration (what we actually wrap)

### 2.1 RenderEffects (0x53E170)

- Installed by `InterceptCall(&RenderEffects_orig, RenderEffects_hook, 0x53EAD3)` at
  `src/core/main.cpp:5888`, gated on `config->coronaBlendShield` (`:5887`).
- Hook body `src/core/main.cpp:2291-2311`: `effectsForceAlphaBlock("RenderEffects.enter")`
  -> orig -> `CoronaWindow_Close()` -> `effectsForceAlphaBlock("RenderEffects.exit")` ->
  `pipeApplyWorldBaseline("[Frame]")`.
- The function covers `CCoronas::Render`, `g_fx.Render` (the whole particle system:
  fire, smoke, explosions, sparks, weapon FX), `CGlass`, `CWeaponEffects`, `CSpecialFX`,
  search lights and fog, then tail-jumps into `CPostEffects::Render`
  (`src/core/main.cpp:2287-2289`, `:2339-2341`).
- `effectsForceAlphaBlock` (`:2179-2284`) is the only repair the particle draws get. It
  **defers** while a glow producer owns the batch (`:2200-2207`), clears stale Im2D
  overrides (`:2268-2275`) and re-pins the canonical alpha block via `pinAlphaBlock()`
  (`:2277-2283`).

### 2.2 CPostEffects

- Mirrors and wrappers live in `src/render/postfx.cpp:322-391` (colour filter, radiosity,
  night/infrared vision, grain, speed FX, darkness filter, **heat-haze flags `:374-375`**),
  declared in `src/skygfx.h:1000-1100`.
- `CPostEffects::Render` (0x7046E0) exit is hooked at 0x53E227 by
  `CPostEffects__Render_hook` (`src/core/main.cpp:2323-2333`, install `:5895`).
- `CPostEffects::DrawFinalEffects` is replaced at 0x53EBE9 (`src/core/main.cpp:5923`);
  the body is `src/render/postfx.cpp:5581-5727` (SMAA, FXAA3, ImGui, YCbCr, debug overlay,
  baseline re-pin).
- Other CPostEffects hooks: colour filter 0x704D1E, radiosity 0x704D5D/0x704FB3,
  darkness 0x704D48, infrared 0x704F4B, night vision 0x704EDA, grain 0x704F59/0x704EE8/
  0x705078/0x705091 (`src/core/main.cpp:5907-5921`).
- With PBR the colour filter is locked to `COLORFILTER_MODERN(8)` (project rule; runtime
  override in `postfx.cpp ColourFilter_switch`), so fire/smoke colours are always pushed
  through `ModernColorFilterPS`.

### 2.3 Corona / sprite windows

- `coronaShield.cpp` owns the producer window: `g_inCoronasRender` (`:45`),
  `g_coronaBodyDone` (`:48`), `s_pointLightWindowDepth` (`:60`), `CoronaWindow_Open`
  (`:596-614`), `CoronaWindow_Close` (`:615-662`), producer predicates
  (`:1025-1044`). The CCoronas entry is a byte-verified 20-byte trampoline over
  0x6FAEC0 (`:1071-1124`).
- `spriteFlushShield.cpp` brackets the actual rasterisation: 0x70CF62 / 0x70CF9B
  (`SpriteFlushIndexedDraw_hook`, `:635-764`) and 0x701FE9 (`PostFxFlush_701FE9_hook`,
  `:766-797`), installs `:799-861`, window-close canonical re-sync `:583-630`. Install
  call `src/core/main.cpp:5607`.
- `transparency.cpp` parks/restores the alpha-entity pass (0x553213 -> 0x733F10,
  `:299-389`, install `src/core/main.cpp:5612`) - it covers alpha-sorted entities, which
  includes some effect-bearing atomics.
- `shadowContract.cpp:215-249` hooks the stencil shadow pass at 0x7113B0; its prologue
  reads `Fx_c` (0xA9AE00) at `:220` - proof the effects singleton is in the address table,
  but the hook is for shadows, not particles.
- `CClouds::Render` (0x53DCA2/0x53DFA0) and `CCoronas::RenderReflections`
  (0x53DCAC/0x53DFD8) + `RenderSunReflection` (0x53E12B) are also wrapped
  (`src/core/main.cpp:5682-5683`, `:5889-5891`).

### 2.4 particles_gpu.cpp

- `gpuParticlesEnable` config: `src/skygfx.h:876`, parsed `src/core/main.cpp:4489-4490`,
  saved `:5305`, menu `src/core/debugmenu_ui.cpp:1692-1695`, default 0
  (`src/core/presets.cpp:279`).
- Module: `GPUParticles_ProbeCaps` (`particles_gpu.cpp:133-155`), `Init` (`:161-192`),
  `WakeSpawnFromTempBuffer` (`:217-297`), `FrameFlush` (`:299-351`). Pool is a fixed
  POD ring (`GPUPART_MAX_POOL` 1024, `particles_gpu.h:37`).
- It samples the Im3D wake TempBuffer (`TempVertexBuffer` / `TempBufferVerticesStored`,
  `particles_gpu.cpp:33-36`) and integrates age/velocity. **No hooks, no shader, no draw,
  no device state** (`particles_gpu.h:4-6`, `particles_gpu.cpp:349-351`). Its own backlog
  names the missing pieces (`particles_gpu.cpp:9-21`): effectsPC.txd harvest,
  `TexAlpha_Classify`, `SP_Faded`, `WakeParticlePS.cso`, a wake-flush hook.

## 3. The one piece of fire-like shading logic: the CSprite point-light wrapper

`CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect` (`src/core/main.cpp:1586-1691`,
installed at 0x700B6B, `:5928-5931`) is the closest thing to a fire/glow shader in the tree:

- Saturating float->byte colour (`pointLightSat`, `:1597-1602`).
- `+16` bias scaled by sprite intensity, except in the additive case (`:1642-1649`).
- When the device is on the additive pair (`ONE/ONE`, `:1635-1641`), RGB is premultiplied
  by the sprite intensity (`:1656-1672`) - the RAGE `color.xyz = opacity*color` idea in CPU
  code.

Limit: this wrapper serves **CPointLights** (fog cones, warm glow dots, traffic-light style
glows), not `CCoronas` sprites - `coronaShield.cpp:160-163` explicitly notes that CCoronas'
own z-test is a different path. So CCoronas glow (including explosion light bursts) gets
ONE/ONE without the opacity premultiply, which is the blown-out-blob mechanism documented in
`docs/reports/rage-peds-vfx.md:274-278`.

## 4. What the intro captures show for fire / smoke

No intro artifact names fire, flames, a smoke plume or an explosion. The opening scene has
no burning source; what the captures show is the **sprite/corona/particle family and haze**,
which is the same state path fire and smoke use. Cross-refs (`docs/artifacts/`):

| Artifact | Entry | What it shows | Relevance to fire/smoke |
|---|---|---|---|
| `intro-lights-analysis.md` | `:31-33`, `:35-36`, `:42-45` | Lamp cones as brown pyramids, oversized glow ellipses, glow blowout, detached lamp heads, blue/purple cone | The additive-cone/glow defects that fire and smoke sprites share |
| `intro-alpha-analysis.md` | `:23` (#2), `:35` (#14), `:43-44` (#22/#23), `:47` (#26), `:53` (#32) | Brown/tan square quads, cones, giant dark-brown glow blob | Opaque particle quads = blend/alpha pin leak; same family as fire/smoke |
| `intro-materials-analysis.md` | `:33`, `:49` | Class MT-B: "sprite quads drawn opaque with the wrong texture (coronas, window lights, particles)" | Groups the particle failure with the light failure |
| `intro-geometry-analysis.md` | `:31` (#4), `:35` (#8), `:38` (#11) | Particle/corona billboards as brown cubes; row of decal/particle quads on the car | Particle quads misread as geometry |
| `intro-lighting-analysis.md` | `:12` (#2), `:22` (#12), `:29` (#19), `:42` (#32), `:57` | Particle quads; milky brown/grey haze; item 4 "[HIGH] floating brown square quads" | Haze here is fog/exposure, **not** heat haze - no heat-haze evidence in the intro |
| `intro-shadows-analysis.md` | `:59` (#44), `:69` (#54) | Brown square sprites; black blob at CJ hip | Particle quads again |
| `intro-log-attribution.md` | `:92-93` | 69 layer-3 repairs; ALPHAFUNC drift including `dev=8` (ALWAYS) and `dev=7` (NEVER); `[CoronaShield] additive drift (forced)` x10 | Corroborates the state-drift mechanism behind opaque quads |
| `intro-ui-analysis.md` | `:58`, `:102` | HUD sprites and the same particle-quad list | HUD sprites share the buffered-sprite flush |

Two caveats when reading those artifacts: their line references predate the current
corona/sprite modules (e.g. `main.cpp:1568-1588` is now `:1586-1691`;
`coronaShield.cpp:405-422` is now the capture/restore block at `:384-509`), and none of them
isolated a fire or smoke source - they classify the shared sprite path.

## 5. Integration surface: five hooks a new effect stack could plug into

1. **Effects phase bracket - `RenderEffects` 0x53E170 (call site 0x53EAD3).**
   `src/core/main.cpp:5888`, body `:2291-2311`. One begin/end around coronas, particles,
   glass, weapon FX, special FX, fog and postfx. Best for a frame-scoped effect stack
   (collect emitters, sort, set a phase baseline) without touching each draw.
2. **Glow producer window - `CCoronas::Render` 0x6FAEC0 + `CPointLights::Render` 0x7002D0
   (0x53E21D / 0x53DE6B), per-draw `CSprite` 0x700B6B.**
   `src/render/coronaShield.cpp:1071-1124`, `:1126-1147`, `:1149-1169`; per-draw force
   `:197-306`; wrapper `src/core/main.cpp:1586-1691`. Best for emitter classification and
   per-sprite shaping (cone/screen-edge fade, z-bias, size/intensity budget).
3. **Sprite rasterisation - buffered flush 0x70CF20 draw sites 0x70CF62 / 0x70CF9B and
   post-fx TempBuffer draw 0x701FE9.**
   `src/render/spriteFlushShield.cpp:799-861`; hooks `:635-764`, `:766-797`; capture/close
   contract `spriteFlushShield.h:108-147`. This is the only place a custom sprite pixel
   shader can be bound per batch (soft-particle depth fade, alpha clip, premultiply).
4. **Screen-space post - `CPostEffects::Render` exit 0x53E227 and `DrawFinalEffects`
   0x53EBE9.**
   `src/core/main.cpp:5895` / `:5923`; bodies `:2323-2333` and
   `src/render/postfx.cpp:5581-5727`. Best for heat haze / distortion, half-res additive
   particle passes, emissive bloom and any effect that needs the depth buffer after the
   scene is complete.
5. **Particle manager - spawn `CreateFxSystem` 0x4A10C9 / 0x4A1139 / 0x4A11A9 and
   `AddParticle` 0x7294A6 family, plus the per-system draw `FxManager_c::Render` 0x4A92A0
   -> `fxSystem_c::Render` 0x4AA160.**
   Spawn hooks already exist for water in `src/render/neoWaterdrops.cpp:210-229`,
   `:253-289`; the system-level draw is **not hooked in this tree** (the lineage hooks
   0x4A930A in its softparticles module). Best for per-prim material policy for the
   fire/smoke families, light emission, and spawning GPU particles from the real FX
   systems instead of the wake TempBuffer.

Adjacent but not counted above: `CClouds::Render` 0x53DCA2/0x53DFA0 (sun/moon/flare,
`src/core/main.cpp:5682-5683`), `CSkidmarks::Render` 0x53E175 (`:5869`), the two
`CCoronas::RenderReflections` sites + `RenderSunReflection` (`:5889-5891`), and the device
reset vtable hook (`src/render/postfx.cpp:4976`).

## 6. Related reports

- `docs/reports/rage-peds-vfx.md` - RAGE vs ours for particles/coronas, gap table
  (`:263-281`) and the intro-lights explanation (`:307-315`).
- `docs/reports/cryengine-particles-vfx.md` - CryEngine vs RAGE vs ours, ranked ports
  (`:186-203`, `:249-252`).
- `docs/plans/merge-matrix-src.md` - ONLY-E soft-particle family (`fire.cpp`, `smoke.cpp`,
  `softparticles.cpp`, `muzzleflash.cpp`, `watersplash.cpp`).
- `docs/PS2 Screen Effects.md:186-191` - PS2 heat-haze reference.
