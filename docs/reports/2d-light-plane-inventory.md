# 2D / world light-plane inventory - GTA SA + skygfx_plus

Lane: read-only inventory. Scope: every 2D billboard / corona / light / sprite plane that can paint through buildings in GTA SA or in our hooks. Report only; no source edits.

Evidence snapshot:
- Session: `E:/games/gtasa_skygfx_plus/skygfx_dbg_2026-12-25_200550.log` (contains the 19:52:10-19:54:41 run; `skygfx_dbg.log` had rotated before this report was written).
- Current tree has post-session fixes landed 20:00-20:04 UTC in `src/core/main_scene.cpp` (`cloud-sprite-depth-fix.md`) and `src/render/spriteFlushShield.cpp` (`sprite-flush-depth-fix.md`). The 19:52 log predates those fixes.
- Post-fix confirmation (20:12-20:16 run in current `skygfx_dbg.log`): `[SfFlushCorona] ... pre(b=0 src=5 dst=6 op=1 zw=0 zen=0 zf=8 ok=1) post(b=1 src=2 dst=2 op=1 zw=0 zen=1 zf=4 ok=1)` - the quiet-window depth repair is executing. `[CloudShield]` still logs `captured dev zfunc=8 zen=0 -> canonical` at cloud entry, so the upstream leak still exists.

Notation: `B` = ALPHABLENDENABLE, `S/D` = SRC/DESTBLEND (D3D: 1=ZERO, 2=ONE, 5=SRCALPHA, 6=INVSRCALPHA), `ZT` = ZENABLE, `ZF` = ZFUNC (4=LESSEQUAL, 8=ALWAYS), `ZW` = ZWRITEENABLE. "Writes depth" is ZW=1.

---

## 0. TL;DR

1. **The 19:52-19:54 session does not contain a CPointLights cone/glow draw.** All 53 point-light bodies ran (`[PtLightWin]` enter/exit `corona=1 pl=1`), but `[PtLightDiag]` reports `n=7/5/0 fog1=0 fog2=0 coneBranch=0 glowBranch=0`, zero `[HaloDraw]`/`[CoronaDraw]`/`[ConeReceipt]` lines, and all 53 `[CoronaFlush] site=0x700BCD` rows had `quads=0`. CPointLights is therefore a mechanism for other captures, not the 19:52 session's draw evidence.
2. **The visible 19:52 evidence is the quiet-window/deferred corona-atlas family.** 8 `[SfFlushCorona]` rows fire at 19:52:36.096-36.276 with `caller=00000000 atlasSlot=0 action=forced pre(b=0 src=5 dst=6 ...) post(b=1 src=2 dst=2 ...)`. This is SALodLights/SilentPatch-deferred corona atlas geometry landing in a quiet window. At that build the re-assert repaired blend but not ZENABLE/ZFUNC.
3. **Depth was actually off in the same window.** Quiet-window `[FlushDraw] caller=00000000` at 19:53:34.256 shows `blend=0 src=5 dst=6 op=1 zw=0 zen=0 zf=8`. 15 of 53 `[CoronaDepthExit]` rows captured `zen=0 zf=8` (replayed=0). 10 `[CloudShield]` rows captured `dev zfunc=8 zen=0 -> canonical`. The device depth-off state is real and recurring, not inferred from screenshots.
4. **Current source already contains the depth repair** at `src/render/spriteFlushShield.cpp:1169-1170,1255-1256,1285-1286` (verified by the 20:13 `[SfFlushCorona]` receipt above). Residual: `SpriteFlushShield_Close` still replays the captured depth pair verbatim (`src/render/spriteflush_state.cpp:483-500`), so each forced draw is followed by a restored broken depth state until the next forced draw.
5. **CClouds is the other giant-plane family.** 26 of 50 `[FlushDraw]` rows are `caller=0071422A` under `clouds=1`, all `blend=1 src=5 dst=6 zw=0 zen=0 zf=8`; 18 `[SpriteQuad]` rows all have `maxWin=cloud`, with `maxSize=1387..2097px` half-extent. These are cloud1 additive sky cards with authored ZTEST=off. They are harmless only while CClouds stays before world geometry and the cloud state is restored.

---

## 1. Receipts from the 19:52-19:54 run (exact counts)

