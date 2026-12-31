# Lamp artifact & Forward+ findings (living doc)

Status: consolidated 2026-12-20. Living document; supersedes nothing yet, folds the sources below.
Scope: the street-lamp/cone/corona artifact and the Forward+ cluster-light pipeline.

Sources folded:

- `docs/artifacts/grove-lamp-fortify-plan.md` (chain, candidates, probes)
- `docs/artifacts/intro-lights-analysis.md` (33-capture light lane)
- `docs/artifacts/intro-lighting-analysis.md` (same batch, lighting verdicts)
- `docs/artifacts/intro-materials-analysis.md` (same batch, material classes)
- `docs/artifacts/intro-log-attribution.md` (log windows vs captures)
- `docs/plans/dx9-sm30-limits.md` (SM3.0 limits)
- `docs/Forward Plus Rendering.md` (Forward+ reference; `docs/plans/forward-plus-rendering.md` does not exist)

The Forward+ reference doc and the current source disagree (see §5, Q7); the source is treated as authoritative.

---

## 1. Symptom inventory (what the captures show, ranked)

Batch: 33 `gta_sa_*` PNGs, 1920x1080, 2026-12-20 19:24–19:27, build stamp `B 12-20 19:21`.
Ranking from `intro-lights-analysis.md` (frequency × severity, 1 = cosmetic, 5 = unreadable).

| Rank | Symptom | Files | Score | Notes |
|---|---|---|---|---|
| 1 | Night geometry near-black while sprites still draw | 14 | 56 | Lowest FPS frames (33-38) are the worst; black wedges/whole frames |
| 2 | Vehicle light sprite missing or flat (head/tail/lightbar) | 11 | 22 | Cruiser lightbar dead; red dot with no halo; blown yellow-green hood patch |
| 3 | Oversized/undefined glow blob, no fixture, no falloff | 6 | 15 | `BJI7cNgNy1` screen-sized yellow blob; `5TwDYTpc2j` billboard ellipse in sky |
| 3 | Lamp head dark / glow detached from fixture | 6 | 15 | `B1RWFm8dIR` halo centred on pole with no head; `mCrYQfjH1E`, `urgshCWK76`, `5GcgiqryX4`, `UeEAjaV1bg`, `P1wIrtWbxS` |
| 5 | Light cone hard-edged / opaque / wrong colour | 5 | 13 | See cone sub-inventory below |

Cone sub-inventory (the lamp artifact proper):

| Capture | What is on screen | Reads as |
|---|---|---|
| Grove Street lamp (fortify-plan symptom) | Fog cone under a street lamp | Solid yellow cone |
| `xOOFQYe56r` | Row of soft brown downward cones from top edge | Cone batch, soft colour, no falloff control |
| `0ID0I4ITfl`, `41UxR6bPwn` | Brown pyramid cones + oversized ellipse blobs | Cone + glow mixed |
| `d9pJB7ltsX` | Hard-edged white triangular fan on wall, no fixture | Opaque cone quad |
| `qvtvBS82Vz` | Blue/purple opaque cone in doorway dark | Colour saturating wrong |
| `BJI7cNgNy1` | Screen-sized yellow blob mid-frame | Glow blowout, not a cone |

Cross-lane (same batch, from the lighting/materials docs):

- `intro-lighting-analysis.md` ranks #1 "buildings/walls pure black" (CRITICAL, ~14/33) and #2 "night exposure crush" (CRITICAL); #3 vehicle paint corruption, #4 floating brown square quads, #5 black vegetation cut-outs.
- `intro-materials-analysis.md` classes: MT-A black/untextured world 12 files, MT-B opaque sprite quads with wrong texture 10, MT-E near-black environment 9, MT-C vehicle split 7, MT-D streaked foliage 5, MT-F garbled glass 3, MT-G garbled text 4, MT-H UV stretch 3, MT-I flat untextured polygon 2, MT-J wheel 2, MT-K global tint all 33.
- `intro-lights-analysis.md` reference-quality frames: `5GcgiqryX4` (headlights + pool), `YpLpGmfsQ0` (pool shape only), `7JlJLKHThS` (lamps + walls + pools). Everything else is in a defect class.

