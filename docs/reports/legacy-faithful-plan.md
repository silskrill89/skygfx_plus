# `legacyFaithful` — one master switch that makes "all levers off" equal vanilla SA

Date: 2026-12-23 · Scope: design only; this file is the only write · Project: `C:\Dev\shaisse_hub\skygfx_plus`

Goal: with `legacyFaithful=1` (default **OFF**), every behaviour the five baseline-parity
reports call a divergence is skipped and the corresponding vanilla SA path runs. With
`legacyFaithful=0` the tree behaves exactly as today — every gate below is a single
`if (legacy_faithful())` predicate layered on top of the existing levers; no existing
lever is repurposed and no default changes.

Reports used (every claim cites one of these):

| Tag | Report |
|---|---|
| **ped** | `docs/reports/baseline-parity-ped.md` (§0 V1-V7, §1 table, §2, §3) |
| **bld** | `docs/reports/baseline-parity-building.md` (§ "Technique parity", § "five techniques", § "Is the legacy path…") |
| **pfx** | `docs/reports/baseline-parity-postfx.md` (§1 table, §2, §3) |
| **win** | `docs/reports/baseline-parity-windows.md` (§1 table rows 1-14, §2, §3) |
| **veh** | `docs/reports/baseline-parity-vehicle.md` (§ "Table" rows #1-#35, § "Is the legacy PS2 path…") |

Source lines outside those tables are marked `[src]` and were read in this lane; they are
supporting evidence only (file:line), not new parity claims.

Line-reference note: the `Ours` column in §1 keeps the report snapshot line numbers, so
each divergence can be matched to the report row. The gate register in §2 was re-checked
against the current tree at 2026-12-23 and cites the current function/line where the tree
has moved ahead of the report; when the tree already contains a partial fix, the gate entry
says so and keeps the legacyFaithful predicate as the invariant.

---

## 0. Headline

**Divergence count: 81 non-EXACT rows across the five reports.**

| Report | non-EXACT rows | of which get a `legacyFaithful` gate | no gate |
|---|---:|---:|---:|
| ped | 8 (6 DIFFERS + 2 EQUIVALENT-additive) | 8 | 0 |
| bld | 19 DIFFERS | 19 | 0 |
| pfx | 25 (9 DIFFERS + 16 MISSING) | 25 | 0 |
| win | 12 (7 DIFFERS + 1 addition + 4 EQUIVALENT) | 10 | 2 (rows 1, 10) |
| veh | 17 (10 DIFFERS + 7 MISSING) | 14 | 3 (#3, #22, #31) |
| **Total** | **81** | **76** | **5** |

Breakdown of the 81: **51 DIFFERS + 23 MISSING + 1 addition + 6 EQUIVALENT-additive**.
Gated (76): 48 DIFFERS + 23 MISSING + 1 addition + 4 EQUIVALENT-additive. No gate (5):
three vehicle DIFFERS rows that are dead code or compiler-side, and two windows
EQUIVALENT rows whose output already matches vanilla.

**Master switch** (see §1 and §2.0):
- `config->legacyFaithful` (new `int`, default 0) read from `[SkyGfx] legacyFaithful`.
- On `legacyFaithful=1`, `readIniFile` (`src/core/main_config.cpp:887-2470`) overrides the
  effective config in memory only: non-PBR pipeline, `colorFilter=PC`, `usePCTimecyc=1`,
  `rgb1Mult=rgb2Mult=1`, `waterParallaxEnable=0`, classic radiosity, all mod-only effects
  off, and all ped/building/vehicle/window **visual** superset levers off. Window hook
  installation and pointer/flag bookkeeping stay on (`rwFixesEnable=1`,
  `pointLightSpriteFix=1`; §4). It never rewrites the user's INI.
- Gates are `if (legacy_faithful())` at the owning file/function; the helper reads the
  effective config (`static inline bool legacy_faithful()`). No gate changes a value outside
  the `legacyFaithful=1` branch.

The per-report harness configs used for acceptance are in §3; the shared precondition for
all acceptance runs is the postfx harness from `pfx §3:136-140`:
`pipeline=PS2` (non-PBR) + `colorFilter=PC` + `usePCTimecyc=1` + `rgb1Mult=rgb2Mult=1` +
`waterParallaxEnable=0` + `radiosity=PS2` + extra effects off.

---

## 1. Divergence register (every non-vanilla row, by report)

Columns: what vanilla does → what ours does → what `legacyFaithful` must skip. Each row's
verdict and citations are the report's. Gate IDs (`P1`, `B1`, `F1`, `W1`, `V1`) are local
to this plan; report row numbers are named in the citations or in parentheses.

### 1.1 Ped (`ped`)

| # | Technique | Vanilla truth | Ours | `legacyFaithful` must skip |
|---|---|---|---|---|
| P1 | Span open/close — DIFFERS (added scope) | None. `RpClumpRender` 0x749B20 is a bare atomic loop, no save/restore (`ped §0 V2`); 0x7491C0 is stateless (`ped §0 V1`) | `chars_pedSpanOpen/Close/Ensure` `chars_contract.cpp:468-536`; clump wrapper `chars_render.cpp:766-786` over 9 `E8 -> 0x749B20` sites (761-764); per-atomic fallback 617-619, 723-728; 0x7491C0 chain 742-749, install 823-849 (`ped §1` "Span open/close") | Skip the span entirely; every wrap site runs the original clump/atomic callback unmodified, no span marker, no per-atomic fallback |
| P2 | Entry/exit contract — DIFFERS (superset) | Only player `ALPHAREF` save / set 1 / restore (0x5E7687-0x5E796B; `ped §0 V3`) | `chars_PedEntryContract` `chars_contract.cpp:302-398`; `chars_PedExitContract` 410-462; second owner `main_ped.cpp:279-311, 487-507` (`ped §1` "Entry/exit contract") | Skip both contract owners; cull/alpha/depth canonicalisation never runs; the game's own player `ALPHAREF` pair is untouched |
| P3 | Opaque capture/enforce/restore — DIFFERS (added) | None at ped scope; per-material alpha state is RW's (`ped §0 V6`) | Capture `chars_contract.cpp:104-161`; diverged 163-177; enforce 183-230; restore 232-262; call sites 327-328, 396-397, 443-456 (`ped §1`) | Skip capture, enforce and restore (no per-material pinning, no ALPHATEST/GE@1 or test-off blend override) |
| P4 | Depth/z hand-back — EQUIVALENT (canonical) / sticky caveat | None at ped scope; `CPed::Render` / `CEntity::Render` touch no Z state (`ped §0 V3-V4`) | `ZState_Save` `chars_contract.cpp:312-313`; 3-layer ZWRITE guard 349-357; desync 365-369; forces 373-374; exit restore/sticky 426-437; `zstate.h:1-79` (`ped §1`) | Skip `ZState_Save`, the device-only ZWRITE/Z force, and the sticky exit (426-437); leave Z state inherited. The device-only sticky exit is the cross-layer divergence the row calls out |
| P5 | Dual-pass legs — DIFFERS (added second draw) | None; one `RxPipelineExecute` per atomic (`ped §0 V1`) | Gate `chars_render.cpp:671-685`; legs 690-716; leg writers `chars_contract.cpp:77-97`; fallback owner `main_ped.cpp:423-471` (`ped §1`) | Skip the second leg and the `hasAlpha` gate entirely (force dual pass off in the override block too) |
| P6 | Stage-0 resync — EQUIVALENT (bind preserved, invariant repaired) | Per-material bind 0x761065 via 0x7FDE70 against one texture cache (`ped §0 V6-V7`) | Pre-draw `chars_PedStage0Resync` `chars_texture.cpp:43-237`, called `chars_render.cpp:709/713/718`; span hand-back `chars_texture.cpp:247-289` (exit 460-461); per-material repair `skinNodeHook.cpp:202-272`, installed `main_scene.cpp:386` (`ped §1`) | Skip the added repair: pre-draw resync, span hand-back, per-material repair and the SkinNode hook install; the vanilla per-material bind still runs |
| P7 | Ambient owner — DIFFERS (deliberate value change) | `CPed::SetupLighting` 0x553F00 → `CRenderer::SetupLightingForEntity` 0x553E40 → `SetLightColoursForPedsCarsAndObjects` 0x735D90 sets `pAmbient`; ped/car/object ambient shared (`ped §0 V5`) | `chars_PedAmbientEnter` `chars_ambient.cpp:178-271`; `Leave` 273-283; frame cache 23-68; calls `chars_contract.cpp:484-486, 505-507`; fallback `main_ped.cpp:413-421, 482-485` (`ped §1`) | Skip the `pAmbient` replacement (and its "at least vanilla" raise, `chars_ambient.cpp:234-240`); `pAmbient` stays the value the game's lighting chain set |
| P8 | SSS blur — DIFFERS (added post-process) | None; `CPed::Render` ends after clump/weapon/jetpack draws (`ped §0 V3`, `[INF]` no SA ped post-pass) | `chars_drawSSSBlur` `chars_render.cpp:161-525` (frame boundary 168-184, state contract 289-317, restore 503-524); call sites `postfx.cpp:6355, 6483` (`ped §1`) | Skip the whole blur/composite post-pass (no depth read, no camera-raster swap, no added ambient) |

### 1.2 Building (`bld §Technique parity`)

| # | Technique | Vanilla truth | Ours | `legacyFaithful` must skip |
|---|---|---|---|---|
| B1 | Instance callback / vertex format — DIFFERS | Stock RW D3D9 all-in-one instance CB left in place (0x5D6750 re-sets the CB it already had); stock body recon `defaultFuncs.cpp:125-327` | `DNInstance_PS2` `buildingPipe.cpp:3998-4220`, registered 4246; 5-attribute declaration + default fills (`bld`) | Skip our instance CB; stock RW CB runs |
| B2 | Render callback dispatch — DIFFERS | One CB per pipe: 0x5D6480 (DN), 0x5D77D0 (CB) | `Switch` `buildingPipe.cpp:3764-3875`, dispatch 3825-3839; opts on `gRenderingSpheremap` then `config->buildingPipe` (`bld`) | Skip `Switch`; vanilla CBs drive the pipes |
| B3 | Lighting / not-lit policy — DIFFERS | Reads `D3DRS_LIGHTING`; `notLit = !lighting && !(flags & rpGEOMETRYPRELIT)`; notLit ⇒ stage0 SELECTARG2/TFACTOR 0xFF000000 (exe 0x5D649F-0x5D6501) | `D3DRS_LIGHTING` never read; `flags & rpGEOMETRYLIGHT` selects matCol/surfProps vs white (`buildingPipe.cpp:2005-2016, 3222-3246`; `bld`) | Skip the shader-side lit/not-lit split; vanilla FFP lit/not-lit path runs |
| B4 | Env reflection application — DIFFERS | Stage 1 inside the same draw: COLOROP=MULTIPLYADD, ARG0=CURRENT, ARG1=TEXTURE, ARG2=DIFFUSE, TCI_CAMERASPACENORMAL\|1 (exe 0x5D6627-0x5D668B) | PS2 second additive draw ONE/ONE, ALWAYS alpha test, ZWRITE off, FOGCOLOR 0 (`buildingPipe.cpp:1770-1874`, bind 1794-1800, state 1802-1823, restore 1829-1873); Xbox PS env 2019-2031; PBR c47 3266-3336 | Skip the extra additive re-draw; vanilla single-draw stage-1 MULTIPLYADD runs |
| B5 | Blend factors / render-state shield — DIFFERS | Vanilla CB never writes SRCBLEND/DESTBLEND; no shield exists | `Switch` `buildingPipe.cpp:3774-3824`: `pipeEnterCullMode`, `pipeEnterAlphaMode`, ZWRITE forced TRUE (all 3 layers), `pipeForceAlphaBlock` 3823; restore 3848-3863; `pipeForceAlphaBlock` 1159-1312 pins ALPHAFUNC/REF, SRCALPHA/INVSRCALPHA, ADD, ALPHATESTENABLE=TRUE, separate-alpha off, COLORWRITEENABLE all + 12 raw device states | Skip the entire entry shield, the alpha-block pin and the exit hand-back; building draws inherit the caller's state like vanilla |
| B6 | Alpha-test policy — DIFFERS | Vanilla uses whatever the material/pipeline left; CB writes none | PBR per-mesh TAC policy `buildingPipe.cpp:3607-3663` (OPAQUE ⇒ ALWAYS; CUTOUT ⇒ keep cutout else GREATER@0x60), restore 3711-3729; TreeAlpha ref push `bldEnvelopeEnter` 1356/1368 | Skip the per-mesh test override and the TreeAlpha ref bracket |
| B7 | Material colour + surface props — DIFFERS | Lit path calls `RwD3D9SetSurfaceProperties(&surfaceProps, &color, flags)` (exe 0x5D66DC); hands `RwSurfaceProperties{ambient, specular, diffuse}` to RW's lighting VS | `pipeUploadMatCol` `pipeline_lights.cpp:71-83` → VS c19; `buildingPipe_uploadSurfProps` `bld_material.cpp:390-400` → VS c20; `RwD3D9SetSurfaceProperties` only in dead `defaultFuncs.cpp:107` | Skip both shader uploads; vanilla `RwD3D9SetSurfaceProperties` runs (with the real `.x/.y/.z` layout) |
| B8 | Direct-light upload — DIFFERS | FFP/D3D lights set by RW (`RwD3D9SetLight`); the building CB uploads no light constants | `pipeUploadLightColorForce/Direction` VS c5-c18 `buildingPipe.cpp:1564-1565, 2970-2971`; PS c5-c18 2996-3001; legacy VS c5-c18 dead | Skip the direct-light uploads |
| B9 | Day/night (DN) interpolation — DIFFERS | CPU lerp of prelit in `NVCPipelineProcess` 0x5D6850: `lerp(DayColors, NightColors, clamp(DNBalance))`; balance from `CCustomBuildingRenderer::UpdateDayNightBalanceParam` 0x5D7F80 | `Patch<uint8>(0x5D7200, 0xC3)` disables `PreRenderUpdate` (`buildingPipe.cpp:4292`); `setDnParams` 503-528 uploads c30=1-b, c31=b; VS computes Day·c30 + Night·c31; COLOR0=night, COLOR1=day (4175-4186) | Skip the one-byte patch (vanilla PreRenderUpdate/CPU lerp runs, prelit array is mutated as vanilla does) and skip the c30/c31/day-night channel split |
| B10 | Ambient term — DIFFERS | Global/D3D ambient via `SetSurfaceProperties`; no per-CB constant | `buildingAmbient` `buildingPipe.cpp:413-437`, floored `bldUploadAmbient` `bld_material.cpp:461-465` (0.02-luminance additive floor 439-453), uploaded VS c4 (1626-1627, 2002-2003, 2180-2181, 3219) | Skip our ambient chain and the 0.02 floor; vanilla ambient runs |
| B11 | Wind sway — DIFFERS | No wind in the building CB | Wind VS per mesh 1685-1689, per atomic 1973-1977, CPU tilt 1534-1535, 2915-2916; `setWindParams` 530-544 | Skip wind (gate + force `treeWind=0`) |
| B12 | Dual pass — DIFFERS | One draw per mesh | `D3D9RenderDual(config->dualPassBuilding, …)` 1747, 2072, 3681; Sphere plain 2201 | Skip dual pass (gate + force `dualPassBuilding=0`) |
| B13 | Tag render branch — DIFFERS | No tag branch in the CB; tag materials use the game's tag pipeline (global 0xA9AD78), replaced by us at `main.cpp:695` | `TagRenderCB` `buildingPipe.cpp:548-583`; call sites 1734, 2059, 3359 | Skip our tag callback replacement and the branch; vanilla tag pipeline runs |
| B14 | Sphere pass — DIFFERS | No separate sphere pass in the building CB | `Sphere` CB `buildingPipe.cpp:2089-2207` (`sphereBuildingVS` + `simpleFogPS`), runs for any configured pipe when `gRenderingSpheremap` 3825-3826 | Skip the bespoke sphere pass; spheremap goes through the vanilla pipe |
| B15 | IV shader swap — DIFFERS (mod-only) | No IV building shaders in SA | `gtaivBuildingVS/PS` `buildingPipe.cpp:1520-1525, 1664-1693` | Skip the IV swap |
| B16 | IBL capture (s3) — DIFFERS (mod-only) | No IBL in SA building rendering | `pipeEnsureIBLBuffer` 2879; raw `SetTexture(3)` 3105-3116; sampler bracket 3090-3114, 3756; `skyRefl` feeds c47 3322-3324 | Skip IBL buffer, raw s3 bind and sampler bracket |
| B17 | PBR BRDF constants c22/c23 — DIFFERS (mod-only) | No counterpart | `pipeUploadPBR` `buildingPipe.cpp:3351-3352` (dedupe 3345-3355) | Skip the c22/c23 upload |
| B18 | Forward+ clustered lights — DIFFERS (mod-only) | No counterpart | PS2 gated 1578-1579; PBR 3152-3153; Xbox none | Skip Forward+ |
| B19 | Terrain splat PS — DIFFERS (mod-only) | No counterpart | `buildingPipe_terrainSplatPS` `bld_variants.cpp:57-93`, called 3395-3398 | Skip terrain splat |

Note: `bld §"Is the legacy path…"` states the pipe creators are replaced unconditionally
(`hookBuildingPipe` 4286-4300). For B1-B19 the primary gate is therefore **one** condition
at that install site (see §2.3), with the per-row gates kept as defence in depth for the
fallback pipeline.

### 1.3 PostFX / water (`pfx §1`)

| # | Technique | Vanilla truth | Ours | `legacyFaithful` must skip |
|---|---|---|---|---|
| F1 | Colour-filter input colours — DIFFERS | `Render` 0x7046E0 passes timecyc colours untouched (`PostEffects.cpp:924-951`) | PS2→PC conversion `postfx.cpp:6169-6281` (alpha/2 6204-6205; SoftCompress + x0.5 + alpha doubling 6209-6271); `rgb1Mult/rgb2Mult` 6274-6280 | Skip the conversion and multipliers; rgb1/rgb2 arrive at the PC filter verbatim |
| F2 | Colour filter — PS2 variant — DIFFERS | None in this exe (only 0x703650) | `ColourFilter_PS2` `postfx.cpp:3453`, dispatched 5931-5934 | Skip the PS2 variant (dispatch falls through to PC) |
| F3 | Colour filter — Mobile variant — DIFFERS | None | `ColourFilter_Mobile` `postfx.cpp:3364`, dispatched 5936-5940 | Skip the Mobile variant |
| F4 | Colour filter — III/VC/VCS variants — DIFFERS | None in this exe | `cfPassIII` 5942-5945, `cfPassVC` 5947-5950; table 5980-5990; `ColourFilter_Generic` 2714-2755 manual blend block | Skip III/VC/VCS dispatch entries |
| F5 | Colour filter — GTAIV — MISSING (no filter) | No such filter | `cfPassGTAIV` 5960-5978 bypasses the filter (5967-5972) | Skip the bypass; route to the vanilla PC filter |
| F6 | Colour filter — Modern + tonemap — MISSING (new) | SA is LDR; only the additive two-pass filter (`PostEffects.cpp:858-886`) | `cfPassModern` 5952-5958 → `ColourFilter_Modern` 2758 (grading + `TonemapPass`); forced for PBR 6372-6373, `main_config.cpp:957, 1445-1453` | Skip Modern/tonemap; never auto-force MODERN when legacyFaithful |
| F7 | Radiosity — shader path — DIFFERS | `CPostEffects::Radiosity` 0x702080 fixed-function, body not reversed (`PostEffects.cpp:889-891`) | `Radiosity_shader` 2173-2426; selected when `config->radiosity==1` 2496-2498 (INI default, `main_config.cpp:1474-1479`) | Skip the shader path; classic (`RadiosityBody` 2435 / classic branch 2501-2694) is the only branch |
| F8 | Radiosity — VCS trails — MISSING (new) | None | `Radiosity_VCS` 1731, init 1621, `Blur_VCS` 1908; dispatched 2474-2479 | Skip VCS trails (bound 256x128 trails buffer never created) |
| F9 | Film grain — MISSING (new) | Only vanilla `Grain` | `DrawFilmGrain` 5542-5575, gated `grainIntensity>0` 5549; default 0 (`main_config.cpp:2082`) | Skip the extra grain pass (never stacks on vanilla `Grain`) |
| F10 | Motion blur — MISSING (new) | None; SpeedFX is different (`PostEffects.cpp:845`) | `DrawMotionBlur` `postfx_temporal.cpp:605`, called `postfx.cpp:6467`; preset-seeded (`main_config.cpp:1557`), fresh INI 0 (2225) | Skip motion blur |
| F11 | Height fog — MISSING (new) | Only radial cloud-quad fog and timecycle distance fog | `DrawHeightFog` 10803-11050, gated `heightFogEnable` 10807; default off (`main_config.cpp:1675`) | Skip height fog |
| F12 | God rays / sun shafts — MISSING (new) | None in SA postfx | `DrawGodRays` 11051, `DrawSunShafts` 5255; defaults off (`main_config.cpp:1685, 2074`) | Skip both |
| F13 | SSAO — MISSING (new) | None | `DrawSSAO_Overhaul` 7766, dispatched 6116-6121; preset default; fresh INI off (`main_config.cpp:2216`) | Skip SSAO (no depth hub created for it) |
| F14 | SMAA — MISSING (new) | None | `DrawSMAA` 9968, called from `DrawFinalEffects` 6546; default off (`main_config.cpp:2224`) | Skip SMAA |
| F15 | FXAA3 — MISSING (new) | None | `DrawFXAA3` 5580-5620, slot 6560-6565; default off (`main_config.cpp:2081`) | Skip FXAA3 |
| F16 | Bloom — MISSING (new) | None | `DrawBloom` 5405; default off (`main_config.cpp:2066`) | Skip bloom (no own render targets) |
| F17 | Depth of field — MISSING (new) | None | `DrawDOF` 5322-5393; default off (`main_config.cpp:2053`) | Skip DOF |
| F18 | Chromatic aberration — MISSING (new) | None | `DrawChromaticAberration` 5507; default 0 (`main_config.cpp:2085`) | Skip chromatic aberration |
| F19 | Normal buffer — MISSING (new) | None | `DrawNormalBufferToTexture` 8827; gated `normalBufferEnable` 6095-6098 | Skip normal buffer |
| F20 | Water surface rendering — DIFFERS | `CWaterLevel::RenderWater` 0x6EF650 (`WaterLevel.cpp:801-804`); two layers per poly; textures waterclear256/seabd32/waterwake (`WaterLevel.cpp:151-166`) | Hook `main_scene.cpp:1255-1300` → `waterPipe_setRenderState` `waterPipe.cpp:321-516`, `WaterSetDrawState` `water_upload.cpp:215`, styles `waterPipe.cpp:56-92`, profiles `water_profile.cpp:14-106`; default ON (`waterParallaxEnable=1`, `main_config.cpp:1786`) | Skip the water hook/interception; vanilla `RenderWater` 0x6EF650 runs the two-layer draw with vanilla textures |
| F21 | Water wave field — DIFFERS | `CalculateWavesOnlyForCoordinate` 0x6E6EF0: 3 sine waves (5000/3500/3000 ms), normal derivatives, `colorMult = max(glare,0)*0.65+0.27` (`WaterLevel.cpp:664-723`) | `Water_VS` Gerstner `water_upload.cpp:307-323`; static scrolling detail normals `water_profile.cpp` | Skip our wave/normal field; vanilla wave function and `colorMult/glare` modulation run |
| F22 | Water colour / alpha — DIFFERS | `GetWaterColorForRendering`: `real *= 0.577`, `alpha = WaterLayerAlpha[layer]` (`WaterLevel.cpp:223-231`) | Timecycle colour `water_upload.cpp:390-423` (`tc.water*0.65+0.27`, shallow lift, luma floors) | Skip the timecycle colour/alpha path; vanilla vertex colours carry 0.577 + per-layer alpha |
| F23 | Water textures — DIFFERS | waterclear256, seabd32, waterwake from particle.txd (`WaterLevel.cpp:151-166`) | Procedural detail normal `water_resources.cpp:319`, foam 425; scene/depth copies 222, 205 | Skip procedural detail/foam binds and scene/depth copies; vanilla rasters are what the draw samples |
| F24 | Water styles / quality tiers — MISSING (new) | One style, no tiers | `waterStyle` Xbox/IV/V/GTA5 `waterPipe.cpp:56-92`, `water_profile.cpp:61-106`; `waterQuality` 0-3 `waterPipe.cpp:353-358`; defaults Xbox/3 (`main_config.cpp:1812-1819`) | Skip style/quality selection; no profile table drives a live draw |
| F25 | Water body classification — MISSING (new) | None | `WbClassifyFlush` `water_body.cpp:452-474`, gate `waterPipe.cpp:477`; rewrites the game's vertex Im3D normal lane before the draw | Skip classification; never mutate the game's vertex buffer — the code's own invariant is "only on a flush our shader will consume" (`waterPipe.cpp:460-467`) |

### 1.4 Windows / stencil / corona / sprite (`win §1`)

| # | Technique | Vanilla truth | Ours | `legacyFaithful` must skip |
|---|---|---|---|---|
| W1 | CCoronas window — entry — **EQUIVALENT** | `0x6FAEF6-0x6FAF32` sets ZWRITE=0, FOG=1, SRC=ONE, DST=ONE, ZTEST=1 (`Coronas.cpp:190-201`); also lists VERTEXALPHA the exe does not set (`win` row 1) | `corona_window.cpp:494-577`; capture 49-108; BLENDOP pinned ADD 536-537; additive pair forced only when broken 538-565 | **No gate** — net entry state matches vanilla. (Pinning BLENDOP=ADD is a normalisation vanilla never writes; report rates it harmless.) |
| W2 | CCoronas window — exit — DIFFERS (deliberate) | **Leaks**: no restore; ends `jmp 0x70CF20` at `0x6FB621` (`Coronas.cpp:357-360` "Renderstates not restored?") | `corona_window.cpp:601-647`: canonical normal-alpha blend, depth contract, alpha-test/raw capture replay 210-242; frame-boundary close 402-477 | Skip the canonical restore/replay at exit and at frame close; let vanilla's additive ONE/ONE, ZWRITE off, fog on leak. **Keep** the flag expiry/bookkeeping (§4) |
| W3 | CCoronas per-corona z-test / `coronaZtest` — **EXACT** default | ZTEST toggled only when `m_bCheckObstacles` changes; unconditional ZTEST=TRUE at `0x6FB17C` (`Coronas.cpp:239-252`) | `corona_window.cpp:529-530`; default `coronaZtest=-1` (`main_config.cpp:1531`); NOPs `0x6FB17C` only when 0 (`main_config.cpp` corona patch, around 60-80; report snapshot had `main.cpp:336-351`) | No divergence when `-1`; override block pins `coronaZtest=-1` and gates the patch helper so the NOP path can never run under legacyFaithful |
| W4 | CPointLights body — entry — EQUIVALENT (superset) | `0x7002E7-0x700343` sets CULL=0, ZWRITE=0, ZTEST=1, FOG=1, SRC=ONE, DST=ONE, texture(1); does **not** write ALPHABLENDENABLE, ZENABLE, ZFUNC, ALPHAFUNC/REF, SEPARATEALPHA, COLORWRITE | `coronaShield.cpp:211-425`; body block 289-371 applies `SP_AdditiveGlow` blend + ZWRITE + depth contract (`coronaForceDepthTest`) | Skip the superset pins (ALPHABLENDENABLE, ZENABLE/ZFUNC=TRUE/LESSEQUAL canonicalisation); leave inherited values that vanilla leaves |
| W5 | CPointLights body — exit — DIFFERS (deliberate) | **Leaks**: none; `0x700BC3-0x700BCD` pops and `jmp 0x70CF20` | `coronaShield.cpp:393-416` `__finally` replay of pre-body snapshot; capture 234-346 | Skip the snapshot replay; vanilla's CULL=0/ZWRITE=0/ONE/ONE/fog-on leak stands |
| W6 | Point-light glow colour — DIFFERS (glow), **EXACT** (cone) | Vanilla passes `ftol(X), ftol(X*col2), ftol(X*col1), ftol(X*col0)` straight into a ONE/ONE blend at 0x700817 / 0x700B6B; no premultiply | Glow wrapper `main_lights.cpp:129-250` (registry index 154-174, colour `mult*color+add` 176-206, additive premultiply 218-223); cone is receipt-only `corona_draw.cpp:493-591`, plus per-site depth policy 205-215, 226-260 | Skip glow recompute/premultiply (pass vanilla ftol values through); skip the cone's added depth-contract repair |
| W7 | Sprite flush — the draw — **EXACT** | `0x70CF20`; `CSprite::FlushSpriteBuffer` (`Sprite.cpp:48-70`) | `spriteFlushShield.cpp:190-332`; original draw forwarded verbatim 315-322 | **No gate** — draw content is untouched |
| W8 | Sprite flush — state capture/replay + window resync — DIFFERS (additive) | No restore; flush only restores the ZTEST bit it toggled (`Sprite.cpp:53-67`) | Capture/replay `spriteflush_state.cpp:42-484`; consensus `spriteflush_consensus.cpp:57-151`; window-close canonical resync `spriteFlushShield.cpp:124-185`; depth accounting `spriteWindow.cpp:35-106` | Skip capture, replay, consensus and canonical resync; flush draw runs with no state writes of ours |
| W9 | Stencil volume pass — state block — EQUIVALENT (volume count) | `0x7113B0-0x7116D8`; **ZFUNC never written**; leaves COLORWRITE default ALL, blend ZERO/ONE | `shadowContract.cpp:1078-1182`; capture then `SP_ShadowVolume` apply 1119-1128; profile `state_profiles.cpp:105-144`; restore 1175-1179; contract OFF by default (`win §3`) | Force contract off under legacyFaithful (even if INI enables it) and gate `SP_ShadowVolume` apply: skip ZFUNC=LESSEQUAL, COLORWRITE=NONE, blend disable; vanilla inherited state and two draws run |
| W10 | Stencil composite draw — **EXACT** default / EQUIVALENT (guard) | Composite `0x711519-0x71161c`; mask/writemask stay 0xFFFFFFFF from the volume setup | `DrawRect_hook` `shadowContract.cpp:888-1007` clamps MASK to `mask & writemask`, clamps REF into mask, skips FUNC=NEVER, two-sided off composite | **No gate** — no-op with vanilla mask/ref (W9 keeps contract off) |
| W11 | Static shadow decal pass — DIFFERS (canonicalisation) | `0x708300` entry: ZWRITE=0, ZTEST=1, VERTEXALPHA=1, FOG=0, ALPHATESTFUNCTIONREF=0, TEXTUREFILTER=LINEAR; ZFUNC/ALPHAFUNC/ALPHATESTENABLE/CULL/SEPARATEALPHA never touched (`Shadows.cpp:557-646`) | `shadowContract.cpp:620-625` + 609-615; `ShadowStatic_ExitState` 456-461; `SP_ShadowDecal` `state_profiles.cpp:68-92`; restore 592-595 | Skip ZFUNC=ALWAYS / alpha-test off / CULL NONE pin over inherited state; vanilla inherited state and exit re-assert run |
| W12 | Stored shadow decal pass — DIFFERS | `0x70A960` entry: ZWRITE=narestate, ZTEST=1, VERTEXALPHA=1, FOG=0, TEXTUREADDRESS=CLAMP, CULL=NONE, ALPHATESTFUNCTIONREF=0, TEXTUREFILTER=LINEAR; exit VERTEXALPHA0, ZWRITE1, ZTEST1, TEXTUREADDRESS WRAP, CULL BACK | `shadowContract.cpp:628-630` plain capture/apply/restore (no exit re-assert, reason 446-455); restore 592-595 | Skip the capture/apply/restore block; vanilla pass and its explicit exit run |
| W13 | Z-state force/restore module — **n/a addition** (MISSING in vanilla) | No game-side z-state contract; postfx leaves ZFUNC=ALWAYS in the RW driver cache (`shadows-master.md:78-80`, `postfx.cpp:4375`) | `zstate.cpp:35-145` (`ZState_Save` reads device; `ZState_Force` pins on device diff via `pipeL3Set`; `ZState_Restore` writes only through `pipeL3Set`); callers e.g. `coronaShield.cpp:299`, `corona_window.cpp:169/192/284` | Skip `ZState_Force`/`ZState_Restore` (and their callers via W2/W4/W5); no device-only pin/restore left to create an L1/L2 split |
| W14 | Interior sun bracket — DIFFERS (override) | `CTimeCycle::Update` derives basis from `m_VectorToSun[m_CurrentStoredValue]` (`TimeCycle.cpp:477-480`); `CShadows::CalcPedShadowValues` (`Shadows.cpp:301-319`); arrays at `TimeCycle.h:114-121` (`m_VectorToSun` 0xB7CA50, basis 0xB79E50-0xB79FD0) | `interior_shadows.cpp:295-354` enter (save 16 sun entries + 6 basis arrays, write near-vertical sun), 356-386 leave; formula 206-223; `kVerticalSun` 123-129; always on (`menu_settings.cpp:604`, `s_enabled=true` 131-133) | Skip the bracket: no save/write/restore of `m_VectorToSun`/basis arrays; vanilla outdoor sun values stay live indoors |

### 1.5 Vehicle (`veh §Table`)

| # | Technique | Vanilla truth | Ours | `legacyFaithful` must skip |
|---|---|---|---|---|
| V1 | Ambient light upload — DIFFERS | `AmbientSaturated * surfaceProps.ambient` (`CustomCarEnvMapPipeline.cpp:478-480`); PS2-ref uploads `pAmbient->color` (`vehiclePipe.cpp:348`) | `uploadLights` `vehicle_specular.cpp:23-57` uploads timecycle ambient with a PBR floor and 0.55 shelter dampening | Skip timecycle ambient + floor + dampening; upload the game ambient (`pAmbient->color` / vanilla product) |
| V2 | Direct (sun) light upload — DIFFERS | `uploadLightCol` gates on `rpLIGHTLIGHTATOMICS` (`PS2-ref vehiclePipe.cpp:336-343`) | `pipeUploadLightColorForce(pDirect, REG_directCol)` `vehicle_specular.cpp:47`; flag ignored (`pipeline_lights.cpp:34-40`) | Skip the force; respect the atomics flag (same value when flag set, no light when it is not) |
| V3 | Car paint / material colour — DIFFERS | Special marker colours are drawn **black**: 8 markers (`CustomCarEnvMapPipeline.cpp:440-449`, mirrored `defaultFuncs.cpp:513-519`) | `vehPaintSubstitute` `vehicle_specular.cpp:135-159` replaces markers with carcols colour; table `veh_shaders.cpp:298-307`; globals 0xB4E3F0/0xB4E480 (`vehicle_specular.cpp:96-97`) | Skip substitution; paint-panel markers resolve to black as vanilla |
| V4 | FX state restore — DIFFERS | PS2-ref `vehiclePipe.cpp:528-532` restores fog/zwrite/src/dst/alphafunc | `vehiclePipe_fxAdditiveBlend` / restore `vehicle_state.cpp:451-532`; `D3DRS_ALPHATESTENABLE` always restored to TRUE (505-512, 529) | Skip the hard-coded ALPHATESTENABLE=TRUE hand-back; capture/restore the entry value (or leave untouched) |
| V5 | Legacy constant register map — DIFFERS | PS2-ref `REG_eye`=c35 overlapping `REG_specmat` c35-c37 (`vehiclePipe.cpp:4-24`) | `vehicle_state.h:25-50`: `REG_eye`=c36, `REG_eyeSpec`=c44, `REG_envtexmat`=c40 | **No gate** — CPU/HLSL/CSO contract; bypassed by forcing `vehiclePipe=PC` (frozen IV CSOs cannot be rebuilt, `vehiclePipe.cpp:312-320`) |
| V6 | GTA IV vehicle look — DIFFERS | IV paint `mul r0.xyz, r0, c66` (`gta_vehicle_paint1PS2.asm:177`) | IV branch `vehiclePipe.cpp:291-294, 306-564`; PBR VS + frozen IV PS pairing 350-418; code itself says not IV parity (399-405) | Skip; master dispatch forces `vehiclePipe=PC` |
| V7 | Xbox FFP path — MISSING (vs reference) | No PC SA counterpart; ref `skygfx_original/src/vehiclePipe.cpp:766-940` | `vehiclePipe.cpp:871-1156`; material `vehicle_specular.cpp:255-300`; ambient floored 0.35 + shelter damp (943-978) | Skip via master dispatch (never entered) |
| V8 | Leeds / LCS / VCS path — MISSING | No SA counterpart; ref `skygfx_original/src/vehiclePipe.cpp:941-1080` | `vehiclePipe.cpp:1157-1352` (restores saved state 1277-1325) | Skip via master dispatch |
| V9 | Mobile path — MISSING | No PC counterpart; ref `skygfx_original/src/vehiclePipe.cpp:1081-1237` | `vehiclePipe.cpp:1353-1536`; env PS constants moved c30→c1 (1498-1503) | Skip via master dispatch |
| V10 | Neo path — MISSING | No SA counterpart | Dispatch `vehiclePipe.cpp:3600-3614`; `neoCarpipe.cpp` | Skip via master dispatch |
| V11 | Custom Env shader path — MISSING | No counterpart | `vehiclePipe.cpp:3311-3584` (`envCarVS/PS`) | Skip via master dispatch |
| V12 | PBR/Modern vehicle path — MISSING | No counterpart | `vehiclePipe.cpp:1724-3310`; profile `vehicle_env.cpp:547-848` | Skip via master dispatch + non-PBR effective pipeline |
| V13 | Glass mesh routing / sorting — DIFFERS | `CVehicleModelInfo::SetAtomicRendererCB` (`VehicleModelInfo.cpp:948-972`): glass if any material alpha != 255 or node name starts `windscreen` → `RenderVehicleHiDetailAlphaCB` | `vehClassifyMesh` `vehicle_glass.cpp:455-594` (texture-name + surface-type + alpha heuristics); lens split 524-552; ghost guard 495-511 | Skip heuristic re-routing; vanilla routing (node name + material alpha) stands |
| V14 | Light sprites / lens tint — MISSING | No vanilla lens shader; light meshes are ordinary `vehiclelights128` materials (`VehicleModelInfo.cpp:1245-1246`) | Lens path `vehiclePipe.cpp:2136-2210`; policy `vehicle_glass.cpp:180-260, 600-668` | Skip via master dispatch |
| V15 | Texture addressing restore — DIFFERS | PS2-ref never restored `rwTEXTUREADDRESSWRAP` (`vehiclePipe.cpp:484, 499`) | `vehiclePipe_restoreTextureAddress` `vehicle_glass.cpp:17-37`, called `vehicle_state.cpp:524` | Skip the sampler-addressing restore; leave sampler addressing as the caller/PS2 path leaves it |
| V16 | Local clone of the PC callback — DIFFERS (dead) | `CustomCarEnvMapPipeline.cpp:206-524` | `defaultFuncs.cpp:369-535` — no caller anywhere (`veh #3`) | **No gate** — dead; keep unwired (do not wire it without a re-diff) |
| V17 | `IsCCPCPipelineAttached` — DIFFERS (dead) | 0x5D5B80 (`CarFXRenderer.cpp:53-55`) | `vehiclePipe.cpp:3757-3763` always false; hook is `#if 0` 3780-3786 | **No gate** — dead; keep `#if 0` |

Note: `veh §"Is the legacy PS2 path a byte-faithful clone?"` is explicit that the only
byte-faithful path today is `vehiclePipe=PC` — it calls the game's own 0x5D9900
(`vehiclePipe.cpp:3591-3593`, `src/rw/gta.cpp:170`). The master vehicle gate is therefore
that dispatch, not a re-implementation.

---

## 2. Gate register, grouped by owning file

Convention: `lf()` = `legacy_faithful()` (the effective-config predicate from §0). All
conditions below are `&& !lf()` on an existing branch or `if (lf()) { … }` at the head of the
function; when `legacyFaithful=0` every gate compiles to the current behaviour. "Bypasses"
names the code path that no longer executes.

### 2.0 Core / config

| File : function (lines) | Condition | Bypasses | Gates |
|---|---|---|---|
| `src/skygfx.h` : `struct Config` (317) | add `int legacyFaithful;` (default 0); add `static inline bool legacy_faithful()` accessor next to the config extern, reading the effective config | — (new field only) | all |
| `src/core/main_config.cpp` : `readIniFile` (887-2470) | after all lever reads, before the INI write-back: read `c->legacyFaithful = readint(cfg.get("SkyGfx", "legacyFaithful", ""), 0)`; if non-zero apply the effective override block below **in memory** | overrides every lever the divergences depend on, so `legacyFaithful=1` wins even over a user INI that enables them; pure visual selectors only — window install/bookkeeping flags are left ON | F1-F25 config side, B11, B12, P5, P7, P8, W3, W9, W14 |
| `src/core/main_config.cpp` : `resetValues()` corona z-test switch (around 68-82, writes `0x6FB17C` when `coronaZtest==0`) | force `coronaZtest=-1` in the effective config before `resetValues()`; additionally wrap the `switch` case 0/1 patches with `if(!lf())` | the PS2 z-test NOP path (W3; `main.cpp` no longer owns this patch) | W3 |

Effective override block (in `readIniFile`, `lf()` true), all values are the strict vanilla
selection from the reports:
- `pipeline` → non-PBR (`PIPELINE_PS2`) — `pfx §3:116-122`, `pfx §3:136-138`;
  `vehiclePipe` → `CAR_PC` — `veh §"Is the legacy PS2 path…"`.
- `colorFilter` → `PC`; `usePCTimecyc` → `1`; `rgb1Mult = rgb2Mult = 1` (F1-F6; `pfx §1`
  "Colour-filter input colours", `pfx §3:136-138`).
- `radiosity` → classic/PS2 (`F7`; `pfx §3:136-140`); `vcsTrails` → off (F8).
- Water: `waterParallaxEnable = 0`, `waterBodyClassify = 0` (`F20`, `F25`; `pfx §1`
  "Water surface rendering"/"Water body classification", `pfx §3:136-140`); `waterStyle`/
  `waterQuality`/`waterUseTimecycle` are inert once the water hook is skipped.
- Mod-only effects off: `grainIntensity = 0` (F9), motion blur off (F10), `heightFogEnable=0`
  (F11), god rays/sun shafts off (F12), SSAO off (F13), SMAA off (F14), FXAA3 off (F15),
  bloom off (F16), DOF off (F17), chromatic aberration 0 (F18), `normalBufferEnable=0`
  (F19); force the EXACT defaults that must not be swapped: `grainFilter=PC`, `grainEnable=1`,
  `nightVision=PC`, `infraredVision=PC` (`pfx §1` Grain / Night vision / Infrared rows,
  `pfx §3:124-130`).
- Ped: `sssPostProcessEnable=0`, `sssEnable=0`, `skinEnhanceEnable=0`, `dualPassPed=0`,
  `dualPassGlobal=0`, `pedOpaqueContract=0`, `pedTexResync=0`, `pedAlphaTestEnable=0`,
  `pedCullMode=-1` (`ped §3` default-levers paragraph; P5-P8).
- Building: `treeWind=0`, `dualPassBuilding=0` (B11, B12).
- Windows: `coronaZtest=-1` (W3; `win §1` row 3), `shadowContractEnable=0`,
  `shadowMode=1` (W9; `win §3:78-80`), `coronaBlendShield=0`, `spriteStateShield=0`,
  `spriteFlushShield=0`, `effectsAlphaBlock=0` (W2, W4-W6, W8 state pins). **Do not zero
  `rwFixesEnable` or `pointLightSpriteFix`**: they gate hook installation/window extension
  (`coronaShield.cpp:792`, `spriteFlushShield.cpp:374`, `main.cpp:718,809`), which own the
  window-flag/camera-validity bookkeeping kept by §4. Keep both at their installed values;
  the W-gates in §2.4 suppress only state capture/replay/pins and colour recomputation.
  Interior bracket off via `InteriorShadows_SetEnabled(false)` (W14; `interior_shadows.cpp:186`;
  no INI key, `menu_settings.cpp:604`).

| File : function (lines) | Condition | Bypasses | Gates |
|---|---|---|---|
| `src/core/main.cpp` : hook installs | `:690` guard the `0xA9AD78` tag-callback write with `if (!lf())`; keep the postfx/grain/nightvision/point-light hooks installed (they forward to the exe defaults / are gated below); **keep** `FrustumTestSphere_Guard`/`FrustumTestBox_Guard`/`PSSetCameraConstantD_Guard` installs at `:635-637` and `CoronaWindow_InstallHooks()` at `:809` | our tag callback replacement (B13); no gate on the crash guards (§4) | B13 |
| `src/core/main_scene.cpp` : `CWaterLevel__RenderAndEmptyRenderBuffer_hook` (starts 1255) | **never bare-return** (it owns the draw). Preferred: skip the four installs in `main_hooks.cpp:549-552`; if the hook is still reached under `lf()`, call `CWaterLevel__RenderAndEmptyRenderBuffer()` (the vanilla body) and return | `waterPipe_setRenderState` path, `WaterSetDrawState`, our VS/PS water shading and all water copies; vanilla 0x6EF650 runs and empties the buffer (F20-F25) | F20-F25 |
| `src/core/main_scene.cpp` : SkinNode hook install (386) | `if (!lf())` around the install call | `SkinNode_InstallHook` + per-material repair (P6) | P6 |
| `src/core/main_hooks.cpp` : water flush sites (549-552) | `if (!lf())` around the four `InterceptCall(&CWaterLevel__RenderAndEmptyRenderBuffer, CWaterLevel__RenderAndEmptyRenderBuffer_hook, ...)` calls; when skipped, the game's original function is called directly by the game | flush interception for our water pipe (F20) | F20 |
| `src/core/main.cpp` : ped callback install (around 627; `InjectHook(0x7491C0, myDefaultCallback)`) and `src/entities/chars_render.cpp` : `chars_InstallPedContract` (starts 837) / `chars_InstallClumpSpanHooks` (starts 802) | `if (!lf())` around the `0x7491C0` hook install; `if (lf()) return;` at both chars install heads, and `chars_init()`'s contract install skips | our base ped callback and the chars chaining — vanilla `AtomicDefaultRenderCallBack` at 0x7491C0 remains the only callback; the second owner cannot be re-chained after a device reset | P1, P2, P5, P7 |
| `src/core/main_ped.cpp` : `myDefaultCallback` fallback owner | **Do not** put a bare `if (lf()) return;` at the callback head (it owns the draw and would draw nothing). Primary gate is the skipped install above. If a foreign re-hook ever re-installs it under `lf()`, add `&& !lf()` to its added blocks only (entry contract, ZWRITE/alpha repair, ambient override, stage-0 resync, dual-pass legs), so the rest of the callback still draws | the second owner's entry/exit, ambient, dual-pass fallback (`ped §1` "Entry/exit contract" risk) | P2, P5, P7 |

### 2.1 Ped (`src/entities/chars_*`, `skinNodeHook`)

| File : function (lines) | Condition | Bypasses | Gates |
|---|---|---|---|
| `src/entities/chars_render.cpp` : `chars_clumpRenderSpan` (starts 780), `chars_InstallClumpSpanHooks` (starts 802), `chars_InstallPedContract` (starts 837), `chars_pedHookCb` (around 752) | `if (lf()) return;` at both install heads (and skip `chars_init`'s contract-install call); if a wrapper is somehow reached, call `s_origClumpRender` / `s_prevDefaultCb` directly, skip per-atomic fallback/span ensure | span open/close, span balance, nested-clump re-scope (`ped §1` "Span open/close") | P1 |
| `src/entities/chars_contract.cpp` : `chars_pedSpanOpen/Close/Ensure` (468-536) | `if (lf()) return;` | span bookkeeping (belt-and-braces for P1) | P1 |
| `src/entities/chars_contract.cpp` : `chars_PedEntryContract` (302-398), `chars_PedExitContract` (410-462) | `if (lf()) return;` at both heads; call-site guards 327-328, 396-397, 443-456 (`&& !lf()`) | cull/alpha/depth canonicalisation, opaque capture/enforce/restore, Z hand-back, sticky policy, ambient calls | P2, P3, P4, P7 |
| `src/entities/chars_contract.cpp` : opaque helpers (104-262) and Z block (312-313, 349-357, 365-369, 373-374, 426-437); leg writers (77-97); ambient call sites (484-486, 505-507) | `if (lf()) return;` / `&& !lf()` at each block | opaque pinning of ALPHATESTENABLE/GE@1 and blend override (P3); `ZState_Save`/force/sticky (P4); dual-pass zwrite writers (P5); ambient owner calls (P7) | P3, P4, P5, P7 |
| `src/entities/chars_ambient.cpp` : `chars_PedAmbientEnter` (starts 227), `chars_PedAmbientLeave` (starts 336) | `if (lf()) return;` | pAmbient replacement + frame cache write (P7) | P7 |
| `src/entities/chars_texture.cpp` : `chars_PedStage0Resync` (starts 84), span hand-back, exit call | `if (lf()) return;` at each head | pre-draw texture-cache resync and hand-back repair (P6) | P6 |
| `src/render/skinNodeHook.cpp` : hook body `SkinNode_RepairStage0` (starts 207) + install path (`SkinNode_InstallHook` starts 305) | install is guarded at `main_scene.cpp:386`; additionally `if (lf()) return false;` at the install entry | white-pin per-material repair and private-data walk (P6) | P6 |
| `src/entities/chars_render.cpp` : dual-pass gate, legs, stage-0 resync call sites (709/713/718) | `&& !lf()` on the gate; skip the second leg; `&& !lf()` on the resync calls | second pipeline execute (P5); pre-draw resync call (P6) | P5, P6 |
| `src/entities/chars_render.cpp` : `chars_drawSSSBlur` (starts 161) + `postfx.cpp` call sites (6386, 6514) | `if (lf()) return;` at 161; `&& !lf()` at 6386 and 6514 | SSS post-process (frame boundary, camera-raster swap, state contract, restore) | P8 |

Acceptance precondition for P1-P8: `legacyFaithful=1` with the shared postfx harness INI
and ped levers at defaults and flipped to `0` (`ped §3` default-levers paragraph); the
frame/hash and the traced call sequence must be identical in both cases and equal to
vanilla — the report's "there is no configuration in which the ped path is vanilla"
(`ped §3:64`) becomes false.

### 2.2 PostFX / water (`src/render/postfx*.cpp`, `water*`)

| File : function (lines) | Condition | Bypasses | Gates |
|---|---|---|---|
| `src/render/postfx.cpp` : colour-filter input block (6200-6312) | `if (lf())` skip the PS2→PC conversion, SoftCompress/x0.5/alpha-doubling and `rgb1Mult`/`rgb2Mult` multipliers; leave `rgb1`, `rgb2`, `rgb1pc`, `rgb2pc` as the untouched timecyc values | PS2→PC conversion, SoftCompress/x0.5/alpha doubling, rgb mults (F1) | F1 |
| `src/render/postfx.cpp` : colour-filter dispatch (`FindColourFilterDesc` at the dispatch around 6424-6435; table 6010-6019) | in `ColourFilter_switch`, when `lf()` call `cfPassVanillaPC(cfCtx)` directly and skip the table dispatch; extra gates on `cfPassPS2`/`cfPassMobile`/`cfPassIII`/`cfPassVC`/`cfPassModern`/`cfPassGTAIV` (5957-6019) as defence | PS2/Mobile/III/VC/VCS/Modern/GTAIV filter variants, incl. GTAIV's no-filter bypass; `ColourFilter_Generic` manual blend block | F2-F6 |
| `src/render/postfx.cpp` : PBR→MODERN force (around 6408) | `&& !lf()` around the force; effective config already has non-PBR pipeline + `colorFilter=PC` | automatic `colorFilter=MODERN` for PBR | F6 |
| `src/render/postfx.cpp` : radiosity selection (2496-2498) and dispatch (2474-2479) | `&& !lf()` on the shader-path selection so the classic `RadiosityBody` branch (2435, 2501-2694) runs; `&& !lf()` on the VCS-trails dispatch | `Radiosity_shader` 2173-2426 (incl. SSAO-depth AO gate 2275-2298); `Radiosity_VCS` 1731 / `Blur_VCS` 1908 | F7, F8 |
| `src/render/postfx.cpp` : effect call sites and gates | `&& !lf()` at `DrawFilmGrain` call (bypass 6380, main 6475); `DrawMotionBlur` call (6498); `DrawHeightFog` call (6504, body 10834); `DrawGodRays` call (6508, body 11082) and `DrawSunShafts` call (6333, body 5286); SSAO dispatch (6148); `DrawSMAA` call (6577, body 9999); FXAA slot (6595, body 5611); `DrawBloom` call (6337, body 5436); `DrawDOF` call (6334, body 5353); `DrawChromaticAberration` call (bypass 6378, main 6473, body 5538); normal-buffer gate (6128, body 8858) | every MISSING mod-only effect | F9-F19 |
| `src/render/postfx_temporal.cpp` : `DrawMotionBlur` (starts 605) | `if (lf()) return;` (defence in depth; call site already gated) | motion-blur body reading `g_ssaoDepthTex` | F10 |
| `src/render/waterPipe.cpp` : `waterPipe_setRenderState` (starts 343), quality tier (377-380), body gate (499), shader selection (58-78) | `if (lf()) return;` at 343 head; `&& !lf()` at 377, 499, and in `waterPipe_pixelShader`/style selection | whole replacement shading path even if another caller invokes it; body classification trigger | F20-F25 |
| `src/render/water_upload.cpp` : `WaterSetDrawState` (starts 246), wave/colour upload inside it | call site already unreachable under F20; add `if (lf()) return;` at 246 head | our water uniforms, Gerstner VS selection, timecycle colour/alpha | F21-F23 |
| `src/render/water_body.cpp` : `WbClassifyFlush` (starts 465) | `if (lf()) return false;` | rewrite of the game's vertex Im3D normal lane | F25 |
| `src/render/water_profile.cpp` / `water_resources.cpp` | no gate needed (unreachable under F20); keep the static_assert pins intact (`pfx §1` "Water styles / quality tiers") | procedural detail/foam textures and profile tables never feed a live draw | F23, F24 |

### 2.3 Building (`src/render/buildingPipe.cpp`, `bld_*`, `pipeline_lights`)

| File : function (lines) | Condition | Bypasses | Gates |
|---|---|---|---|
| `src/render/buildingPipe.cpp` : `hookBuildingPipe` (starts 4287) | `if (lf()) return;` at the **head**, before the `0x53C15E` intercept, replacing `0x5D7100`/`0x5D7D90`/`0x5D7F40`, and before `Patch<uint8>(0x5D7200, 0xC3)` (4292) | our pipeline creators (4226-4255), `Switch` registration, `DNInstance_PS2` registration (4246), stock CBs run (0x5D6750/0x5D7AA0 build; 0x5D6480/0x5D77D0 render); vanilla `PreRenderUpdate`/CPU DN lerp runs (`bld §"Is the legacy path…"`) | B1-B4, B9, and makes B5-B8/B10-B19 unreachable |
| `src/render/buildingPipe.cpp` : `CCustomBuildingDNPipeline__CustomPipeRenderCB_Switch` (starts 3764) | `if (lf())` forward to the vanilla CB for the pipe (0x5D6480 DN / 0x5D77D0 CB) and return — defence if the Switch is reached from any retained registration | dispatch on `gRenderingSpheremap`/`config->buildingPipe`, shield, variant shaders | B2, B14 |
| `src/render/buildingPipe.cpp` : shield block in `Switch` (around 3774-3824), restore, `pipeForceAlphaBlock` (starts 1160) | `if (lf())` skip; `if (lf()) return;` in `pipeForceAlphaBlock` | cull/alpha enter, ZWRITE force all layers, ALPHAFUNC/REF + blend + ALPHATESTENABLE pin, 12 raw device pins, exit hand-back | B5 |
| `src/render/buildingPipe.cpp` : TAC policy in `CCustomBuildingDNPipeline__CustomPipeRenderCB_PBR` (around 3607-3663, restore 3711-3729), `bldEnvelopeEnter` ref push (starts 1348; 1356/1368) | `&& !lf()` | per-mesh OPAQUE/CUTOUT test override and TreeAlpha ref bracket | B6 |
| `src/render/buildingPipe.cpp` : direct-light uploads (`pipeUploadLightColorForcePS` 1564, `pipeUploadLightColorForce` 2970, `pipeUploadLightColorForcePS` 2996) | `&& !lf()` | VS/PS c5-c18 light uploads | B8 |
| `src/render/buildingPipe.cpp` : `setDnParams` (starts 504) + DN channel setup (4175-4186) | `if (lf()) return;` / `&& !lf()` | c30/c31 day-night upload and COLOR0/COLOR1 split | B9 |
| `src/render/buildingPipe.cpp` : `buildingAmbient` (363; assigned 437) + ambient uploads in callbacks (`bldUploadAmbient()` 1626, 2002, 2180, 3049) | `if (lf()) return;` / `&& !lf()` | our ambient chain (0.02 floor lives in `bld_material.cpp`) and VS c4 uploads | B10 |
| `src/render/buildingPipe.cpp` : wind sites (1686, 1975, 1534, 2915), `setWindParams` (starts 531) | `&& !lf()` / `if (lf()) return;` | wind VS/animation and CPU tilt | B11 |
| `src/render/buildingPipe.cpp` : `D3D9RenderDual` call sites (1747, 2072, 3681) | `&& !lf()` | building dual pass | B12 |
| `src/render/buildingPipe.cpp` : `TagRenderCB` (starts 549) + call sites (1734, 2059, 3359) | `&& !lf()` / `if (lf()) return;` | our tag branch | B13 |
| `src/render/buildingPipe.cpp` : `Sphere` CB (starts 2089) + sphere branch in `Switch` | `&& !lf()` / `if (lf())` route to vanilla pipe | bespoke sphere pass | B14 |
| `src/render/buildingPipe.cpp` : IV swap (1520-1525, 1664-1693) | `&& !lf()` | `gtaivBuildingVS/PS` selection | B15 |
| `src/render/buildingPipe.cpp` : IBL (`pipeEnsureIBLBuffer` 2879, sampler/raw s3 around 3090-3116, 3756, c47 `skyRefl` 3322-3324) | `&& !lf()` | IBL buffer, raw `SetTexture(3)`, sampler bracket, c47 `skyRefl` | B16 |
| `src/render/buildingPipe.cpp` : `pipeUploadPBR` (3351-3352; dedupe 3345-3355) | `if (lf()) return;` | c22/c23 PBR upload | B17 |
| `src/render/buildingPipe.cpp` : Forward+ (1578-1579, 3152-3153) | `&& !lf()` | PS2/PBR Forward+ clustered-light call | B18 |
| `src/render/buildingPipe.cpp` : terrain splat call (3395-3398); `bld_variants.cpp` : `buildingPipe_terrainSplatPS` (starts 58) | `&& !lf()` / `if (lf()) return;` | terrain splat PS | B19 |
| `src/render/bld_material.cpp` : `buildingPipe_uploadSurfProps` (starts 482); ambient floor (`bldAmbientBelowFloor` 562), `bldUploadAmbient` (starts 554) | `if (lf()) return;` / `&& !lf()` | packed surfProps → VS c20 (the `.x/.y/.z` re-pack) and the 0.02 luminance ambient floor | B7, B10 |
| `src/render/pipeline_lights.cpp` : `pipeUploadMatCol` (starts 187) | `if (lf()) return;` | shader-side matCol upload (vanilla `RwD3D9SetSurfaceProperties` is the authority; only dead `defaultFuncs.cpp:107` calls it today) | B7 |

### 2.4 Windows / stencil / corona / sprite (`corona_*`, `sprite*`, `shadowContract`, `zstate`, `interior_shadows`)

| File : function (lines) | Condition | Bypasses | Gates |
|---|---|---|---|
| `src/render/corona_window.cpp` : `CCoronas__Render_blendprobe_hook` (starts 494; entry pin block 511-577, exit restore loop 620-622), `CoronaWindow_Close` (starts 403; family restore loop 441-443) | `if (lf())` skip the entry capture/pins and the `restoreExit`/`restoreClose` loops; **still run** `CoronaWindow_Open`, `g_coronaBodyDone`/flag clears, camera-validity checks and `coronaWindowCameraRestore` (starts 346) + `SpriteWindow_FrameClose` (§4) | canonical normal-alpha blend, depth contract, alpha-test/raw replay, blend-op pin | W2 |
| `src/render/coronaShield.cpp` : `CPointLights__Render_shield_hook` body block (starts 212; pin block around 289-371) | `if(d3d9device && (!config || config->coronaBlendShield) && !lf())` so the whole pin block is skipped; vanilla's own 0x7002E7 block writes stand; keep `CoronaWindow_Open`/`SpriteWindow_Open` bookkeeping (265-286) | superset entry canonicalisation (ALPHABLENDENABLE, ZENABLE/ZFUNC=TRUE/LESSEQUAL, depth contract) | W4 |
| `src/render/coronaShield.cpp` : `CPointLights__Render_shield_hook` `__finally` replay (around 393-416), snapshot capture | `if(!lf())` around the `pre` snapshot capture and the exit replay; keep body-scoped flags cleared as today | pre-body state replay (`ZState_Restore`, blend/depth/alpha replay) | W5 |
| `src/core/main_lights.cpp` : `CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect` (starts 129) | `if (lf()) { if (orig) orig(x, y, z, a4, a5, r, g, b, f, a10, a11, alpha); return; }` — forward the original `ftol` colour/intensity verbatim | registry index/colour recompute (154-206) and additive premultiply (218-223) | W6 |
| `src/render/corona_draw.cpp` : cone depth policy (`coronaForceDepthTest` call around 178; helper in `corona_state.cpp:155`) | `if (lf()) return;` in the policy helper; the cone draw stays receipt-only | added depth-contract repair around the cone | W6 |
| `src/render/spriteFlushShield.cpp` : `SpriteFlushIndexedDraw_hook` (starts 190), `PostFxFlush_701FE9_hook` (starts 338), `spriteWindowCloseResync` (starts 125); `spriteflush_state.cpp`, `spriteflush_consensus.cpp`, `spriteWindow.cpp` | `if(!lf())` around `spriteFlushReapplyConsensus` (309), `spriteFlushEntryDepthContract` (314), `SpriteFlushShield_Capture/Close` (319-327) and both `PostFxFlush` capture/close pairs; `spriteFlushShield=0` already skips the canonical push in `spriteWindowCloseResync` (147-148); keep the `SpriteWindow_Close`/flag clears before that return | sprite-flush state capture/replay, consensus repair, post-batch canonical resync, depth contract | W8 |
| `src/render/shadowContract.cpp` : `ShadowContract_RunEx` (starts 530), `ShadowContract_Run` (600), stencil-pass span (around 1170-1286) | `if (lf()) return;` at `ShadowContract_RunEx` head and in the stencil-pass wrapper (defence even if `shadowContractEnable=1` is set adversarially) | `SP_ShadowVolume` profile (ZFUNC=LESSEQUAL, COLORWRITE=NONE, blend off), `SP_ShadowDecal` apply, capture/restore | W9, W11, W12 |
| `src/render/shadowContract.cpp` : static/stored hooks (`ShadowStatic_hook`/`ShadowStored_hook`, install at 1560; `ShadowStatic_ExitState` 457) | `if (lf())` call the original pass through with no `RunEx` wrapper; no `ShadowStatic_ExitState` override | `SP_ShadowDecal` ZFUNC=ALWAYS/alpha-off/CULL NONE pin, stored-pass capture/apply/restore, pre-pass hand-back instead of vanilla exit | W11, W12 |
| `src/render/zstate.cpp` : `ZState_Save` (starts 36), `ZState_Force` (50), `ZState_Restore` (86), `ZState_ForceDepthTest` (156) | `if (lf()) return;` at save/force/restore/depth-test heads (belt-and-braces; callers already gated under W2/W4/W5/W8) | device-only Z pins/restores through `pipeL3Set` | W13 |
| `src/render/interior_shadows.cpp` : `InteriorShadows_FrameEnter` (starts 333), `InteriorShadows_FrameLeave` (starts 407), `InteriorShadows_SetEnabled` (186) | `if (lf()) return;` at enter/leave; do not enable the bracket when `lf()`; `main_scene.cpp:312/490` calls already gated | save/write/restore of `m_VectorToSun` (0xB7CA50) and the six basis arrays (0xB79E50-0xB79FD0) | W14 |

### 2.5 Vehicle (`vehiclePipe`, `vehicle_specular`, `vehicle_state`, `vehicle_glass`, `pipeline_lights`)

| File : function (lines) | Condition | Bypasses | Gates |
|---|---|---|---|
| `src/render/vehiclePipe.cpp` : `vehiclePipe_switchDispatch` (starts 3599) / `CCustomCarEnvMapPipeline__CustomPipeRenderCB_Switch` (starts 3674); `setVehiclePipeCB` (starts 3747) | `if (lf())` call `CCustomCarEnvMapPipeline__CustomPipeRenderCB_exe` (`vehiclePipe.cpp` CAR_PC branch = `EAXJMP(0x5D9900)`, `src/rw/gta.cpp:170`) for every atomic; stronger option: skip the `InjectHook(0x5D9FE9, setVehiclePipeCB)` install in `hookVehiclePipe` (starts 3787) so the game's own `CreatePipe` keeps 0x5D9900 directly | CAR_MODERN/PBR (1724-3310), IV (291-294/306-564), custom Env (3311-3584), Neo (3600-3614), Xbox (871-1156), Leeds/VCS (1157-1352), Mobile (1353-1536), PS2 env/spec path, and the Switch shield | V6-V12, V14 (and V1-V4, V15 become unreachable) |
| `src/render/vehicle_specular.cpp` : `uploadLights` (starts 81) | `if (lf())` upload the game ambient (`pAmbient ? pAmbient->color : black`), skip `GetTimecycleAmbientPBR`, PBR floor and 0.55 shelter dampening; keep the atomics-gated direct light | timecycle ambient, floor, shelter dampening | V1 |
| `src/render/vehicle_specular.cpp` : `uploadLightCol`/`uploadLights` (81-114), `pipeline_lights.cpp` force variants, `vehiclePipe.cpp` `pipeUploadLightColorForcePS` (2035, 3007, 3472) | report snapshot had a forced sun; current `uploadLights` already uses flag-gated `pipeUploadLightColor` (resolves V2) — keep that and gate every `pipeUploadLightColorForcePS` call site with `&& !lf()` | any forced sun ignoring `rpLIGHTLIGHTATOMICS` | V2 |
| `src/render/vehicle_specular.cpp` : `vehPaintSubstitute` (starts 212) | `if (lf()) return;` (no substitution; paint-panel markers stay black) | carcols paint substitution on the 8 markers | V3 |
| `src/render/vehicle_state.cpp` : `vehiclePipe_fxAdditiveBlend` (starts 461; restore around 505-539) | report snapshot had hard-coded `ALPHATESTENABLE=TRUE`; current tree already restores `state->alphatestenable` (the exact cb-entry value). Keep that restore and add `&& !lf()` only to the added sampler-addressing restore call (534) / any forced TRUE write reachable on the legacy path | old hard-coded `ALPHATESTENABLE=TRUE` hand-back; sampler-addressing restore | V4, V15 |
| `src/render/vehicle_glass.cpp` : `vehClassifyMesh` (starts 495), lens split/ghost guard; call site `vehiclePipe.cpp:2120` | unreachable under the master dispatch (`CAR_PC`). If a custom callback remains reachable, gate its `vehClassifyMesh` call with `if(!lf())` so it falls through to the vanilla callback; do **not** return a zeroed `VehMeshClass` from the function | texture/surface heuristic re-routing and lens split | V13 |
| `src/render/vehicle_glass.cpp` : `vehiclePipe_restoreTextureAddress` (starts 17); `vehicle_state.cpp:534` call | `if (lf()) return;` / `&& !lf()` | sampler-addressing restore to the entry snapshot | V15 |

---

## 3. Five-step order (highest risk first) with per-step acceptance

Ordering rule: descending risk = blast radius × uncertainty from each report's "five
techniques most at risk" sections. Steps 1-3 use the shared postfx harness INI *by hand*
(`pfx §3:136-140`) because Step 4 is what makes it implicit; each test therefore compares
"vanilla exe" vs "`legacyFaithful=1` + harness INI" and asserts **frame/state equality**,
and additionally that flipping the feature's old levers changes nothing.

Per-report parity harness configs used by the acceptance tests:

| Report | Harness config for that report's acceptance | Source / note |
|---|---|---|
| **ped** | `legacyFaithful=1` + shared postfx harness; run once with ped levers at shipped defaults and once with `sssPostProcessEnable=0, sssEnable=0, skinEnhanceEnable=0, dualPassPed=0, dualPassGlobal=0, pedOpaqueContract=0, pedTexResync=0, pedAlphaTestEnable=0, pedCullMode=-1` | `ped §3` default-levers paragraph and `ped §3:64` ("no configuration in which the ped path is vanilla"). The report gives no explicit INI harness; this is the minimal config the acceptance test uses. |
| **building** | `legacyFaithful=1` + shared postfx harness; adversarial pass with `treeWind=1`, `dualPassBuilding=1`, `explicitBuildingPipe` set (must be invariant) | `bld §"Technique parity"` rows Wind/Dual pass, and `bld §"Is the legacy path…"` (creators replaced unconditionally). No explicit harness in the report; this config exercises all 19 DIFFERS rows. |
| **postfx** | `pipeline=PS2` (or any non-PBR) + `colorFilter=PC` + `usePCTimecyc=1` + `rgb1Mult=rgb2Mult=1` + `waterParallaxEnable=0` + `radiosity=PS2` + extra effects off | `pfx §3:136-140` (the only report with an explicit harness; under `legacyFaithful=1` the override block must make this the effective default INI). |
| **windows** | shipped defaults `rwFixesEnable=1, coronaBlendShield=1, spriteStateShield=1, spriteFlushShield=1, effectsAlphaBlock=1, pointLightSpriteFix=1, coronaZtest=-1, shadowContractEnable=0, shadowMode=1` + interior bracket always on; adversarial pass with every shield lever `0` and `shadowContractEnable=1` | `win §3:78-82` (shipped defaults) and `win §1` row 3. Under `legacyFaithful=1` the adversarial run must match the shipped-default run frame-for-frame. |
| **vehicle** | `vehiclePipe=PC`; run once with default INI + `legacyFaithful=1` (override forces PC) and once with explicit `vehiclePipe=PC`; optional fallback probe of the PS2 path with row levers | `veh §"Is the legacy PS2 path a byte-faithful clone?"`:120-122 ("the only path that qualifies today is `vehiclePipe=PC`"). |

### Step 1 — Ped superset (risk: critical)

Why first: the whole ped contract rides on span balance/coverage over 9 `RpClumpRender`
sites, nested clumps closing/re-opening, detached atomics, and the SEH abort path
(`ped §2` #3, `ped §1` "Span open/close"); the ambient owner rewrites a global with a known
self-feed (`ped §2` #4, `ped §1` "Ambient owner"); dual pass is a full second pipeline
execute with a heuristic gate (`ped §2` #1). Every ped draw is affected.
Files: `chars_render.cpp`, `chars_contract.cpp`, `chars_ambient.cpp`, `chars_texture.cpp`,
`skinNodeHook.cpp`, `main_ped.cpp`, `main_scene.cpp:386`, `postfx.cpp:6355/6483`.
Gates: P1-P8 (all of §2.1).
**Acceptance test:** harness INI + `legacyFaithful=1`; run once with ped levers at shipped
defaults and once with `sssPostProcessEnable=0, sssEnable=0, skinEnhanceEnable=0,
dualPassPed=0, dualPassGlobal=0, pedOpaqueContract=0, pedTexResync=0,
pedAlphaTestEnable=0, pedCullMode=-1` (`ped §3` default-levers paragraph). Require:
(i) identical frame hash in both runs and against vanilla; (ii) trace shows `RpClumpRender`
0x749B20 / `AtomicDefaultRenderCallBack` 0x7491C0 entered with untouched state and no
`chars_pedSpan*` entries; (iii) `pAmbient` at ped draw equals the value written by
`SetLightColoursForPedsCarsAndObjects` 0x735D90 (`ped §0 V5`), not `GetTimecycleAmbientPBR`;
(iv) no SSS pass in the postfx log; (v) no per-material white-pin log; (vi) the second
owner (`main_ped.cpp`) produces the same trace as the primary owner. White-ped captures
must disappear; if they persist, a leak remains outside ped.

### Step 2 — Building pipe + state shield (risk: critical)

Why second: both pipe creators are replaced unconditionally, the `Switch` is the only
registered CB, and the shield (`pipeForceAlphaBlock` + ZWRITE force + enter/exit) is the
only thing keeping the device canonical — a missed restore leaks into every later pass
(`bld §"Is the legacy path…"`, `bld §"five techniques"` #1-#2). The DN CPU lerp is
disabled by a one-byte patch (`bld §"five techniques"` #4).
Files: `buildingPipe.cpp`, `bld_material.cpp`, `bld_variants.cpp`, `pipeline_lights.cpp`,
`main.cpp:695`, `main_config.cpp`.
Gates: B1-B19 (§2.3).
**Acceptance test:** harness INI + `legacyFaithful=1` (also with `treeWind=1`,
`dualPassBuilding=1`, `explicitBuildingPipe` set — must be invariant). Require:
(i) frame hash equal to vanilla, and independent of those levers; (ii) `[ShadowState]`
in/out delta (`bld §"five techniques"` #2: "the only instrument that would catch it") is
empty at every building CB entry, matching vanilla; (iii) trace shows vanilla pipeline
creators 0x5D6750/0x5D7AA0 and CBs 0x5D6480/0x5D77D0 with the stock instance CB (no
`DNInstance_PS2`), same node/fragment/ids 0x53F20098/0x53F2009C (`bld §"Technique parity"`
"Pipeline construction"); (iv) byte at `0x5D7200` is unmodified and `PreRenderUpdate`
0x5D6850 runs (prelit array mutated); (v) no `pipeUploadPBR` c22/c23 or IBL s3 bind logs.

### Step 3 — Windows / stencil / corona / sprite + interior sun (risk: high)

Why third: producer-window exits race the SilentPatch-deferred batch (`win §2` #3,
`win §1` rows 2, 5); the Z module is device-only (`win §2` #4); the interior bracket
overwrites global timecyc arrays every frame while indoors (`win §2` #5, row 14). Two of
these rows are the "black-quad" failure class (`win §1` rows 2/5 risks).
Files: `corona_window.cpp`, `coronaShield.cpp`, `src/core/main_lights.cpp`, `corona_draw.cpp`,
`spriteFlushShield.cpp`, `spriteflush_state.cpp`, `spriteflush_consensus.cpp`,
`spriteWindow.cpp`, `shadowContract.cpp`, `zstate.cpp`, `interior_shadows.cpp`,
`main_config.cpp` (corona z-test patch).
Gates: W2, W4-W6, W8, W9, W11-W14 (§2.4).
**Acceptance test:** harness INI + `legacyFaithful=1`, run once with the window shields at
their shipped defaults (`rwFixesEnable=1, coronaBlendShield=1, spriteStateShield=1,
spriteFlushShield=1, effectsAlphaBlock=1, pointLightSpriteFix=1, coronaZtest=-1,
shadowContractEnable=0, shadowMode=1`; `win §3:78-80`) and again with every visual shield
lever set to `0` (and `shadowContractEnable=1` as the adversarial case). Both runs must be
identical because the override block forces the faithful values while keeping
`rwFixesEnable=1` / `pointLightSpriteFix=1` for window bookkeeping.
Require: (i) frame hash equal to vanilla in every case; (ii) state in/out delta after each
producer equals vanilla's **leak** (no canonical restore at rows 2/5/8); (iii) run with
`[FlushDraw]` during SilentPatch deferral: the deferred batch still draws with additive
ONE/ONE state (`win §2` #3) and no black-quads; (iv) `ZState` never writes on a desynced
entry and no caller invokes it; (v) inside an interior, `m_VectorToSun` 0xB7CA50 and the
six basis arrays 0xB79E50-0xB79FD0 equal their outdoor values (row 14), and the interior
bracket never toggles; (vi) stencil volume state block not applied, COLORWRITE not forced
NONE into the composite (`win §1` row 9 risk).

### Step 4 — Water + PostFX chain (risk: high; also locks the shared harness)

Why fourth: water is a full shading replacement hooked into the game's own flush, ON by
default (`pfx §2` #2, `pfx §1` "Water surface rendering"); the colour filter is exact but
its inputs are pre-converted (`pfx §2` #3); Modern+tonemap is forced for PBR (`pfx §2` #4);
radiosity defaults to the shader path (`pfx §2` #1); water body classification mutates the
game's vertex buffer. Milder than steps 1-3 because most gates route back to the exe's own
functions or switch a pass off.
Files: `postfx.cpp`, `postfx_temporal.cpp`, `waterPipe.cpp`, `water_upload.cpp`,
`water_body.cpp`, `water_profile.cpp`, `water_resources.cpp`, `main_scene.cpp:1255-1300`,
`main_hooks.cpp:549-552`, `main_config.cpp`.
Gates: F1-F25 (§2.2) + the override block in §2.0.
**Acceptance test:** with **default INI** + `legacyFaithful=1` the effective config must
equal the postfx harness from `pfx §3:136-140` (`pipeline=PS2/non-PBR, colorFilter=PC,
usePCTimecyc=1, rgb1Mult=rgb2Mult=1, waterParallaxEnable=0, radiosity=PS2`, extra effects
off) — assert on the config log. Compare frames against `legacyFaithful=0` + that harness
INI: delta 0. Trace requirements: colour filter runs `CPostEffects::ColourFilter` 0x703650
via `cfPassVanillaPC` (5957-5959) with the raw timecyc `rgb1pc`/`rgb2pc` (conversion and
multipliers skipped); classic `RadiosityBody` branch selected (not `Radiosity_shader`);
water 0x6EF650 runs with no `waterPipe_setRenderState` and no `WbClassifyFlush` mutation;
no Modern/Tonemap, no SSAO/SMAA/bloom/DOF/FXAA/god rays/height fog/motion blur/film grain
calls; `grainFilter=PC`, `nightVision=PC`, `infraredVision=PC`, `grainEnable=1`.

### Step 5 — Vehicle (risk: medium)

Why last: the master gate is literally `EAXJMP(0x5D9900)` to the game's own PC callback
(`veh #2`, `veh §"Is the legacy PS2 path…"`), so the safe path adds no logic; the risk sits
in the fallback sub-gates (ambient floor, paint-marker substitution, glass heuristic
routing, ALPHATESTENABLE hand-back) which only matter if a custom pipe remains reachable.
Files: `vehiclePipe.cpp`, `vehicle_specular.cpp`, `vehicle_state.cpp`, `vehicle_glass.cpp`,
`pipeline_lights.cpp`.
Gates: V1-V15 (§2.5); V5/V16/V17 remain ungated by design.
**Acceptance test:** harness INI + `legacyFaithful=1` (default also forces
`vehiclePipe=PC`). Require: (i) every vehicle draw routes through
`CCustomCarEnvMapPipeline__CustomPipeRenderCB_exe` → 0x5D9900 (trace); frame hash equals
vanilla and equals explicit `vehiclePipe=PC` with `legacyFaithful=0`; (ii) if the PS2
entry is exercised manually with `legacyFaithful=1` (fallback check): ambient equals
`pAmbient->color`/vanilla product, paint-panel markers draw black, `rpLIGHTLIGHTATOMICS`
unset ⇒ no direct light, ALPHATESTENABLE restored to its entry value, `rwTEXTUREADDRESSWRAP`
not rewritten, glass routed by node-name/material-alpha (`veh #11, #12, #13, #17, #34`).

Roadmap inline summary: Step 1 ped (critical) → Step 2 building (critical) → Step 3
windows (high) → Step 4 water/postfx (high) → Step 5 vehicle (medium). Total gates: 76.

---

## 4. Divergences that must NOT be skipped even in `legacyFaithful` (crash guards)

These are additions/supersets in the reports whose job is crash containment or state
bookkeeping, not a visual/behaviour change. Gating them off would make the "faithful" mode
less safe than the shipped build, so they stay even when `legacyFaithful=1`.

| Keep | Report cite | Why it must stay |
|---|---|---|
| `RWSRCGLOBAL(curCamera)` guard around `_rwD3D9EnableClippingIfNeeded` (`buildingPipe.cpp:1509, 1944, 2117, 2901`) | `bld §"Technique parity"` "Clipping enable": "Guard is a safety addition (documented NULL-camera fault at 1510)", verdict EQUIVALENT | Removing it lets a NULL camera fault at 0x7FAD4D in the clipping call. Even though the primary building gate sends execution to vanilla callbacks (where this guard does not exist by vanilla design), the guard must remain in every building callback path that can still execute (any retained/explicit pipeline fallback); do not gate these four `if`s |
| `UpdateFrontBuffer` screen-size mismatch guard (`postfx.cpp:1498-1505`) and SEH fence (`postfx.cpp:1463-1474`; coalescing `1509-1517` is not a crash guard) | `pfx §1` "Front-buffer copy": the per-window copy path is EQUIVALENT and "adds a screen-size mismatch guard …, per-window coalescing … and an SEH fence" | The front-buffer copy stays ON in faithful mode (it is the vanilla primitive, `pfx §3:131-132`); the size guard prevents a `pRasterFrontBuffer` (2048x2048) vs camera (1920x1080) mismatch blit and the SEH fence keeps a raster/device fault from killing the frame. Gate neither |
| Window bookkeeping / stuck-flag safety: `CoronaWindow_Open` (`corona_window.cpp:376`), `CoronaWindow_Close` flag clears + `SpriteWindow_FrameClose` (`403-477`), camera-validity checks `s_coronaWinCamValid` / `s_coronaWinSceneCam` (`348-365`) and `coronaWindowCameraRestore` (`345-366`), plus the hook-install flags `rwFixesEnable` (`coronaShield.cpp:792`, `spriteFlushShield.cpp:374`) and `pointLightSpriteFix` (`main.cpp:718`) | `win §1` rows 2, 5, 8 (the exits/close are the DIFFERS rows; report notes the window flags survive because SilentPatch can defer the batch, `win §1` row 2 risk) | W2/W5/W8 skip only the **state restore/replay/pins**; the override block deliberately leaves `rwFixesEnable=1` and `pointLightSpriteFix=1` so the window hooks/extension still install. The flag expiry ("Expires ANY window that never reached a flush — e.g. the previous frame's producer faulted", `corona_window.cpp:371-374`) and the "scene camera must still be the live authority" test (`:338-339`) are pointer/flag guards: without them a faulted or deferred producer leaves the window latched and every later sprite is treated as still inside a corona/point-light window. Keep the flag clears, `SpriteWindow_FrameClose`, and the camera-validity-guarded `coronaWindowCameraRestore`; skip the blend/depth/alpha-test replay and canonical pins only |
| Vehicle pointer/division guards whenever a custom vehicle path is reachable: zero trans-scale guard `vehicle_env.cpp:311-312` (row 7), division/normalize guards `355-358` (row 8), null-frame guard `487-488` (row 9), snapshot-failure default WRAP `vehicle_state.cpp:144-145` (row 34), ghost-car guard `vehicle_glass.cpp:495-511` (row 32) | `veh` rows 7, 8, 9, 34, 32 (risk columns) | `veh §"Is the legacy PS2 path…"` lists "guard branches (null frames, division, normalize)" as part of non-byte-faithfulness; they are crash/sanity guards. Forcing `vehiclePipe=PC` makes them unreachable, but if `legacyFaithful` is ever combined with a retained PS2/IV path, none of these may be gated off — removing them turns a missing frame or failed `Get` into a null deref or a NaN reflection |
| Frame-1 NULL-camera guards `FrustumTestSphere_Guard`, `FrustumTestBox_Guard`, `PSSetCameraConstantD_Guard` (`main_hooks.cpp:30-97`; installed `main.cpp:635-637`) | outside the five reports (`[src]`; comments: "Crash 0x7FAD4D … NULL curCamera on frame 1", "Crash 0x7618F5 … curCamera is NULL before the first RwCameraBeginUpdate") | Not a report divergence, but the same class: they patch the game's own render path to survive a NULL `curCamera`. They must never be hooked behind `legacyFaithful`; `legacyFaithful` skips *our* supersets, not crash fixes to the game's functions |

Also left in place, no gate (no output change): `DrawRect_hook` clamp
(`shadowContract.cpp`, starts 963; `win §1` row 10 "With vanilla's mask=writemask=0xFFFFFFFF
and ref=1 the guard is a no-op") and the shadow-window default (`shadowContractEnable=0`).
Leaving W10's guard on is harmless and keeps the FUNC=NEVER/NULL-mask containment.

---

## 5. File-group summary (gate ownership)

| Group | Files | Gates | Count |
|---|---|---|---:|
| Config / hooks | `skygfx.h`, `main_config.cpp`, `main.cpp`, `main_scene.cpp`, `main_hooks.cpp`, `chars_render.cpp` (install), `main_ped.cpp` | master override; B13, P1/P6 install, F20 install; fallback owner skipped via install; W3 patch | master + 7 sites |
| Ped | `entities/chars_render.cpp`, `entities/chars_contract.cpp`, `entities/chars_ambient.cpp`, `entities/chars_texture.cpp`, `skinNodeHook.cpp` | P1-P8 | 8 |
| Building | `buildingPipe.cpp`, `bld_material.cpp`, `bld_variants.cpp`, `pipeline_lights.cpp` | B1-B19 | 19 |
| PostFX / water | `postfx.cpp`, `postfx_temporal.cpp`, `waterPipe.cpp`, `water_upload.cpp`, `water_body.cpp`, `water_profile.cpp`, `water_resources.cpp` | F1-F25 | 25 |
| Windows / shadows | `corona_window.cpp`, `coronaShield.cpp`, `core/main_lights.cpp`, `corona_draw.cpp`, `spriteFlushShield.cpp`, `spriteflush_state.cpp`, `spriteflush_consensus.cpp`, `spriteWindow.cpp`, `shadowContract.cpp`, `zstate.cpp`, `interior_shadows.cpp` | W2, W4-W6, W8, W9, W11-W14 | 10 |
| Vehicle | `vehiclePipe.cpp`, `vehicle_specular.cpp`, `vehicle_state.cpp`, `vehicle_glass.cpp`, `pipeline_lights.cpp` | V1-V15 | 14 |
| **Total gated** | | | **76** |

Explicitly not gated (5 rows): `V3` dead clone (`veh #3`), `V17` dead `#if 0` hook
(`veh #31`), `V5` register map (bypassed by the vehicle master gate; `veh #22`), `W1`
corona entry EQUIVALENT (`win §1` row 1), `W10` stencil composite EXACT/no-op guard
(`win §1` row 10).

---

Fix type: docs | Duration: 2026-12-23T17:32:55Z–2026-12-23T19:06:04Z | Files: docs/reports/legacy-faithful-plan.md