| Receipt | Count | Detail |
|---|---:|---|
| `[FlushDraw]` | 50 | 26 `caller=0071422A` all `B=1 S=5 D=6 ZW=0 ZT=0 ZF=8`; 17 `caller=00715EFB` all `B=1 S=5 D=6 ZW=0 ZT=1 ZF=4`; 6 `site=flush701FE9`; 1 misc `caller=00000000` |
| `[SpriteQuad] tag=flush70CF20` | 18 | every row `maxWin=cloud`; `maxSize` values 1387, 1567, 1649, 1671, 1688, 1701, 1707, 1714, 1769, 1770, 1807, 1912, 1979, 1983, 1996, 1997, 2068, 2097 px |
| `[SfFlushCorona]` | 8 | all `site=flush70CF20 caller=00000000 atlasSlot=0 action=forced pre(B=0 S=5 D=6 op=1 zw=0) post(B=1 S=2 D=2 op=1 zw=0)`; old format has no zen/zf columns |
| `[SfFlushAdd]` | 16 | 8 quiet corona-atlas rows + 8 cloud rows (`caller=0071422A`, `pre 1/5/6 -> post 1/2/2`); no depth columns in that build |
| `[CoronaDepthExit]` | 53 | 29x `dev 1/4 expect 1/4 capture 1/4 replayed=1`; 15x `dev 1/4 expect 1/4 capture 0/8 replayed=0`; 9x `dev 1/4 expect 1/4 capture 1/4 replayed=0` |
| `[CloudShield]` | 10 | all `ZFUNC guard: captured dev zfunc=8 zen=0 -> canonical` |
| `[PtLightWin]` | 106 | 53 enter `corona=1 pl=1 body=1 depth=1`; 53 exit `corona=1 pl=0 body=1 depth=0` |
| `[CoronaFlush] site=0x700BCD` | 53 | all `quads=0`; `tex=cloud1 64x64 d=32 f=6`; `blend=1 src=2 dst=2 zw=0 zen=1 zf=4`; body=1 |
| `[PtLightDiag]` | 26 | 22 `n=0`, 3 `n=7`, 1 `n=5`; all `fog1=0 fog2=0 coneBranch=0 glowBranch=0` |
| `[HaloDraw]` / `[CoronaDraw]` / `[ConeReceipt]` / `[PoolDepth]` | 0 | no point-light draw executed in this window |
| `[FlushDraw] site=flush701FE9` | 6 | 720-quad 2048x2048 batches, e.g. 19:53:48.259 `B=1 S=5 D=6 ZW=0 ZT=0 ZF=8 diffA=[32..32]`; other rows `ZT=1 ZF=4`, `ZW=0/1` |
| `[coronaflush_install]` | 2 | `0x6FB621 op=C3 MISMATCH` (tail was replaced with RET, receipt skipped); `0x700BCD op=E9 OK` |
| `[cloud] no-fix/restore` | n/a | cloudRenderFix=1 in `skygfx.ini`, fix path active; `[CloudShield]` still sees leaked entry depth |

Key ordering at 19:52:36:
- `.096-.276` 8 quiet-window corona-atlas flushes, each followed by the `[CloudShield]`/cloud batch context; `[CoronaDepthExit]` in the same second reports capture 0/8 until later rows switch to 1/4.
- `.065` cloud 0x71422A batch `caller=0071422A nv=20` with `zen=0 zf=8`, `[SfFlushAdd]` flipping `1/5/6 -> 1/2/2`.
- `[CoronaDepthExit]` later becomes `capture 1/4 replayed=1` (29 rows), showing the state oscillates between canonical and leaked per window.

---

## 2. Inventory of 2D / world light planes

### 2.1 World-space sprite / light planes