Log side (`intro-log-attribution.md`, session 19:23:44–19:27:32): no `[CRASH]`, zero WARN/ERROR. Recurring evidence:
`[CoronaShield] additive drift (forced)` ×10 (`src=5 dst=6 blend=0 op=1 zw=0 atest=1 ztest=0->1`), 69 layer-3 alpha
repairs (ALPHAREF ×31, ALPHABLENDENABLE ×12; device ALPHAFUNC `dev=7` NEVER ×9, `dev=5` vs want 7 ×5,
`dev=8` ALWAYS ×1), 29 `[BUILDING] ZWRITE off/desynced on entry`, `[ShadowState] drift` non-zero on 22/66 samples,
`[PBR-Ambient] raw=(0,0,0)` on every 10 s sample with `final=0.202` floor.

---

## 2. Confirmed chain facts (from the fortify plan)

Read from source in `grove-lamp-fortify-plan.md` §1. Line numbers are as cited there; the files were
edited again at 19:52 on 2026-12-20 (see §6), so line numbers are unverified against the current tree.

1. **One batch, one flush.** The cone and the warm glow dot are pushed into the same buffered sprite
   batch and rasterised in one flush. Per-draw state in the CSprite wrapper is irrelevant to final
   pixels except for the **last** draw before `0x70CF20`. Only the flush state is conclusive.
2. **Producer entry.** `CPointLights__Render_shield_hook` (`coronaShield.cpp:414-431`, sites
   `0x53E21D`, `0x53DE6B` → `0x7002D0`) opens a corona window, marks body done, sets
   `g_inPointLightsRender` around the body.
3. **Per-sprite shield.** `coronaDrawRawShield` (`coronaShield.cpp:146-211`) forces
   `ALPHABLENDENABLE=TRUE`, `SRCBLEND=ONE`, `DESTBLEND=ONE`, `ZWRITE=FALSE`, `BLENDOP=ADD`,
   `ALPHAFUNC=GREATEREQUAL`, `ALPHAREF=0`, `SEPALPHA=0`, `COLORWRITE=0xF`. It does **not** touch
   `ALPHATESTENABLE`, `ZENABLE`, `ZFUNC` or texture stages. Gate is `g_inCoronasRender` only (`:150`).
4. **Colour wrapper.** `CSprite__RenderBufferedOneXLUSprite_Rotate_Aspect` (`main.cpp:1586-1609`,
   installed `main.cpp:5619` at `0x700B6B`) reads `mult=[ebp+0x48]`, `idx=esi/32`, `color[]`,
   `fogType`; `fAlpha = f>0 ? f : 0xFF`; `add = (fogType==1?0:16) * fAlpha/255`;
   `r/g/b = saturate(mult*color + add)`; then calls orig `0x70E780`.
5. **Flush/raster.** `spriteFlushShield.cpp:629-658` hooks `0x70CF20` (draw sites
   `0x70CF62/0x70CF9B` → `0x734EA0`); capture `:84-222`, close `:524-531`, resync `:581-624`.
   It captures 11 states + stage 0-7 ops + geometry, draws, replays. `spriteWindowCloseResync`
   clears `g_inCoronasRender` at the first flush after bodyDone and pins canonical normal-alpha
   `SRCALPHA/INVSRCALPHA/ADD zw=1`.
6. **Effects gate.** `effectsForceAlphaBlock` (`main.cpp:2090-2112`) returns early (no canonical
   sweep) while `spriteProducerWindowActive() || g_inCoronasRender`.
7. **Additive profile.** `SP_AdditiveGlow` (`statecontract.cpp:147-152`): blend TRUE, src ONE,
   dst ONE, **ZW FALSE**, ZEN TRUE, ZFUNC LESSEQUAL, AFUNC GREATEREQUAL, AREF 1, ATEST FALSE, op ADD.
8. **Hazard.** `CoronaWindow_Open()` (`coronaShield.cpp:271-276`) clears `g_coronaBodyDone` and
   `g_inCoronasRender`; nesting `CPointLights::Render` inside `CCoronas::Render` would erase the
   outer window snapshot.

