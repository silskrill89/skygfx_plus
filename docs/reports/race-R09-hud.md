# Race R09 — Race HUD layer (P2)

Status: bounded, compile-clean standalone HUD module implemented, build-wired.
Lane: `fixer` (R09). Snapshot: 2026-12-25T19:24:41Z (start) → 2026-12-25T19:25:51Z (end). Tree: `C:\Dev\shaisse_hub\skygfx_plus`.

Inputs: `docs/plans/mcla-sa-definitive-edition-plan.md` §5.4/§8/§9 P2 R09, `docs/reports/race-R06-checkpoints.md`, `docs/reports/race-R07-markers.md`, `docs/reports/race-R08-route.md`, `docs/reports/native-settings-menu-plan.md` (§1.5 CFont addresses/ABI), `docs/reports/native-menu-art-direction.md` (CFont/state conventions), `src/core/menu_native.cpp` (A16 CFont snapshot/restore precedent, read-only), `src/race/race_checkpoints.h`, `src/race/race_state.h`, `src/race/race_markers.h/.cpp`, `src/race/race_route.h/.cpp`, `src/skygfx.h` (R03 race keys).

Write scope honoured: new `src/race/race_hud.h`, `src/race/race_hud.cpp`; `build/skygfx.vcxproj` + `.filters` (only `race_hud.h/.cpp` added); this report. Not edited: menu files, `main_hooks.cpp`, `race_core/state/checkpoints/markers/route`, `skygfx.h`, `main_config.cpp`, `race_data.*`, `race_internal.h`.

## 0. Outcome

- **Standalone HUD module** in the R07/R08 style, no game-address hook installed: `RaceHud_Prepare(timeSec)` snapshots the HUD model from R06 `RaceCheckpoints` + R04 `RaceState`; `RaceHud_Render(view)` own-draws panels/rects via the in-tree Im2D choke-point and draws text via the verified vanilla CFont entry points with full 3-layer state save/restore + CFont style snapshot + SEH fences; `RaceHud_RenderScene()` is the one-call convenience for R10. Link anchor keeps the TU + receipt templates in the ASI until R10 wires a caller.
- **Content when race active** (neutral SA-native copy, no mod branding):
  - timer `TIME mm:ss.mmm` — whole-ms value from `RaceCheckpoints_GetTotalMs()` (R06 carries ms across frames; R04 `elapsedMs` fallback when only RaceState is running), 24 h cap applied;
  - lap `LAP n/N` — only when `lapCount > 1` (R06 `GetLap()/GetLapCount()`);
  - position `POS 1st/2` — `RaceState` `place` (clamped 1..2) + placeholder 2-racer total (`RACE_HUD_PLACE_TOTAL=2`) until R15 ranking lands;
  - checkpoint `CP n/N` — R06 `GetIndex()+1`/`GetCount()`, `CP N/N` when finished; omitted if no checkpoint route;
  - speed `NNN km/h` / `NNN mph` — `raceUnits` 0 → km/h (`m/s × 3.6`), 1 → mph (`m/s × 2.23693629`), label matches; derived safely from the R06 tracked position (`prevX/Y/Z`) + `totalMs` delta with smoothing, sanity bounds and anchor reset (no game-memory speed read); shows `0` until a valid delta exists;
  - countdown/finished banner `COUNTDOWN` (bounded alpha pulse) / `FINISHED` from `RaceState` phase and R06 finish flag.