| # | Producer / draw path | Texture | Authored blend | Expected depth (ZT/ZF/ZW) | Writes depth? | Our hooks / current effect | Known failure mode (plane through building / flash) |
|---|---|---|---|---|---|---|---|
| 1 | **CCoronas main** `CCoronas::Render` `0x6FAEC0`; tail `0x6FB621` | corona atlas (10-slot `RwTexture*` `0xC3E000`: coronastar/moon/reflect/headlightline/ringb; 128x128 X8R8G8B8 fmt 22 in SALodLights receipt) | ONE/ONE additive; entry pins `SP_AdditiveGlow`; `coronaBlendShield` | expected ZT=1, ZF=LESSEQUAL (SilentPatch/our per-draw ztest at `0x6FB17C`), ZW=0 | No | Entry/exit family table `corona_window.cpp:180-225,287-310,338-343`; ztest patch in `main.cpp:336-351`; `coronaZtest` lever; window survives return for SilentPatch deferral (`corona_window.cpp:410-417,531-540`) | Tail is `C3 RET` in this run (SilentPatch/other ASI) so batch is NOT flushed here; it drains under a later `0x70CF20` caller with that caller's state/texture. Leaked capture `zen=0 zf=8` at entry (15 rows) can survive to the deferred batch; additive blend with ZTEST off paints over buildings. |
| 2 | **CCoronas reflections / sun** `0x6FB630`, `0x6FBAA0` | wet-ground / sun reflection raster | additive/normal mix; `effectsForceAlphaBlock` guards phase only | ZT=1, ZF=LESSEQUAL expected, ZW=0 | No | `main.cpp:683-685` (`main_scene.cpp:860-879`) wraps with alpha-block only | If preceding pass left depth off, wet-road glow reads through geometry; no per-draw depth shield. |
| 3 | **CPointLights cone** `CPointLights::Render` `0x7002D0`, branch `0x700817` -> `0x70E780` | `cloud1` 64x64 (log `[CoronaFlush] s0=... tex=cloud1 64x64 d=32 f=6`) | SP_AdditiveGlow ONE/ONE + premultiply by intensity `corona_draw.cpp:1004+`, `main_lights.cpp:374-390` | ZT=1, ZF=LESS/EQUAL (body force `coronaShield.cpp:437`; per-site policy inherit-vanilla, sanitized to LESSEQUAL if ALWAYS/NEVER `corona_draw.cpp:382-388`), ZW=0 | No | Body hook `coronaShield.cpp:277-498`; per-draw raw shield `corona_draw.cpp:236-333`; cone intercept `corona_draw.cpp:788-883`; site depth `corona_draw.cpp:376-417,820-833` | Body entry in 19:52 logs inherited `zen=0 zf=8`; before the sanitize was added, cone policy could re-pin an inherited ALWAYS and let cone puffs draw through walls. No cone draws in this log (`quads=0`, `n=0`), so not the observed 19:52 artifact. |
| 4 | **CPointLights glow** `0x700B6B` -> main.cpp wrapper -> shield | `cloud1` 64x64 | SP_AdditiveGlow ONE/ONE; premultiply `main_lights.cpp:374-390` | ZT=1, ZF=LESSEQUAL (`coronaPoolDepthPolicy` pinLessEqual=true at `corona_draw.cpp:732`), ZW=0 | No | `corona_draw.cpp:701-749`; per-site `0x700B6B` policy; body window | Leaked depth-off from prior pass if per-draw shield gate skipped (`coronaShieldWindowActive` false because window closed mid-body) - shield verdict in `corona_draw.cpp:55-65,236-244`; hud/glow sprites can flash through walls. |
| 5 | **CClouds additive body** `CClouds::Render` `0x713950`; flush sites `0x714019/0x71422A/0x714387/0x719B26 -> 0x70CF20` | `cloud1` 64x64 | authored ONE/ONE; `SfFlushAdd` forces `SP_AdditiveGlow` under `clouds=1` (`spriteFlushShield.cpp:1117-1130,1245-1256`) | authored ZT=0, ZF=ALWAYS, ZW=0 (sky cards); `[CloudShield]` restores canonical after body (`main_scene.cpp:1401-1431`) | No | `CClouds__Render_hygiene` both call-site intercepts `main_hooks.cpp:579-580`; `main_scene.cpp:1115-1499`; producer window `spriteProducerWindowClouds` | 26/50 `[FlushDraw]` rows are this family at `zen=0 zf=8`; 18 `[SpriteQuad]` maxSize 1387-2097px all cloud. Vanilla leaves ZTEST off/ZWRITE off/ONE/ONE/cloud1 bound; when `cloudRenderFix=0` (or no-fix path) that state leaks to subsequent consumers. Current fix restores it, but every 10s `[CloudShield]` still captures leaked `zen=0 zf=8`. |
| 6 | **CClouds RenderBottomFromHeight** `0x7154B0`; tail flush `0x715EFB` | `cloudmasked` 64x64 A8R8G8B8 fmt 21 | authored SP_Faded: SRCALPHA/INVSRCALPHA (`S=5 D=6`), ZW=0 | authored ZT=1, ZF inherited (log zf=4), ZW=0 | No | `SfFlushAdd` class `cloudalpha` -> `SP_Faded` (`spriteFlushShield.cpp:1092-1125,1141-1158`); special-cased from additive force | If classified additive (before 2026-12-24 fix) every alpha cloud card adds RGB -> yellow-orange glow band and square outlines; if depth off/inherited ALWAYS -> cloud band through walls. Current code keeps SP_Faded. |
| 7 | **SALodLights.asi LOD coronas** (external ASI, resolves `0x70CE30`, `0x70CF20`, `0x70E780`, `0xC3E000`; flushes from its own module) | same 10-slot corona atlas (`0xC3E000`, 128x128 fmt 22) | authored additive ONE/ONE; arrives in quiet window as blend=0 / S=5 D=6 | expected ZT=1, ZF=LESSEQUAL, ZW=0; actually gate only fixed blend before 20:04 | No | `spriteFlushCoronaAtlasSlot()` `spriteFlushShield.cpp:1013-1035`; `spriteFlushAdditiveReassert` `:1079-1293`; receipt `:1044-1065` | **Primary 19:52 mechanism:** 8 quiet-window flushes (caller=0, atlasSlot=0), pre B=0 S=5 D=6; old force set B=1/S=2/D=2 but left `zen=0 zf=8`. Quads drawn additive with ZTEST off -> glow cards render through buildings, alternating/flickering as blend/depth changes. Fixed depth lane landed 20:04. |
| 8 | **CSearchLight / heli searchlight cone** `CHeli::SearchLightCone` `0x6C58E0` (callers `RenderAllHeliSearchLights 0x6C7C50`, `RenderAllSearchLights 0x493E30`; pre/post `0x6C4650`/`0x6C46E0`) | untextured, vertex colour | ONE/ONE; no ALPHABLENDENABLE author | ZT=1, ZF inherited (can be 8), ZW=0 | No | **No hook**; only phase-level `effectsForceAlphaBlock` at RenderEffects enter/exit and `cloud`-style? (`main_scene.cpp:693-799`) | Inherited ZFUNC=ALWAYS paints the world-space cone through walls; stale stage-0/TFACTOR gives black/flat triangle; no `[SearchLight]` receipt exists (black-mass-light-projection.md P11). |
| 9 | **Vehicle headlight beam** `CVehicle::DoHeadLightBeam` `0x6E0E20` | untextured, 5-vertex Im3D triangle fan, vertex alpha <= 32 | SRCALPHA / ONE (`S=5 D=2`), VERTEXALPHA TRUE | ZT=1, ZF inherited, ZW=0 | No | **No hook**; not covered by RenderEffects (black-mass-light-projection.md P12) | ZFUNC ALWAYS / blend state leak / bound vehicle pixel shader makes beam a big opaque or black triangle through walls; no receipt. |
| 10 | **Vehicle headlight ground pool** `DoHeadLightReflectionSingle/Twin` `0x6E1440/0x6E1600` -> `StoreCarLightShadow` `0x70C500` -> `CShadows` `0x70A960/0x708300` | `headlight` / `headlight1` 64x64 X8 (`0xC403F8/Fc`) | `SetRenderModeForShadowType`: additive entries ONE/ONE; base pass SP_ShadowDecal (normal alpha, ZFUNC ALWAYS in profile) | expected ZT=1, ZF inherited/LESSEQUAL, ZW=0; contract profile uses ZF=8 for decals | No | `shadowContract.cpp:628-630,1599-1600` hooks stored; static entry `0x708300`; `shadowContractEnable=0` in current INI so off | Inherited stage-0/TFACTOR or three-layer split turns X8 headlight texture black/flat; ZF=ALWAYS contract can draw ground pool through objects; `shadowContractEnable=0` means vanilla inherited state; no pool draw if queue gates fail. |
| 11 | **C3dMarkers mission arrows/cylinders** (`C3dMarkers`, default pipeline atomics) | arrow/cylinder DFF/TXD atomics | default pipeline; depends on model material | expected ZT=1, ZF=LESSQUAL, ZW=1 (geometry) | Yes (geometry) | `myDefaultCallback` `main_ped.cpp:125-479`; non-ped atomics get only shader hygiene; no marker hook | A leaked `ZTEST=off`/additive corona window makes marker atomics paint over peds/geometry; stale stage-0 TFACTOR or tonemap exposure flatten them to yellow plate (mission-marker-yellow-analysis.md). |
| 12 | **Particle billboards** `g_fx.Render` inside `RenderEffects` `0x53E170` | particle atlases (many, not tracked in this log) | mixed additive/alpha; effects phase guard | expected ZT=1, ZF=LESSEQUAL, ZW=0 | No | Only phase-level `effectsForceAlphaBlock` at RenderEffects enter/exit `main_scene.cpp:800-834,693-799`; no per-particle depth shield | Inherited depth-off from corona/cloud/postfx span lets particles draw over walls; no per-particle receipt; same "sprite flush" path can be hijacked by deferred batches. |
| 13 | **CClouds sky polys / sun / moon / streaks / lens flare** `CClouds::RenderSkyPolys` `0x714650` / `0x713950` | sky vertex colours / cloud textures | one/one / normal; sky passes | ZW=0, ZTEST often off during sky; `envmap.cpp` saves/restores (`843+`); `main_scene.cpp` cloud hygiene | No | `envmap.cpp:843+`, `main_scene.cpp:1115-1499` | Sky state left ZWRITE off/CULL none/fog off if hook misses; env capture runs `RenderSkyPolys` inside fence; not a through-building sprite by itself, but source of state poison. |