Corroboration from the log doc: fact 3's forced additive pair is exactly the logged
`[CoronaShield] additive drift (forced)` line; the device alpha drift (ALWAYS/NEVER) is independent
evidence that alpha state is not stable outside the building-pipe repair.

---

## 3. Ranked candidate causes and the probe that discriminates each

### 3a. Cone/lamp causes (fortify plan §2 numbering kept)

| # | Cause | Mechanism | Where it enters | Discriminating probe → signature |
|---|---|---|---|---|
| 1 | Additive ONE/ONE over non-premultiplied cone texture | Additive ignores source alpha for RGB; a cone whose fade lives in alpha renders full RGB across the quad | `coronaShield.cpp:166-182` | **P2** `[FlushDraw] blend=1 src=2 dst=2` **and** `diffA=[0..255]` yet cone solid; **P4** pre `src=5 dst=6` → post `src=2 dst=2`; bisect `coronaBlendShield=0` softens cone |
| 2 | Vertex-alpha fallback `f==0 → 0xFF` | Cone fades to 0 at rim/tip, fallback makes those vertices fully opaque | `main.cpp:1599` | **P1** `[PtLightCol] fRaw=0 fA=255`; `diffA=[255..255]` |
| 3 | Z accumulation / z-test off | Shield forces ZWRITE=FALSE but never ZTEST; `ZENABLE=0` or `ZFUNC=ALWAYS` adds overlapping quads to saturation | `coronaShield.cpp:183`; inherited at flush | **P2** `zen=0` or `zf=8`, or `zw=1` with many overlaps; saturation only where quads overlap |
| 4 | Texture stage kills alpha | `ALPHAOP=SELECTARG1(TEXTURE)` on a no-alpha cone tex, `ALPHAOP=DISABLE`, or `COLOROP=SELECTARG1` on a solid-yellow tex | authored by GTA, never repaired | **P2** `s0 aop=2 aa1=0`, or `aop=1`, or `cop=1 ca1=0` |
| 5 | Bad `mult` / light index | Raw stack read `mult=[ebp+0x48]`, `idx=esi/32`; garbage drives `pointLightSat` to yellow | `main.cpp:1591-1592,1605-1607` | **P1** `inRange=0`, or `mult` outside ~[0..4], or `col` outside [0..1], `sat=(255,255,<255)` |
| 6 | `RwInt16 f` wrap | `f` is RwInt16 packed into a byte by orig; 256→0, 300→44 | `main.cpp:1599,1608` | **P1** `fRaw=256` or `>255` |
| 7 | Alpha test off / ref 0 | Shield sets AREF=0, AFUNC=GREATEREQUAL, never toggles test | `coronaShield.cpp:193-204` | **P2** `atest=0` (expected 1 for a cutout) or `aref=0` |
| 8 | Window consumed mid-body | First flush inside `CPointLights::Render` closes the window; later cone draws lose the shield while the effects gate still defers | `spriteFlushShield.cpp:583-586` + `coronaShield.cpp:150` | **P3** `[PtLightWin] exit corona=0 pl=1` while **P2** `flush=1` and later draws `shield=0` |

Probes (exact insertion, tags, fields) are specified in the fortify plan §3 (P1 `ptlight_col`,
P2 `flush_draw`, P3 `ptlight_win`, P4 `corona_draw`/`corona_draw_post`, P5 `fx_alpha_gate`) and are
not duplicated here. All use `dbglog_throttle` (2 s).

### 3b. Forward+ causes (added here from `src/render/forwardplus.cpp`)