- **Placement**: layout authored on the SA 640x448 canvas, scaled at render time `x × screenW/640`, `y × screenH/448` (SA `SCREEN_STRETCH_X/Y` convention). Left panel top-left (base 18..210 × 14..96), right panel top-right (base 468..622 × 14..72, right margin 18 base px), banner center-top (base 210..430 × 112..148) — all clear of the bottom-left SA radar at 640×448 and at 1920×1080 (x scale 3.0, y scale ≈2.41; margins ≥ 54 px).
- **Text path proven** (no fallback needed): CFont entry points and ABI verified from `gta_sa.exe` prologues (`SetScale 0x719380`, `SetColor 0x719430`, `SetFontStyle 0x719490`, `SetWrapx 0x7194D0`, `SetCentreSize 0x7194E0`, `SetRightJustifyWrap 0x7194F0`, `SetDropColor 0x719510`, `SetEdge 0x719590`, `SetProportional 0x7195B0`, `SetBackground 0x7195C0`, `SetOrientation 0x719610`, `PrintString 0x71A700` — all cdecl, arg reads at `[esp+4]`; `RenderFontBuffer 0x719840` cdecl no-arg, called from vanilla `DrawBackground` after printing). Glyph quads are queued by `PrintString` into the shared SA sprite buffer and flushed by `CFont::RenderFontBuffer` (called at the end of our text pass, SEH-fenced). CFont style block `0xC71A60..0xC71A9C` (`0x3D` bytes) is snapshotted before the pass and restored in `__finally` on every exit path (same block/range as `menu_native.cpp` A16).
- **Rect path**: vertex-coloured untextured Im2D triangle list (`RwIm2DVertex[32]` + `RwImVertexIndex[48]` static arrays) via `guardedIm2DRender(NULL, rwPRIMTYPETRILIST, ..., "race_hud")`, with `SaveRawGeomStates`/`RestoreRawGeomStates`, `pipeEnterCullMode`/`pipeForceCullMode(rwCULLMODECULLNONE)`/`pipeExitCullMode`, `CPostEffects::ImmediateModeRenderStatesStore/Set/ReStore`, `_rwD3D9RenderStateFlushCache` + device state sync. Restore runs in `__finally` on success and fault.
- **Gating**: `config != NULL && raceEnable != 0 && legacyFaithful == 0 && raceHudEnable != 0`. Disabled path returns before any R06/R04 query, geometry build or draw call and emits at most one one-shot skip receipt per reason. `legacyFaithful=1` forces all HUD activity off.
- **Menu/pause gate**: reads `CMenuManager::m_bMenuActive` at verified `0xBA67A4` (`native-settings-menu-plan.md` §1.1/§4.2), SEH-wrapped, fail-closed; while the front-end/pause menu is active the HUD is not drawn (skip `paused`, one-shot).
- **Build**: `python tools/fast_build.py --fastest` — attempt 1 linked `skygfx.asi (3,175,424 B)` then failed in the deploy step with a transient `PermissionError` on `skygfx.dll` (concurrent build lock in the game dir); retry attempt 2 exit **0**, `skygfx.asi` 3,188,736 B, mtime 2026-12-25T19:25:43Z; receipt templates present in the ASI.

## 1. API (`src/race/race_hud.h`)

Constants: `RACE_HUD_API_VERSION=1`, `RACE_HUD_MAX_LINES=8`, `RACE_HUD_LINE_LEN=40`, `RACE_HUD_MAX_RECTS=8`, `RACE_HUD_MAX_VERTS=32`, `RACE_HUD_MAX_INDICES=48`, `RACE_HUD_BASE_W=640`, `RACE_HUD_BASE_H=448`, `RACE_HUD_READY_RECEIPTS_MAX=256`, `RACE_HUD_RENDER_RECEIPTS_MAX=128`, `RACE_HUD_TIME_WRAP_S=3600`, `RACE_HUD_KMH_PER_MPS=3.6f`, `RACE_HUD_MPH_PER_MPS=2.23693629f`, `RACE_HUD_SPEED_MAX_MPS=150`, `RACE_HUD_SPEED_MAX_DISPLAY=999`, `RACE_HUD_PLACE_TOTAL=2`, `RACE_HUD_CFONT_STATE_ADDR=0xC71A60`, `RACE_HUD_CFONT_STATE_SIZE=0x3D`, `RACE_HUD_MENU_ACTIVE_ADDR=0xBA67A4`.

Types (all POD):
- `RaceHudSkipReason` — `NONE, NO_CONFIG, DISABLED, HUD_DISABLED, INACTIVE, ABORTED, PAUSED, NO_SCREEN, NO_VIEW, BAD_VIEW, NO_DEVICE`.
- `RaceHudView` — `screenW, screenH`.
- `RaceHudLine` — `used, align, x, y, scaleX, scaleY, r,g,b,a, text[40]`.
- `RaceHudRect` — `x0,y0,x1,y1, r,g,b,a`.
- `RaceHudState` — generation/prepared/phase/finished/countdown/lap/lapCount/cpIndex/cpCount/place/placeTotal/units/timerMs/speedDisplay/speedMps/speedValid/routeId/timeSec; `lines[8]`, `rects[8]`; skip/fault/ready/render counters + change-only receipt signatures; speed anchors.