### 2.2 Screen-space / postfx / UI planes (not world-occluded, but depth/blend leaks matter)

| # | Producer / path | Texture | Blend | Expected depth | Our hooks | Failure mode |
|---|---|---|---|---|---|---|
| 14 | **HeatHazeFX TempBuffer** `HeatHazeFX 0x701780`, draw site `0x701FE9` -> `0x734EA0` | 2048x2048 atlas (log `s0(...)=2048x2048 fmt=22`) | SRCALPHA/INVSRCALPHA or forced SP_Faded; vertex alpha 0..53 | by design ZT=0, ZF=8, ZW=0 for postfx screen overlay; **must not leak** | `PostFxFlush_701FE9_hook` `spriteFlushShield.cpp:1677-1707`; capture/close; `postFx701FE9FadedRepair` `:1602-1639`; `[FlushDraw]` probe `:1495-1552` | 6 rows in 19:52 session; 19:53:48 has `zen=0 zf=8`, 720 quads, `diffA=[32..32]`; no depth restore/force after close; `[CloudShield]` next entry sees leaked `zen=0 zf=8`; heat-haze quads are drawn over everything but leave depth off for next frame. |
| 15 | **CSprite2d::DrawRect** `0x727B60` (native menu, shadow composite, UI rects) | none (solid colour) | inherited; menu uses screen-space fills; shadow composite probe `[CMP2-POST] site=711684` | UI expected ZT=0, ZW=0; shadow composite uses stencil + `zen=0 zf=8` (`[CMP2-POST]` in log) | `menu_native.cpp:677-714` `Style_DrawRect`; `shadowContract` composite probe; not hooked as a world shield | Screen-space only; leaves `zen=0 zf=8` / blend state if snapshot not restored; `[CMP2-POST]` at 19:52:36.096 shows exactly `blend=1 src=5 dst=6 zen=0 zw=0 zf=8 stencil=1`; a missed restore feeds next consumer. |
| 16 | **Radar mask / HUD sprites** `CRadar::DrawRadarMask 0x585700` -> `CSprite2d::SetMaskVertices` `0x7279B0`; `CSprite2d` HUD | none (mask); HUD textures | square mode: SRCALPHA/INVSRCALPHA; no texture | authored HUD: ZT=0, ZW=1 (!), alpha test ALWAYS; square hook sets same block (`radar_hooks.cpp:141-174`) | `radar_hooks.cpp:139-174`; only restores ALPHATEST to GREATER (`:172-174`), does NOT restore ZTEST/ZWRITE | Radar mask leaves ZTEST=FALSE and ZWRITE=TRUE live after HUD; next frame's CClouds/other early pass inherits depth-off. This is a plausible contributor to the recurring `[CloudShield] captured zen=0 zf=8`. It is screen-space, not world geometry, so it does not itself draw through buildings. |
| 17 | **Race markers / route / HUD** `RaceMarkers_RenderScene` / `RaceRoute_RenderScene` / `RaceHud_RenderScene` called from `RenderEffects_hook` (`main_scene.cpp:808-818`) | none for markers/route (vertex colour); HUD CFont/rects | screen-space SRCALPHA/INVSRCALPHA | intentionally ZT=0, ZW=0 (`race_markers.cpp:750-768`); own Im2D state save/restore | `race_markers.cpp:724-798`; route analogous; `RaceMarkers` gated by config and active race | Drawn as screen-space overlay after postfx, so intended on top of world; state restored via `ImmediateModeRenderStatesStore/ReStore`; if race active and state restore faulted, subsequent HUD/depth state could drift. Not a world-corona source in 19:52 log (no race). |
| 18 | **Water plane** `CWaterLevel::RenderAndEmptyRenderBuffer 0x6E7680` -> our `waterPipe` (or vanilla fallback) | procedural normal/foam + scene/depth copy; water vertex colours | tier 0/1 SRCALPHA/INVSRCALPHA; tier>=2 in-shader opaque | ZT=1, ZF=LESSEQUAL, ZW=0 (`water_upload.cpp:820-824`); double-sided cull none | `CWaterLevel__RenderAndEmptyRenderBuffer_hook` `main_scene.cpp:1583+`; `waterPipe_setRenderState` / restore `waterPipe.cpp:570-579`; snapshot/SEH `main_scene.cpp` + `waterPipe.cpp:542-562` | Real 3D plane, not a 2D sprite; depth tested against scene, never writes depth. If waterPipe setup faults, `__finally` restores stack snapshot; if fallback to vanilla with stale PBR shader/state, water can be garbage, but not a through-building glow. |
| 19 | **Shadow decals (stored/static CShadows)** `0x70A960/0x708300` | `headlight`/`headlight1`, `lamp_shad_64`, blood/fire atlases | per-type normal alpha or ONE/ONE additive; shadow contract SP_ShadowDecal base SRCALPHA/INVSRCALPHA + ZF ALWAYS | pass sets ZW=0, ZT=1, ZF inherited; contract profile `ZF=ALWAYS` (`state_profiles.cpp:68-92`) | `shadowContract.cpp:610-630,1599-1600` hooks, but `shadowContractEnable=0` live | Declared world decals; ZF=ALWAYS can paint decals through geometry (by design for projected shadow?); when disabled, inherited state/stage-0 -> black pool or flat quads; not a flicker source in 19:52 log. |