| # | Cause | Mechanism | Where it enters | Discriminating probe → signature |
|---|---|---|---|---|
| F1 | Per-tile cap drops lights | `FP_LIGHTS_PER_TILE 4` (`:14`), one RGBA8 index texel per tile; matches past 4 are dropped | `CullLightsToTiles` (`:283`), cap at `:411`, `:430` | `forwardPlusDebug=2` stats view, or `[ForwardPlus]` stats log (`:1185`): `tiles_full` / `inst_over` high in the cone region; a light disappears exactly where >4 lights overlap |
| F2 | Collect filters reject real lights | `radius<=0` or RGB sum `<0.001` skipped (`:264-267`); `numLights>32` rejected (`:257`, `MAX_GAME_LIGHTS 32` at `:212`) | `CollectLights` (`:248`) | `[ForwardPlus] collected N lights, gpu=M rawGameCount=R` (`:752-755`): R>N means filtering, R>32 means rejection |
| F3 | `c45` gate closed → 7-light fallback | `SetConstants` writes `c45=(0,0,0,0)` when feature off, atlas missing, grid oversize or buffer half missing (`:790-802`, `:810-816`) | `ForwardPlus_SetConstants` (`:786`) | `[ForwardPlus]` `fp_grid_over` warn (`:699-701`); debug overlay no-op message (`debugmenu_ui.cpp:2517-2518`); bisect `forwardPlusEnable=0` should only remove cluster lights, not change cone blending |
| F4 | Stage-5 sampler/texture leak | s5 is shared; pipe exit hygiene resets stage 5 to WRAP/LINEAR (`:822-826`) and the code re-asserts POINT/CLAMP on first bind per frame | `ForwardPlus_SetConstants` (`:809-846`) | Not logged. Bisect `forwardPlusEnable=0`; capture s5 sampler states at bind (probe to add) |
| F5 | Grid oversized | Screen > `128 tiles × 16 px = 2048 px` disables cluster lights entirely (`:698-705`) | `ForwardPlus_CullAndUpload` (`:628`) | One-shot `[ForwardPlus] screen WxH exceeds 2048x2048 …` log |
| F6 | Dims-stability deferral | First frames after a resolution change are skipped (`:722-731`) | same | Only visible at startup/res change; `[ForwardPlus] RsGlobal dims not valid yet` (`:686`) |

Note: F3 and F4 cannot explain a cone that is *too solid* on their own; they are included because they determine whether the lamp scene is using the 7-light path or the cluster path, which changes what the cone batch sees.

---

## 4. Forward+ data flow (collect → cull → upload → constants → debug)

Verified against the current tree (`src/render/forwardplus.cpp`, 1187 lines).

| Stage | File:line | What happens |
|---|---|---|
| Frame driver | `src/core/main.cpp:1967` (`ForwardPlus_CullAndUpload`), comment `:1949` | Called from `RenderScene_before`, i.e. outside the pipe callbacks |
| Entry/gates | `forwardplus.cpp:628-706` | `PfFrame` `:635`, stage-5 hand-back `:639`, debug-view update `:642`, feature gate `:643-655`, trusted screen size `:671-689`, grid cap `:698-705` |
| Resource sizing | `:101` `EnsureFPResources`, `:18-19` index tex + double buffer | 128×128 RGBA8 index texture, fixed size |
| Collect | `:248-280` `CollectLights` | Reads game globals `NumLights=0xC3F0D0`, `PointLights=0xC3F0E0` (`:210-211`), after a signature/SEH probe (`:223-245`); copies pos/radius/colour, intensity = RGB sum (`:269-278`) |
| Cull | `:283-447` `CullLightsToTiles` | 16 px tiles (`:10`), 128×128 grid (`:11-12`), per-tile 4 slots (`:14`), screen-space bound per light, 1-based index into `g_fpLights` |
| Stats | `:40-46` enum, `:438-439`, `:1185` | tiles lit/full, instances, over-cap, cap drops, index-256 edge |
| Tile upload | `:449-469` `UploadTileTexture` | `LockRect(D3DLOCK_DISCARD)` + memcpy of the RGBA8 atlas |
| Buffer flip | `:780-781` | Flip **before** upload so the shader samples this frame's indices |
| Light upload | `:479-518` `UploadLightConstants` | `c48-c79` positions (32 × xyzw), `c80-c111` colours, `c45` cluster params (`:497-504`); per-frame cache keyed on `renderFrame` (`:485-489`) |
| Constants bind | `:786-846` `ForwardPlus_SetConstants` | Gate/zero `c45` (`:790-816`), upload constants (`:820`), bind index tex on s5 (`:809-846`) |
| Constants call sites | `src/render/buildingPipe.cpp:1181-1182`, `:2392`; `src/render/vehiclePipe.cpp:3154`, `:3467` | Inside frame render, where RW shader state exists (the reason constants are not uploaded from `RenderScene_before`, `:775-782`) |
| Shader consumption | `shaders/ps/VehiclePBR_Modern.hlsl` (c45, c48-c111, s5) | Mapping is documented at `forwardplus.cpp:471-478` |
| Debug view select | `:901` `FpUpdateDebugView`, `:860-862` modes 0/1/2 = tiles/stats/legend | Driven by `forwardPlusDebug` (`debugmenu_ui.cpp:1422`) |
| Debug draw | `:965` `ForwardPlus_DrawClusterDebug`, call site `src/render/postfx.cpp:5496-5497` | Self-gated; returns before D3D when off |
| Config | `src/skygfx.h:661` (`forwardPlusEnable`), `:885` (`forwardPlusDebug`); defaults `main.cpp:4028`, `:4252`; menu `debugmenu_ui.cpp:1421-1422` | `forwardPlusEnable` defaults to 1 unless legacy ini |