Functions:
- `int RaceHud_Prepare(float timeSeconds)` — config gate, pause gate, R06/R04 snapshot, layout build (base canvas), speed update; time sanitised (NaN/negative → 0, wrapped mod 3600 s); SEH-fenced; returns prepared line count (0 when gated/inactive/aborted/paused/fault).
- `int RaceHud_FillScreen(RaceHudView* out)` — reads `RsGlobal->MaximumWidth/Height`, `Scene.camera->frameBuffer` fallback; null/finite/SEH guarded; returns 1/0.
- `int RaceHud_Render(const RaceHudView* view)` — validates view/device, stale-drop check, builds rect geometry, draws rects (`guardedIm2DRender`) + text (CFont), returns element count drawn (0 if gated/empty/invalid/fault).
- `int RaceHud_RenderScene(void)` — config gate + FillScreen + Render convenience for R10.
- Queries: `RaceHud_GetState()`, `RaceHud_IsPrepared()`, `RaceHud_GetVersion()`, `RaceHud_SkipReasonName(reason)`.

## 2. Layout / budgets (base 640×448 → screen-scaled)

| element | base rect / anchor | font scale | colour |
|---|---|---|---|
| left panel | rect 18,14–210,96 | — | black a150 |
| left accent | rect 18,14–21,96 | — | light blue (172,203,241) a210 |
| `TIME mm:ss.mmm` | left x26 y18 | 0.60 / 1.15 | white |
| `LAP n/N` (only `lapCount>1`) | left x26 y50 | 0.46 / 0.90 | light blue |
| `POS 1st/2` | left x26 y70 | 0.46 / 0.90 | light blue |
| right panel | rect 468,14–622,72 | — | black a150 |
| right accent | rect 619,14–622,72 | — | light blue a210 |
| `CP n/N` (if route count > 0) | right x612 y18 | 0.50 / 0.95 | light blue |
| `NNN km/h` / `NNN mph` | right x612 y42 | 0.50 / 0.95 | white |
| banner (COUNTDOWN/FINISHED) | rect 210,112–430,148 + accent 210,112–213,148 | center x320 y119, 0.72 / 1.30 | amber (255,196,64) |

- Layout is authored once in `Prepare` in base units; `Render` multiplies x by `screenW/640` and y by `screenH/448`, and font scale by the same factors (SA `SCREEN_STRETCH_X/Y` semantics). Screen size bounded `[1, 16384]`.
- Budgets: ≤8 lines, ≤8 rects (32 verts / 48 indices) — worst case used is 6 lines / 6 rects; rect emission checks finite corners, cap bounds, 16-bit index range, screen coords clamped ±8192.
- Countdown banner alpha pulses `170..255` from sanitised time (`sin(t*4)`), finite-fallback.

## 3. Receipts (`[Race]` only, one-shot / change-only / bounded)

```
[Race] hud ready cps=<n> laps=<n> units=<km/h|mph> place=<n>/<n> flags=<n> route=<id>   (change-only, cap 256)
[Race] hud render elements=<n>                                                          (change-only, cap 128)
[Race] hud skip reason=<no_config|disabled|hud_disabled|inactive|aborted|paused|no_screen|no_view|bad_view|no_device> (one-shot per reason)
[Race] hud fault where=<prepare|build|rect|text|screen>                                 (one-shot per site)
```
No per-frame logging; disabled path emits at most one skip line per reason for the process lifetime.

## 4. Validation

### 4.1 Game process
- Before build: `MSYS_NO_PATHCONV=1 tasklist /FI "IMAGENAME eq gta_sa.exe" /FO CSV /NH` → `INFO: No tasks are running which match the specified criteria.` (exit 0).
- After build/deploy: same command → same result (exit 0).

### 4.2 Build wiring check (temp inline Python XML/path check)
- `build/skygfx.vcxproj`: XML OK; 70 ClInclude, 288 ClCompile; 0 duplicate `Include` entries; `race_hud.h/.cpp` present; (the two "missing" hits in the checker are the `Release|Win32`/`Debug|Win32` `ProjectConfiguration` entries, not file paths).
- `build/skygfx.vcxproj.filters`: XML OK; 16 ClInclude, 13 ClCompile; 0 duplicates; `race_hud.h/.cpp` present under `src` (the four "missing" hits are `Filter Include` names, not file paths).
- `git diff` for the build files shows only the two `race_hud` additions from this lane on top of pre-existing working-tree changes from other lanes.