---

## 3. Top 5 mechanisms (ranked for "2D lights/corona planes showing through buildings, sometimes flashing")

### 1. Quiet-window SALodLights / deferred CCoronas atlas has blend forced but depth left `zen=0 zf=8`
- **Why #1:** direct evidence in the 19:52 run, exact symptom class, and a one-state gap in the repair at that build.
- **Evidence:**
  - 8 `[SfFlushCorona] ... caller=00000000 atlasSlot=0 action=forced pre(b=0 src=5 dst=6 op=1 zw=0) post(b=1 src=2 dst=2 op=1 zw=0)` at 19:52:36.096-36.276.
  - Quiet `[FlushDraw] caller=00000000` 19:53:34.256: `blend=0 src=5 dst=6 op=1 zw=0 zen=0 zf=8 ... nv=152`.
  - 15/53 `[CoronaDepthExit]` capture `zen=0 zf=8`; 10 `[CloudShield]` capture `zfunc=8 zen=0`.
  - 20:13 post-fix receipt: `[SfFlushCorona] pre(...zen=0 zf=8...) post(...zen=1 zf=4...) ok=1`.
- **Mechanism:** `spriteFlushAdditiveReassert` classified the quiet-window atlas batch as additive (good) but only wrote blend/op/ZWRITE. `spriteFlushEntryDepthContract()` is a no-op outside a corona/point-light window, so the leaked screen-space depth pair (`ZENABLE=FALSE`, `ZFUNC=ALWAYS`) survived to the flush. Additive cloud1/corona atlas with no depth test paints its black surround/glow over buildings. The close replay restores the captured `zen=0/zf=8`, so each flush oscillates and can look like flashing.
- **Fix status / file:line:**
  - **Landed 20:04:** `src/render/spriteFlushShield.cpp:1169-1170` (wantZen=TRUE/wantZf=LESSEQUAL), `:1175-1182` (read pre), `:1196-1203` (include depth in nonTarget), `:1255-1256` (force through `pipeDeviceStateSet`), `:1285-1286` (post read-back), `:1044-1075` (receipt depth columns). Confirm with `[SfFlushCorona] pre(...zen=0 zf=8) post(...zen=1 zf=4)`.
  - **Residual:** `spriteFlushShield.cpp:1451` only runs `spriteFlushEntryDepthContract()` outside quiet path; `spriteflush_state.cpp:483-500` replays captured depth verbatim after every close. If a subsequent quiet flush is not re-forced (non-corona atlas, or shield off), the restored `zen=0/zf=8` returns. Consider not replaying a non-canonical depth pair captured by a forced batch, or calling the depth contract before every world-sprite flush.
  - **Also:** `0x6FB621` is `op=C3 RET`, so CCoronas batch is deferred into this exact quiet/cloud window; see mechanism 5.

