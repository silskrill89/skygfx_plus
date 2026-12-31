# Interior shadows - what runs indoors today

Question: "are shadows disabled in the interiors? would be nice if they was enabled".

Scope: `src/render/shadowContract.cpp`, `shadows.cpp`, `interiorShadows.cpp`,
`depthPrepass.cpp`, SSAO in `postfx.cpp`, `buildingPipe.cpp`, plus the shipped
`E:/games/gtasa_skygfx_plus/skygfx.ini` and gta-reversed (`E:/SDKs/gta-reversed`).

## Answer

Nothing in our code disables shadows indoors. There is **no `CGame::currArea`
gate in any shadow path** - not in the stencil/volume contract, not in the
`CShadows` decal hooks, not in SSAO or the depth prepass. The only
interior-aware shadow code is `interiorShadows.cpp`, and it *helps*: indoors and
in garages it temporarily makes `CTimeCycle::m_VectorToSun` near-vertical so the
real-time ped/vehicle decal is projected straight down instead of along the
outdoor sun (`interiorShadows.cpp:126-176`). Interiors still look shadowless for
three other reasons: (1) SSAO is switched off globally in the shipped INI
(`ssaoEnable=0`, `depthPrepassEnable=0`), (2) the stencil-volume direction and
the decal *displacement/front/side* values come from the timecycle shadow fields,
which the bracket does **not** touch (`Game.cpp:822-826`,
`RealTimeShadowManager.cpp:102-109`), so cast shadows indoors still point along
the outdoor sun and land in walls, and (3) interior cells mostly carry baked
lighting, so there is often no geometry-authored shadow to show even when the
passes run. Vanilla has no interior gate either (gta-reversed `Shadows.cpp`,
`StencilShadows.cpp` - the only stencil gate is `GraphicsHighQuality()`).

## Shadow types

| Shadow type | Runs indoors today? | Why | Lever | To enable / fix |
|---|---|---|---|---|
| Stencil shadow volumes (`CStencilShadows`) | Pass runs, but direction is wrong | Only gate is `GraphicsHighQuality()` (`gta-reversed StencilShadows.cpp:135-137`). Light direction is `s_SunPosNrm` set from `CTimeCycle::m_fShadowFrontX/Y` every frame (`Game.cpp:822-826` -> `StencilShadows.cpp:107-109`), i.e. the outdoor sun. Our `shadowContract.cpp:1029-1131` wraps the pass for state only - no interior logic. Walls occlude the volume, so it reads as absent. | `shadowStencilVolumes=1`, `stencilShadows=1`, `shadowMode` | Override `s_SunPosNrm` (0x8D5244) or `m_fShadowFrontX/Y` indoors in the interior bracket |
| Real-time decal shadows, peds/vehicles (`CRealTimeShadow` -> `CShadows::StoreRealTimeShadow`) | Yes - and placement is corrected | No interior gate (`RealTimeShadowManager.cpp:74-121`). `m_VectorToSun` is forced near-vertical by our bracket (`interiorShadows.cpp:161-169`, restored at `:210`). But the decal quad also uses `m_fShadowDisplacementX/Y`, `m_fShadowFrontX/Y`, `m_fShadowSideX/Y` (`RealTimeShadowManager.cpp:102-109`) which stay outdoor values. | `interiorSun` (forced to 1 in `shadows.cpp:534`; no INI key), `shadowPed=1`/`pedShadows=1`, `shadowVehicle=1`/`stencilShadows=1` | Extend the bracket to those six timecycle fields |
| Static / stored shadow decals (`CShadows::RenderStaticShadows` / `RenderStoredShadows`) | Yes, if any polys are queued | No interior gate (`Shadows.cpp:557-660`, `:757`). These are pre-baked polys from the model/shadow data; interior cells usually have none, so nothing appears. Our contract hooks only save/restore state (`shadowContract.cpp:560-582`). | `shadowStatic=-1`, `shadowDecalPass=1` | Author interior shadow polys (asset work), or draw a contact decal for peds/props indoors |
| SSAO (depth-based) | No - off everywhere, not interior-specific | No `currArea` check in `DrawSSAO_Overhaul` (`postfx.cpp:7253`) or the dispatch (`:5594-5606`). Its depth source is the quarter-res depth prepass (`postfx.cpp:6545-6547`), fed from buildingPipe draws including interior geometry (`buildingPipe.cpp:4248-4257`). But shipped `ssaoEnable=0` and `depthPrepassEnable=0`. | `ssaoEnable`, `depthPrepassEnable` | Set both to 1. Note the prepass only contains building geometry, so AO appears on walls/floor, not under peds |
| Interior sun bracket (`interiorShadows.cpp`) | Active indoors and in garages | Overrides all 16 `CTimeCycle::m_VectorToSun` entries to `normalize(0.02,0.02,-1)` for the scene-render span, restores verbatim after (`:63`, `:128-130`, `:161-169`, `:210`). Affects only `CRealTimeShadow::CalcPedShadowValues`. Gated by `Shadows_InteriorSunActive()` = mode != Off (`shadows.cpp:378-381`). | `interiorSun` (always 1 from `Shadows_ConfigureFromIni`, `shadows.cpp:534`) | Already on. Extend it to the other shadow timecycle fields |