SM3.0 constraints that shaped this design (`dx9-sm30-limits.md`): `ps_3_0` has 224 float constants
(§0, §2) and **no dynamic constant indexing** (§0, §7.3), which is why per-tile light indices live in
an s5 texture and only the light array is uploaded as `c48+`; constant budget is the binding limit for
PBR. The tile texture sample is a plain 2D `texld`, not a cube fetch, so it costs 1 slot.

---

## 5. Open questions and the exact next capture session

### Open questions

| # | Question | Why it is open |
|---|---|---|
| Q1 | Which of causes 1-8 makes the cone solid? | No `[FlushDraw]` / `[PtLightCol]` capture exists yet |
| Q2 | Why is the lamp *head* dark while a halo still draws? | Halo is a sprite; head is fixture geometry/material. `intro-lights-analysis.md` lists both `coronaShield.cpp:405-422` and the ambient path as suspects; no probe separates them |
| Q3 | Is the logged `[CoronaShield] additive drift (forced)` the same force site as `coronaDrawRawShield`? | The log line does not name the call site (`intro-log-attribution.md` §4) |
| Q4 | Do the 12 missing post-FX shaders (IDs 261-274; only FXAA loaded) affect glow/bloom appearance? | `[FX] shaders dof=0 lut=0 bloom=0 shafts=0 grain=0 ca=0`; each pass is NULL-guarded, so they silently do nothing (`intro-log-attribution.md` H6) |
| Q5 | Is ambient the lamp-scene darkness root? | `[PBR-Ambient] raw=(0,0,0)` every sample, `final=0.202` floor; `ClampAmbientToSky` has no lower bound (`intro-lights-analysis.md`) |
| Q6 | What happened in the 34 captures after 19:27? | `skygfx_dbg.log` stops at 19:27:32 with no `DLL_DETACH` (`intro-log-attribution.md` §2, §7) |
| Q7 | Which Forward+ doc is right? | `docs/Forward Plus Rendering.md` says 64×64 tiles, 8 lights/tile, 8-bit mask, constants `c25-c42`; source says 16×16 tiles (`:10`), 4 lights/tile (`:14`), RGBA8 index texture on s5, `c45`/`c48-c111` (`:497-504`). Doc is stale |
| Q8 | Do the 19:24-19:27 captures reflect the current code? | No: sources were edited 19:32-19:57 after the capture batch (§6) |
| Q9 | Is `CRegisteredPointLight` layout correct? | Guarded by the signature/SEH probe (`:223-245`); a failure logs `light globals … failed verification` (`:242`) and disables cluster lights |

### Next capture session (one run, conclusive)

Preconditions: current build with dbglog; same install; 1920x1080 (fits the 2048 px grid); night; same
save/position; note the build stamp and HUD time for mtime anchors.