### 2. CClouds state leak + 2,000 px depth-off cloud quads shared with the `cloud1` light texture
- **Why #2:** 26/50 flush rows and all 18 giant-quad receipts belong to `0x71422A`; the same `cloud1` texture is used by CPointLights, so cloud/sun cards visually read as huge light planes. CClouds leaves depth/blend/stage-0 dirty in vanilla and is the recurrent source of `zen=0 zf=8` at cloud entry.
- **Evidence:**
  - 26 rows `[FlushDraw] caller=0071422A win(... clouds=1) blend=1 src=5 dst=6 op=1 zw=0 zen=0 zf=8`.
  - 18 `[SpriteQuad] tag=flush70CF20` rows all `maxWin=cloud`, `maxSize=1387..2097px`; count reaches 33,220 quads per report.
  - 10 `[CloudShield] ZFUNC guard: captured dev zfunc=8 zen=0 -> canonical`.
  - Current cloud fix report `docs/reports/cloud-sprite-depth-fix.md` documents the no-restore path.
- **Mechanism:** `CClouds::Render` (0x713950) rw-sets ZTEST=FALSE, ZWRITE=FALSE, additive ONE/ONE and binds cloud1; vanilla restores none. If `cloudRenderFix=0`, or the no-fix/`!orig` path is taken, the next consumer inherits depth off and cloud1. Even with the fix, the entry capture still sees leaked `zen=0/zf=8` every ~10s, proving the leak source is still active before CClouds. Giant cloud cards are harmless only if CClouds renders before world; any deferred/hijacked flush or later re-use makes them cover buildings.
- **Fix status / file:line:**
  - **Landed 20:00:** no-fix path now saves/restores stage-0 raster/dev texture, ZTEST/ZENABLE/ZFUNC, ZWRITE/vertex-alpha/src/dst, runs body under producer window, restores 3 layers and stage-0 (`src/core/main_scene.cpp:1147-1220`); fix-path depth guard canonicalises a leaked capture (`:1399-1431`).
  - **Side effect to review:** the new depth force in `spriteFlushAdditiveReassert` also applies to `cloudWin` (`spriteFlushShield.cpp:1160-1170,1255-1256`). CClouds is authored ZTEST=off for sky cards; forcing `ZENABLE=TRUE/ZFUNC=LESSEQUAL` on `0x71422A` may reject valid sky cards against stale/previous depth. Prefer exempting `cloudWin` (or only force depth for active scene-world producers `corWin/plWin`); keep authored ZTEST=off for sky and restore it after body.
  - **Remaining depth-leak source:** `[CloudShield]` keeps finding `zen=0 zf=8` at entry; audit Radar mask (mechanism / row 16), `0x701FE9` (mechanism 4), and `spriteFlushShield` close replay (mechanism 1 residual) for the last writer before CClouds.