## Shipped INI values (`E:/games/gtasa_skygfx_plus/skygfx.ini`)

- `[Shadows]` (`:26-35`): `shadowBlendMode=0`, `shadowDarkness=50`, `shadowDecalPass=1`,
  `shadowFilterQuality=2`, `shadowMode=3` (Map requested; unimplemented, clamps to
  Contract), `shadowPed=1`, `shadowStatic=-1`, `shadowStencilVolumes=1`, `shadowVehicle=1`.
  No `interiorSun` key exists - the value is forced to 1 in code.
- `depthPrepassEnable = 0` (`:81`), `fixShadows = 0` (`:110`), `pedShadows = 1` (`:185`),
  `shadowContractEnable = 1` (`:213`), `ssaoEnable = 0` (`:226`), `stencilShadows = 1` (`:243`).

So the shadow contract and the interior sun bracket are on, SSAO/depth prepass are off,
and every shadow toggle that exists is already enabled.

## Vanilla comparison

gta-reversed has no interior check in `Shadows.cpp`, `RealTimeShadowManager.cpp`,
`ShadowCamera.cpp` or `StencilShadowObject.cpp`; `StencilShadows.cpp` only checks
`GraphicsHighQuality()`. Vanilla therefore also runs the decal and volume passes indoors,
with the outdoor sun. Peds/cars indoors get a real decal shadow (not just a blob) in
vanilla - it is simply projected with the wrong direction, which is what
`interiorShadows.cpp` was written to fix. Our artifacts already record the same
observation: "no contact/cast shadow under any prop in the interior" is STILL-OPEN and
low confidence because "interiors may legitimately use baked shadows"
(`docs/artifacts/crashbatch-4.md:29`, `docs/reports/shadows-issues.md:89` IN-2).

## The 3 smallest changes for good interior shadows

1. **Enable SSAO for interiors (config only, ~2 min).** Set `ssaoEnable=1` and
   `depthPrepassEnable=1` (`skygfx.ini:226`, `:81`). The depth prepass already draws
   interior building meshes (`buildingPipe.cpp:4248-4257`) and SSAO has no interior gate
   (`postfx.cpp:7253`), so AO appears on interior walls/floor corners immediately.
   Limitation: the prepass holds building geometry only, so no AO under peds/vehicles.
   Effort: **XS** (no code).

2. **Extend the interior bracket to the other timecycle shadow fields (S).**
   `interiorShadows.cpp:161-169` only overrides `m_VectorToSun` (0xB7CA50).
   `CRealTimeShadowManager::Update` also feeds `m_fShadowDisplacementX/Y`,
   `m_fShadowFrontX/Y` and `m_fShadowSideX/Y` into `StoreRealTimeShadow`
   (`RealTimeShadowManager.cpp:102-109`), so decals indoors are still offset by the
   outdoor sun. Save/override them (near-zero displacement, vertical front) and restore
   in `FrameLeave` (`:179-212`) with the same pattern. Effort: **S** (~40 lines, reuses
   the existing save/restore machinery).

3. **Make the stencil-volume sun vertical indoors (S-M).** The volume pass reads
   `s_SunPosNrm` (0x8D5244), set each frame from `m_fShadowFrontX/Y*2, -1.5`
   (`Game.cpp:822-826` -> `StencilShadows.cpp:107-109`). Re-writing that vector (or the
   `m_fShadowFrontX/Y` entries) inside the existing bracket would make volume shadows
   project downward indoors instead of into the walls. Effort: **S-M** (~30 lines, but
   needs an in-game A/B because the stencil pass is the black-mass suspect family).

Change 1 is free and safe; 2 and 3 are localized to `interiorShadows.cpp` and share one
save/restore bracket.