INI baseline:
`rwFixesEnable=1`, `coronaBlendShield=1`, `spriteStateShield=1`, `spriteFlushShield=1`,
`effectsAlphaBlock=1`, `forwardPlusEnable=1`, `forwardPlusDebug=0`, `diagLevel=1`,
`pipeline=PBR`, `buildingPipe=PBR`, `vehiclePipe=Modern`, `colorFilter=Modern`.

1. Walk to the Grove Street lamp, frame the cone at ~⅓ screen, hold 5-10 s (2 s throttle). Save
   `skygfx_dbg.log` as `A_baseline.log`.
2. Bisect one lever per run, same spot and framing:
   `B_coronaBlendShield0.log`, `C_spriteState0.log`, `D_flushShield0.log`,
   `E_effects0.log`, `F_forwardPlus0.log` (`forwardPlusEnable=0`).
3. Repeat the baseline frame with `forwardPlusDebug=1` (tile view) and `=2` (stats view); save
   screenshots + logs. Record `[ForwardPlus] collected N lights, gpu=M rawGameCount=R`,
   `[ForwardPlus] const cache: calls=… uploads=… reused=…`, and any `fp_grid_over` line.
4. Overlap stress: same run, park where >4 lights overlap (lamp + traffic light + headlights) and
   capture 5 s. This exercises F1 (per-tile cap) and the cone batch together.
5. Verdict rule (fortify plan §5): the first run whose `[FlushDraw]` pair changes to `src=5 dst=6`
   **and** whose cone becomes soft identifies the forcing site. If none changes the cone, causes
   2/4/5 win via `[PtLightCol]` / `s0(...)`.

---

## 6. Changelog (2026-12-20)

No commit landed today: `git log` head is `24d911a 2026-12-17 fix: restore legacy vehicle pipe parity and glass/env reflections`.
The working tree is heavily dirty (`git status`: 100+ modified/untracked entries). Everything below is
from file mtimes, not from a commit or a test record, and is **unverified** as a fix.

| Time (mtime) | Files | Claim | Status |
|---|---|---|---|
| 19:32-19:42 | `src/entities/chars.cpp`, `src/render/buildingPipe.cpp`, `src/render/pipelinecommon.cpp` | Edited after the 19:24-19:27 captures | Unverified |
| 19:52 | `src/render/coronaShield.cpp`, `src/render/postfx.cpp` | Edited after the captures; directly on the lamp chain and post-FX | Unverified |
| 19:54 | `src/core/main.cpp`, `src/skygfx.h`, `src/render/waterPipe.*`, `shaders/ps/Glass_Vehicle.hlsl`, `shaders/vs/buildingPBRVS.hlsl`, `shaders/ps/SSAO_Temporal.hlsl` + rebuilt CSOs | Rebuild/edit wave | Unverified |
| 19:54-19:57 | `resources/cso/*` (Glass_Vehicle, buildingPBRVS, envCarPS/VS, CloudsPS, SSAO_Temporal, DynamicSky, SSAO, TonemapPass, TreeAlpha, Water_IV, Water_Parallax, Water_V) | Shader rebuild output | Unverified |

New untracked source files in the tree (not committed): `coronaShield.cpp/.h`,
`spriteFlushShield.cpp/.h`, `statecontract.cpp/.h`, `shadowContract.cpp/.h`, `mirrorPass.cpp/.h`,
`depthPrepass.cpp/.h`, `temporal.cpp/.h`, `postfx_temporal.cpp/.h`, `transparency.cpp/.h`,
`treeWind.cpp/.h`, `particles_gpu.cpp/.h`, `motion_fx.cpp/.h`, `noise.h`, `building_materials.h`,
`debugmenu_theme.h`, `modeManager.h`.

Docs added today (untracked): `docs/plans/dx9-sm30-limits.md`, `docs/Forward Plus Rendering.md`,
`docs/MASTER-TODO.md`, `docs/DEBUG_PROTOCOL.md`, `docs/artifacts/` (this file included).

Consequence: the 19:24-19:27 capture batch predates every edit listed above. Do not attribute those
screenshots to the current code state without a fresh capture (§5).