### 3. CPointLights / CCoronas window entry inherits `zen=0 zf=8`; point-light cone can re-pin an inherited ALWAYS
- **Why #3:** real state leak into both windows (15 coronas captured 0/8; 53 point-light bodies) and the cone's `inherit-vanilla` policy is the only producer explicitly allowed to use inherited ZFUNC. In the 19:52 run no point-light draws occurred, so this is a high-risk mechanism for other captures, not a proven 19:52 draw.
- **Evidence:**
  - 53 `[PtLightWin] enter corona=1 pl=1 body=1`; 26 `[PtLightDiag]` all `fog1=0 fog2=0 coneBranch=0 glowBranch=0`; 53 `[CoronaFlush] quads=0` -> no cones/glows drawn.
  - 15 `[CoronaDepthExit] capture 0/8` at entry; `[PtLightBody]` shows was-state in earlier sessions with `zf=8`; current log's body shows `zen=1 zf=4`.
  - Cone policy: `s_poolInheritedZf` captured at body entry (`coronaShield.cpp:322-328`), used by `coronaPoolDepthPolicy` at `corona_draw.cpp:382`.
- **Mechanism:** if the device arrives with `ZENABLE=TRUE, ZFUNC=ALWAYS` (seen in the 0/8 captures), `coronaForceDepthTest` at body entry would fix it, but `coronaPoolDepthPolicy(0x700817, "inherit-vanilla", false)` can re-pin the inherited ALWAYS after the per-draw shield, disabling depth comparison for the cone. Glow dart site uses strict LESSEQUAL and is not affected.
- **Fix status / file:line:**
  - **Already present now:** sanitize in `corona_draw.cpp:382-388` converts out-of-range/ALWAYS/NEVER to LESSEQUAL. Confirm this is in the compiled ASI.
  - **If a build predates that line:** clamp at capture (`coronaShield.cpp:326-328`) or in `coronaPoolDepthPolicy` (`corona_draw.cpp:382`); use LESSEQUAL for the cone whenever inherited is ALWAYS/NEVER. Also keep per-draw body force at `coronaShield.cpp:437`.
  - **Probe:** `[ConeReceipt] depth=HELD/INHERIT/DRIFT`, `[CoronaDepth]` draw-time read-back, `[PtLightDiag]`; none present in 19:52 because no draws.

### 4. `0x701FE9` HeatHazeFX TempBuffer flush leaves depth off and is not depth-contracted
- **Why #4:** directly observed in the 19:52 session; the only other family with a 720-quad batch and `zen=0 zf=8`, and its hook lacks the depth enforcement added for 0x70CF20.
- **Evidence:**
  - 6 `[FlushDraw] ... site=flush701FE9 win(corona=1...)` rows; 19:53:48.259 `blend=1 src=5 dst=6 zw=0 zen=0 zf=8 diffA=[32..32] n=720`; other rows `zw=1 zen=1 zf=4` or `zw=0 zen=1 zf=4`.
  - `[SpriteQuad] tag=flush701FE9`: 2048x2048 atlas, `col=(255,255,255,0)`, 720 quads, maxSize 75px.
  - `spriteFlushAdditiveReassert` is never called from `PostFxFlush_701FE9_hook`; `postFx701FE9FadedRepair` only fixes blend when blend is off or ONE/ONE.
- **Mechanism:** HeatHazeFX draws its TempBuffer in a postfx window. If `ZENABLE=0/ZFUNC=ALWAYS` is live (or inherited), it stays live after the draw; `SpriteFlushShield_Close` replays captured depth verbatim. The next frame's CClouds/corona windows then capture `zen=0 zf=8`. This feeds mechanisms 1/2 and causes per-frame depth state toggles (visible flashing).
- **Fix / file:line:**
  - In `src/render/spriteFlushShield.cpp:1677-1707` after `orig(...)` (or before Close), re-assert canonical depth (`D3DRS_ZENABLE=TRUE`, `D3DRS_ZFUNC=LESSEQUAL`) through `pipeDeviceStateSet` for the screen-space TempBuffer, or call `SpriteEnforceDepthContract()` at the 0x701FE9 hook exit. Keep the draw itself depth-off if intended; only prevent the leak.
  - Alternatively make `spriteFlushShieldReplay` (`spriteflush_state.cpp:483-500`) refuse to replay a captured `zen=0/zf=ALWAYS` pair outside a known font/Im2D span.

### 5. CCoronas tail `0x6FB621` patched to RET -> deferred batch drains under a foreign producer window/texture
- **Why #5:** proves why CCoronas and SALodLights geometry appears in quiet and cloud flushes; without naming this, the wrong producer gets fixed.
- **Evidence:**
  - `[coronaflush_install] 0x006FB621 op=C3 orig=00000000 MISMATCH` at 19:52:10.913 (SilentPatch/other module replaced the tail jump).
  - 53 `[PtLightWin]` enter/exit never see a CCoronas tail flush; 8 `[SfFlushCorona]` rows carry `caller=00000000 atlasSlot=0`; `[CloudShield]` / 0x71422A rows carry `clouds=1`.
  - Post-fix run: deferred atlas flushes still hit the quiet window (`[SfFlushCorona] pre zen=0 zf=8`), but now get depth repair before draw.