### 4.3 Build — `python tools/fast_build.py --fastest`
- Attempt 1: shaders `0 compiled, 96 up-to-date, 0 failed`; MSBuild Release|Win32 incremental succeeded (`Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,175,424 bytes)`); deploy failed with `PermissionError: [Errno 13] Permission denied: 'E:\\games\\gtasa_skygfx_plus\\skygfx.dll'` (transient lock from a concurrent build in the shared game dir). Exit 1.
- Attempt 2 (retry): **exit 0**. Shaders `0 compiled, 96 up-to-date, 0 failed`; MSBuild Release|Win32 (incremental): success; `Output: E:\games\gtasa_skygfx_plus\skygfx.asi (3,188,736 bytes)`; deploy `ASI already deployed (3,188,736 bytes - post-build)`; `Build Summary (3.89s total)`.
- Object: `build/obj/Release/race_hud.obj` — 133,689 bytes, mtime 2026-12-25T19:25:27Z.
- ASI stat: `E:\games\gtasa_skygfx_plus\skygfx.asi` — **3,188,736 bytes**, mtime **2026-12-25T19:25:43Z**.
- ASI binary grep (each count 1): `[Race] hud ready`, `[Race] hud render`, `[Race] hud skip reason=%s`, `[Race] hud fault where=%s`, tag `race_hud`, fault tags `RaceHudFaultPrepare/Build/Rect/Text/Screen`; format templates `[Race] hud ready cps=`, `[Race] hud render elements=`, `TIME %s`, `LAP %d/%d`, `POS %s/%d`, `CP %d/%d`, `%d %s`, `km/h`, `mph`, `FINISHED`, `COUNTDOWN`; skip names `hud_disabled`, `no_screen`, `bad_view`, `no_device` present. `skygfx.map` lists `RaceHud_Prepare`, `RaceHud_Render`, `RaceHud_FillScreen`, `RaceHud_LinkAnchor` (tiny getters/receipts folded/retained via the anchor).
- Note: the shared game dir is written by parallel lanes; the first attempt's link output was superseded by the retry build, which includes the R09 TU (receipt strings confirmed in the deployed ASI above).

### 4.4 Skips / unverified
- No game boot / no `skygfx_dbg.log` runtime receipt: not requested; `raceEnable=0` default and no HUD-pass hook is installed by this lane.
- No in-game visual/screenshot or drive test: `RaceHud_Prepare/RenderScene` have no caller until R10 wires a verified HUD pass; `RenderFontBuffer` flush ordering vs vanilla `CFont::DrawFonts` and the began-camera gate for rects are analysed from exe/gta-reversed but not boot-verified.
- Speed is an estimate from the R06 tracked position/time delta (single-tick delta, smoothed 75/25); no direct vehicle speedometer field was read or byte-verified in this lane.
- Position total (`/2`) is a placeholder until R15 ranking; `place` comes from `RaceState::place` when set, else 1.

## 5. Hardening / leak / refcount / fault-cleanup pass