- **Mechanism:** SilentPatch defers CCoronas's buffered sprite batch past return. The tail RET means no producer flush and no `[CoronaFlush] site=0x6FB621`; the next `0x70CF20` caller (cloud, pointlight, full buffer, SALodLights) flushes the queued quads under its own bound texture/state. If that caller has normal alpha/off depth, coronas show through buildings or become black squares.
- **Fix status / file:line:**
  - Runtime behavior is already handled for quiet atlas: per-flush `coronaAtlas` detection + additive/depth force (`spriteFlushShield.cpp:1121-1123,1169-1170,1235-1240,1255-1256`). Keep the window alive past CCoronas return (`corona_window.cpp:410-417,531-540`) and consume via `spriteWindowCloseResync` (`spriteFlushShield.cpp:136-243`).
  - The installer currently rejects `C3` at `coronaShield.cpp:1429-1467` and only logs MISSING receipt; that is correct (no code overwrite), but it means attribution must come from the caller-side flush paths. Consider adding a one-shot receipt when `0x6FB621` is `C3` that names SilentPatch as co-owner (documentation only).
  - If deferred batch arrives under a `clouds=1` window with `cloud1` bound and depth off, the per-flush atlas detector currently only runs when `!anyWin` (`spriteFlushShield.cpp:1121-1123`). That is a **gap**: a deferred corona batch flushed inside the cloud window will get cloud additive force (may be okay) but will NOT go through `coronaAtlas` depth/instrumentation. Recommend allow `coronaAtlas` detection whenever `hasBatch` and `!plWin && !corWin` (including `cloudWin`), and force canonical depth for corona-atlas batches even inside cloud window.

---

## 4. Watchlist / residual risks

- **Giant quads:** all 18 `[SpriteQuad]` maxSize values are cloud-window quads, not point-light/corona. `spriteQuadFlushReceipt` only measures; no cap. If a giant quad is seen with `maxWin != cloud`, it has another producer; if `cloud`, it is the cloud/sun sprite path in `main_scene.cpp` and should be bisected with `cloudRenderFix=0` vs `cloudNoiseFix=0` (not clamped blindly).
- **Radar mask** leaves `ZTEST=FALSE` and `ZWRITE=TRUE`; because it runs after postfx/baseline, it can be the last writer before next frame's CClouds/CCoronas. `radar_hooks.cpp:141-174` should restore ZTEST/ZWRITE (or the phase exit baseline must run after HUD; currently RenderEffects exit baseline runs before HUD). This is a plausible contributor to the recurring `[CloudShield] captured zen=0 zf=8`.
- **Searchlight cone / headlight beam** remain unshielded: inherited ZFUNC=ALWAYS and inherited stage-0/TFACTOR can render world-space triangles through walls. Add receipts/hook at `0x6C4650/0x6C58E0` and `0x6E0E20` before changing anything (black-mass-light-projection.md P11/P12).
- **Mission markers** remain default-pipeline atomics with only ped-only state contract; a leaked depth-off/additive window or interior tonemap exposure produces through-geometry or flat yellow markers. Existing probe is `[DefCB]`; no 19:52 marker evidence.
- **`SpriteFlushShield_Close` depth replay:** `spriteflush_state.cpp:483-500` restores captured `zen/zf` verbatim, including the leaked `0/8` that existed before a forced flush. Even with the new force, each quiet batch still leaves `zen=0 zf=8` afterward; the next non-forced consumer (e.g. 0x701FE9, radar, next-frame cloud entry) sees depth off. This is the structural cause of per-frame flashing; a post-flush canonical depth contract or "don't replay non-canonical depth from a forced batch" is the clean fix.

---

## 5. Validation for the next run

Expected post-fix receipts:
- `[SfFlushCorona] ... pre(...zen=0 zf=8...) post(...zen=1 zf=4...) ok=1` at quiet-window corona-atlas flushes (confirmed 20:13 run).
- `[SfFlushAdd] ... win(pl=0 corona=0 clouds=0) ... post(... zen=1 zf=4) ok=1`.
- `[CloudShield]` should stop logging captured `zfunc=8 zen=0` once the final leaked writer is repaired; until then expect it every ~10 s.
- `[FlushDraw] site=flush701FE9 ...` should show canonical depth at entry or be followed by a restored canonical pair; no `zen=0 zf=8` carrying into `[CloudShield]`.
- A/B levers: `coronaBlendShield`, `spriteFlushShield`, `cloudRenderFix`, `rwFixesEnable` (each one full restart; do not change two at once). With `spriteFlushShield=0`, expect the old through-wall corona planes to return if mechanism 1 is the live one.

---

Fix type: docs | Duration: 2026-12-25T19:55Z-2026-12-25T20:28Z | Files: docs/reports/2d-light-plane-inventory.md