- **No heap / no per-frame allocation:** one static POD struct (`RaceHudState`, .bss) + two static Im2D arrays (`RwIm2DVertex[32]`, `RwImVertexIndex[48]`); no `new`/`malloc`; no C++ objects with destructors in SEH functions (`/Zc:threadSafeInit-` safe); no `std::`.
- **Bounds:** lines ≤8, line text ≤40 bytes (NUL-terminated), rects ≤8, verts ≤32, indices ≤48 (checked per quad and per draw); screen size bounded `[1,16384]`; display speed clamped `0..999`; place clamped `1..99`; lap/cp counts clamped to R06 caps; timer capped at 24 h; receipts caps 256 ready / 128 render; 11 one-shot skip reasons; routeId bounded copy.
- **Disabled path zero work:** `H_ConfigGate` runs before any R06/R04 query, geometry build or draw; `H_ClearPrepared` early-outs when already empty; one-shot skip receipt per reason. `legacyFaithful` treated exactly as disabled in Prepare/Render/RenderScene.
- **SEH fences:** Prepare core, screen fill, rect geometry build (incl. `RwIm2DGetNearScreenZ`), rect draw (`__try/__except` inside `__try/__finally`), text draw (CFont snapshot save/restore + `__try/__except` inside `__try/__finally`) and menu-active byte read (fail-closed). Faults increment `faultCount`, emit one-shot `hud fault where=...`, fail closed (return 0).
- **State save/restore (all exits):** raw D3D snapshot via `SaveRawGeomStates`/`RestoreRawGeomStates`, cull via `pipeEnterCullMode`/`pipeExitCullMode` with `cullSaved` flag, Im2D via `ImmediateModeRenderStatesStore/Set/ReStore` with `imStored` flag in `__finally`; CFont style block `0xC71A60..0xC71A9C` snapshotted before the text pass and restored in `__finally`; `guardedIm2DRender` clears `overrideIm2dPixelShader` on success and fault.
- **No resource leaks / refcounts:** zero texture/shader creation, zero COM calls/AddRef, no file handles, no game-memory writes, no hook installs; `d3d9device`, `RsGlobal`, `Scene.camera`/frameBuffer null-guarded.
- **NaN / division safety:** finite checks on time input, speed deltas, layout scales, screen coords, font scales, color values, rect corners; divisors (`dt`, `640/448` base) guarded (`dt` 4..1000 ms window, scale >0); teleport-sized deltas (>300 m or >1 s) reset the speed anchor; banner pulse finite-fallback.
- **Stale state / idempotency:** Prepare re-clears fail-closed on invalid/aborted/paused; Render drops a prepared snapshot if the race is no longer live (`H_RaceLiveNow`), clears on pause; ready receipt re-fires after a cleared state; post-finished state draws the FINISHED banner (checkpoints keep active+finished so timer/lap/cp remain queryable).
- **Menu/pause safety:** HUD is never drawn while `m_bMenuActive` (`0xBA67A4`) is set; read is SEH-fenced and fails closed.
- **Neutral style:** text uses neutral SA-native strings (`TIME`, `LAP`, `POS`, `CP`, `km/h`, `mph`, `COUNTDOWN`, `FINISHED`); no mod/product names; receipts use only the internal `[Race]` tag.

## 6. Hand-off for R10 (exact hook site needed)

No hook was installed here (no unverified HUD-pass hook; `main_hooks.cpp` out of scope). R10 should:

1. Call `RaceHud_Prepare(timeSec)` from the verified per-frame tick (alongside `RaceCore_Tick` / `RaceCheckpoints_Update` / `RaceMarkers_Prepare`), after the R06 update so the speed delta uses the new tracked position; pass accumulated monotonic seconds.
2. Call `RaceHud_RenderScene()` from the HUD pass while the scene camera is begun (same render context as R07/R08; the in-tree candidate is the `RenderEffects` intercept region after `RenderEffects_orig()` / before the HUD `CFont::DrawFonts` flush at `0x53E55F`), routed through the owning file (`src/core/main_scene.cpp`). The rect draw fails closed via `guardedIm2DRender`'s begun-camera gate (`0xC9BCC0`); the text pass calls `CFont::RenderFontBuffer` itself so strings are flushed even if called after the vanilla flush, but calling before the vanilla `CFont::DrawFonts` keeps HUD draw order identical (any earlier-queued vanilla glyphs would otherwise flush at our site).
3. For tests/alternative sites, call `RaceHud_FillScreen(&view)` then `RaceHud_Render(&view)`.
4. Remove `RaceHud_LinkAnchor` (`/INCLUDE:_RaceHud_LinkAnchor` in `race_hud.cpp`) once a real caller references `RaceHud_Prepare`/`RaceHud_RenderScene`.
5. R15 ranking should replace the 2-racer placeholder (`RACE_HUD_PLACE_TOTAL`) and feed real `place`/total through `RaceState`.

Fix type: race | Duration: 2026-12-25T19:24:41Z-2026-12-25T19:25:51Z | Files: src/race/race_hud.h, src/race/race_hud.cpp, build/skygfx.vcxproj, build/skygfx.vcxproj.filters, docs/reports/race-R09-hud.md
