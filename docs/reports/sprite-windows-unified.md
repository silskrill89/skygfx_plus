# Sprite windows unified

Scope: the three overlapping "window" concepts around the glow/sprite path.

Files read (read-only, no source changed):

- `src/render/coronaShield.cpp` (+ `.h`) - CCoronas window, CPointLights body window, CClouds flag, frame-boundary close.
- `src/render/spriteFlushShield.cpp` (+ `.h`) - buffered-sprite flush capture/close, window-close resync.
- Consumers: `src/core/main.cpp` (`effectsForceAlphaBlock`, `RenderEffects_hook`, CClouds hygiene), `src/render/zstate.h` (depth-id ownership).

Line numbers are from the current tree.

---

## 1. State map

### 1.1 Corona / point-light side (`coronaShield.cpp`)

| State | Storage | Writers | Readers |
|---|---|---|---|
| `g_inCoronasRender` | global bool (`:144`) | `CoronaWindow_Open` = true (`:932`, called from BOTH CCoronas `:1667` and CPointLights `:1494`); `spriteWindowCloseResync` = false (`spriteFlushShield.cpp:665`); `CoronaWindow_Close` = false (`:964`) | `coronaShieldWindowActive` (`:369`); `spriteProducerWindowActive` (`:1827`); `effectsForceAlphaBlock` (`main.cpp:2317`); `[FlushDraw]`/`[PtLightWin]` probes; `spriteFlushEntryDepthContract` (`spriteFlushShield.cpp:870`) |
| `g_inPointLightsRender` | global bool (`:146`) | CPointLights hook: true at entry (`:1502`), false in `__finally` (`:1625`); `CoronaWindow_Close` = false (`:975`) | `spriteProducerWindowActive`; `spriteFlushEntryDepthContract`; probes; frame-close leak log (`:969-974`) |
| `g_inCloudsRender` | global bool (`:145`) | `spriteProducerWindowClouds` = derived from depth (`:1843`) | `spriteProducerWindowActive`; `[FxAlphaGate]` log |
| `g_coronaBodyDone` | global bool (`:147`) | `CoronaWindow_Open` = false (`:931`); CCoronas hook = true AFTER body (`:1751`); CPointLights hook = true BEFORE body (`:1496`); `spriteWindowCloseResync` = false (`spriteFlushShield.cpp:666`); `CoronaWindow_Close` = false (`:965`) | `spriteWindowCloseResync` (consume gate, `spriteFlushShield.cpp:663`); probes |
| `s_cloudsWindowDepth` | static int (`:151`) | `spriteProducerWindowClouds` +-1 (`:1837-1841`); `CoronaWindow_Close` = 0 (`:980`) | `spriteProducerWindowClouds` |
| `s_pointLightWindowDepth` | static int (`:159`) | CPointLights entry: save entry, ++ capped 0x7FFF (`:1506-1508`); body-exit `__finally`: **restore entry value** (`:1624`); `CoronaWindow_Close` = 0 (`:976`) | `coronaShieldWindowActive` (`:369`); `[PtLightWin]` probes; frame-close leak log |
| `s_coneReceiptDone` | static bool (`:164`) | cone receipt sets true (`:1272`); `CoronaWindow_Close` = false (`:968`) | cone receipt (`:1271`) |
| `s_zTimelineArmed/Done/LastZen/LastZf` | statics (`:108-111`) | `coronaZTimelineArm` (`:114`), `coronaZTimeline` (`:124`), frame close disarms (`:994-995`) | `[ZTimeline]` logging only |
| `s_coronaWinCurCam`, `s_coronaWinSceneCam`, `s_coronaWinCamValid` | statics (`:175-177`) | `CoronaWindow_Open` first-open-wins (`:936-940`); `coronaWindowCameraRestore` consumes at frame close (`:895-916`) | camera net |
| `g_coronaPreValid` + `g_coronaPre*` + `s_coronaPre*` | globals/statics (`:182-213`) | family capture at CCoronas entry, only when `!g_coronaPreValid` (`:1675-1687`); `CoronaWindow_Close` = false (`:1006`) | exit restore (`:660-792`), frame close (`:794-861`), receipts |
| `s_coronaWinFamily[]` | static table (`:866-877`) | - | capture loop (`:1684-1686`), exit loop (`:1786-1788`), close loop (`:989-991`) |
| `CoronaPtLightSnapshot pre` | stack local (`:1476`) | CPointLights body capture (`:1514-1564`), replayed `__finally` (`:1631-1632`) | body replay (`:1356-1433`) |

### 1.2 Flush side (`spriteFlushShield.cpp`)

| State | Storage | Writers | Readers |
|---|---|---|---|
| `s_spriteFlushState` | static `SpriteFlushState` (`:63`) | `SpriteFlushShield_Capture` outermost (`:94-238`); mutated by `SpriteBlendContract` (`:344-433`) and the REPLACE rewrite (`:507-516`); replayed by `spriteFlushShieldReplay` (`:482-598`) | replay, receipts |
| `s_spriteForceDepth` | static int (`:64`) | `Capture` post-increment (`:103`); `Close` pre-decrement (`:607`) | `SpriteFlushShield_IsOpen` (`:615`); replay gate; `spriteFlushEntryDepthContract` (`:870`); probes |
| `s_flushCapCurCam`, `s_flushCapSceneCam` | statics (`:73-74`) | `Capture` outermost (`:111-112`); `spriteFlushCameraRestore` consumes (`:456-474`) | camera net |

### 1.3 Externals consumed across TUs

`spriteFlushShield.cpp` re-declares `g_inCoronasRender`, `g_coronaBodyDone`, `g_inPointLightsRender` (`:645-647`) instead of including `coronaShield.h`, and writes the first two (`:665-666`). `main.cpp` reads the flags at `:2317-2322`, opens/closes the clouds window at `:2801/:2803` and `:2948/:2958`, and calls `CoronaWindow_Close()` at `:2422`.

---

## 2. Conflicts found

**C1 - Two owners of the same close.** `g_inCoronasRender` is closed by the flush resync (`spriteFlushShield.cpp:665`) and by the frame close (`coronaShield.cpp:964`), and opened by two different producer kinds through one `CoronaWindow_Open`. The flush close is documented to hit the FIRST flush after `g_coronaBodyDone` (`:152-158`), i.e. mid-body for CPointLights, which flushes more than once (fog cone batch, then glow dots).

**C2 - `g_coronaBodyDone` means opposite things.** CCoronas sets it AFTER its body (`:1751`); CPointLights sets it BEFORE its body (`:1496`) because the tail flush runs inside `orig`. Four writers (`:931`, `:1751`, `:1496`, `:965`/`spriteFlushShield.cpp:666`). The first CPointLights flush therefore consumes it and clears `g_inCoronasRender` while the body still draws - which is exactly why `s_pointLightWindowDepth` was added as a second witness (`:152-158`).

**C3 - Five window witnesses with five reset policies.** `g_inCoronasRender` (bool), `g_inPointLightsRender` (bool), `g_inCloudsRender` (bool), `s_pointLightWindowDepth` (save/restore, `:1506/:1624`), `s_cloudsWindowDepth` (increment/decrement, `:1837-1843`), plus `s_spriteForceDepth` (increment/decrement, `spriteFlushShield.cpp:103/607`). The frame close force-zeros the point-light and clouds counters (`:976/:980`) but does NOT touch the flush depth or its snapshot - an asymmetric leak policy.

**C4 - Double-park guard: the frame net and the body net both own `s_pointLightWindowDepth`.** The body exit restores the entry value instead of decrementing, explicitly because the frame close can zero the counter mid-body (`:1619-1624`). Two owners of one counter, reconciled by save/restore rather than by ownership.

**C5 - Overlapping snapshots inside one frame.** The CCoronas capture (`s_coronaWinFamily`) and the flush capture (`SpriteFlushState`) snapshot the same blend/depth/alpha-test/raw states from the same device, nested: the flush that rasterises the corona batch captures the additive block the corona shield just set. Correctness depends on ordering: flush close (`:1023-1028`) must run before the window resync (`:1031`), and the flush close replays the additive block back unless it was a captured REPLACE (`:507-516`).

**C6 - Four restore policies for one state family.**
- CCoronas exit (`coronaShield.cpp:662-678`): ALPHABLEND replays capture; SRC/DST/BLENDOP pinned canonical.
- Flush close (`spriteFlushShield.cpp:482-598`): everything replays capture (REPLACE rewritten canonical).
- Window resync (`:660-707`): blend/src/dst/op/zwrite pushed canonical a second time.
- Frame close (`coronaShield.cpp:795-843`): blend pinned canonical, alpha-test/raw replay capture, depth contract + ZWRITE capture.

**C7 - Two `ZWRITE` restore implementations with different flush discipline.** `coronaShield.cpp:548-571` (`spriteRestoreZWrite`, static) writes L1, L2, L3 with NO `_rwD3D9RenderStateFlushCache`; `spriteFlushShield.cpp:275-295` (`SpriteRestoreZWrite`, exported) parks L1/L2, FLUSHES, then pins L3. Same consensus guard, different outcome when L2 has pending writes. Under `CORONA_HAS_ZSTATE` the corona path bypasses both (`:834`).

**C8 - Four depth-contract helpers, one contract.** `spriteEnforceDepthContract` (`coronaShield.cpp:516-538`), `coronaForceDepthTest` (`:280-346`), `SpriteEnforceDepthContract` (`spriteFlushShield.cpp:245-262`), `spriteFlushEntryDepthContract` (`:867-885`), plus read-only `coronaAssertDepthAtDraw` (`:87-97`). `SpriteEnforceDepthContract` writes `D3DRS_ZENABLE/ZFUNC` through `pipeDeviceStateSet` directly, violating the `zstate.h` contract ("ONLY sanctioned writer ... outside game code"). The flush replay also hand-writes the depth pair (`spriteFlushShield.cpp:523-536`).

**C9 - Shield-active predicates disagree.**
- `coronaShieldWindowActive` = `g_inCoronasRender || s_pointLightWindowDepth > 0` (`coronaShield.cpp:369`) - no flush latch.
- `spriteFlushEntryDepthContract` gate = `g_inCoronasRender || g_inPointLightsRender || s_spriteForceDepth > 0` (`spriteFlushShield.cpp:870`) - no point-light depth.
- `spriteProducerActive` = three flags + flush latch (`coronaShield.cpp:1827-1828`).
- `main.cpp:2317` adds `|| g_inCoronasRender` on top of the predicate that already includes it.
So the per-draw shield ignores the flush latch, the flush depth gate ignores the point-light depth witness, and the frame gate treats them differently.

**C7b - Camera nets duplicated.** `s_coronaWin*` (`coronaShield.cpp:175-177`) consumed at frame close vs `s_flushCap*` (`spriteFlushShield.cpp:73-74`) consumed at outermost flush close; two receipts (`[CoronaCam]`, `[FlushCam]`), same one-directional rule.

**C10 - Capture validity doubles as nesting guard.** `captureOwned = !g_coronaPreValid` (`coronaShield.cpp:1675`). Because the window is never closed at CCoronas exit (`:1814-1818`), a second sequential (non-nested) CCoronas::Render in the same frame cannot capture - its exit restore replays the first window's snapshot. Only the frame close clears validity (`:1006`).

**C11 - INI gates are asymmetric.** Flag lifecycle is ungated, but restores are gated: `coronaBlendShield` (`:393`, `:1511`), `spriteStateShield` (`:439`), `spriteFlushShield` (`spriteFlushShield.cpp:669`, `:900`, `:1045`). A disabled shield still opens/closes windows and still consumes `g_coronaBodyDone`.

**C12 - Receipt/throttle fragmentation.** Depth repair is logged under `corona_depth`, `corona_depth_draw`, `corona_depth_fail`, `corona_depth_exit`, `sprite_depthfix`, `flush_z`; windows under `ptlight_win_enter/exit`, `[ZTimeline]`; cameras under `corona_cam`, `flush_cam`. The shared `corona_depth` tag is consumed by several callers (`coronaForceDepthTest`).

**C13 - Naming lies.** `g_inCoronasRender` is also set by CPointLights (`:1494`); `effectsForceAlphaBlock` defers point-light draws under a "coronas" flag.

---

## 3. Unified API

Proposed: `src/render/spriteWindow.h` (+ `.cpp`). One manager, adapters keep every current symbol working.

```cpp
// spriteWindow.h - ONE window manager for the glow/sprite producers and the
// buffered-sprite flush. Depth-counted open/close by kind, one canonical
// snapshot per kind, one close replay policy, one receipt format.
#pragma once
#include <d3d9.h>
#include <rwcore.h>
#include "zstate.h"

enum SpriteWindowKind {
    SWIN_CORONAS = 0,   // CCoronas::Render producer body
    SWIN_POINTLIGHTS,   // CPointLights::Render producer body
    SWIN_CLOUDS,        // CClouds::Render body
    SWIN_FLUSH,         // buffered-sprite flush (0x70CF20 / 0x701FE9)
    SWIN_KIND_COUNT
};

// ---- depth-counted lifecycle (the only writers of window state) ----------
void SpriteWindow_Open (SpriteWindowKind kind, const char *why);
void SpriteWindow_Close(SpriteWindowKind kind, const char *why); // one level
int  SpriteWindow_Depth(SpriteWindowKind kind);
bool SpriteWindow_IsOpen(SpriteWindowKind kind);
// Producer predicate: CORONAS|POINTLIGHTS|CLOUDS|FLUSH open (replaces the
// four-way OR and every hand-rolled variant of it).
bool SpriteWindow_ProducerActive(void);
// Frame boundary: the ONE leak policy. Force-releases every kind still open
// (receipted), runs the close replay, restores the camera net.
void SpriteWindow_FrameClose(void);

// ---- body-done hand-off (replaces g_coronaBodyDone) ----------------------
void SpriteWindow_BodyDone(SpriteWindowKind kind);   // armed by the producer
bool SpriteWindow_TakeBodyDone(SpriteWindowKind kind); // consumed by one close

// ---- one canonical snapshot per kind -------------------------------------
struct SpriteWindowState {
    // blend family (L3 device values; L1/L2 mirrors kept for the replay)
    DWORD blendEn, srcBlend, dstBlend, blendOp;
    RwUInt32 rwBlendEn, rwSrcBlend, rwDstBlend;
    // depth family - zstate.h owns the writes
    ZState depth;
    // alpha test + raw-only
    DWORD alphaTest, alphaFunc, alphaRef, sepAlpha, colorWrite;
    RwUInt32 rwAlphaFunc, rwAlphaRef;
    // flush-kind extras (geometry AddRef balanced by Replay)
    RwRaster *rwStage0Raster;
    DWORD stage[8][6];
    DWORD fvf; void *stream0; void *indices; UINT streamOff, streamStride;
};
// Captures at the OUTERMOST open of the kind; nested opens keep the outer
// snapshot (replaces g_coronaPreValid's dual role as nesting guard).
void SpriteWindow_Capture(SpriteWindowKind kind);

// ---- ONE close replay policy --------------------------------------------
// Per kind, fixed order: blend (capture; a captured REPLACE rewritten to the
// canonical normal-alpha block) -> alpha test/raw (capture) -> depth pair
// (capture only when it is a real 3D pair, else canonical) -> ZWRITE
// (capture, cross-layer consensus guard) -> canonical depth contract
// (ZState_ForceDepthTest) -> flush extras -> camera net LAST.
void SpriteWindow_Replay(SpriteWindowKind kind, const char *why);

// ---- the ONE depth contract ----------------------------------------------
void SpriteWindow_EnforceDepthContract(SpriteWindowKind kind, const char *why);

// ---- receipt: [SpriteWin] kind=%s ev=%s depth=%d why=%s ... ---------------
// One throttle tag ("spritewin") + one first-latch per event kind.
```

Policy table (one row per kind, the same shape as today's `s_coronaWinFamily[]` but for capture/replay/frame-close at once):

| kind | capture at | depth replay policy | blend replay | frame-close leak policy |
|---|---|---|---|---|
| CORONAS | outermost open | capture if real 3D pair else canonical | capture, REPLACE->canonical | force-release, replay |
| POINTLIGHTS | outermost body open | capture if real 3D pair else canonical | capture, REPLACE->canonical | force-release, replay |
| CLOUDS | open | none (flag only) | none | clear |
| FLUSH | outermost flush | capture verbatim (font/Im2D may be z-off) | capture, REPLACE->canonical | force-release + geometry Release |

### Adapters (keep both files' call sites working)

| Today | Adapter |
|---|---|
| `CoronaWindow_Open()` (`coronaShield.cpp:926`) | `SpriteWindow_Open(SWIN_CORONAS, "CCoronas")`; the CPointLights hook additionally `SpriteWindow_Open(SWIN_POINTLIGHTS, "CPointLights")` |
| `CoronaWindow_Close()` (`:953`, called `main.cpp:2422`) | `SpriteWindow_FrameClose()` |
| `spriteWindowCloseResync()` (`spriteFlushShield.cpp:661`) | `SpriteWindow_TakeBodyDone(SWIN_CORONAS)` + `SpriteWindow_Close(SWIN_CORONAS, "flush")` + optional canonical resync |
| `g_coronaBodyDone` | `SpriteWindow_BodyDone/TakeBodyDone` |
| `g_inCoronasRender`, `g_inPointLightsRender`, `g_inCloudsRender` | derived accessors over the depth array; keep `extern bool` mirrors updated until step 5 |
| `SpriteFlushShield_Capture/Close/IsOpen` | `SpriteWindow_Capture/Close/IsOpen(SWIN_FLUSH)` |
| `SpriteEnforceDepthContract()` | `SpriteWindow_EnforceDepthContract(SWIN_FLUSH, "flush")` |
| `spriteEnforceDepthContract(p)` | `SpriteWindow_EnforceDepthContract(SWIN_CORONAS, p)` |
| `spriteProducerWindowClouds(on)` | `SpriteWindow_Open/Close(SWIN_CLOUDS, "CClouds")` |
| `s_spriteForceDepth` | `SpriteWindow_Depth(SWIN_FLUSH)` |
| `s_pointLightWindowDepth` | `SpriteWindow_Depth(SWIN_POINTLIGHTS)` (body exit closes ONE level; the frame net force-releases) |

---

## 4. Migration order (green at every step)

Gate for every step: `python tools/fast_build.py`, then log-diff `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` against a pre-change baseline. Signatures that must not change: `[FlushShield] capture/restore` counts, `[PtLightWin] enter/exit` depth parity (depth 0 after every body), `[CoronaDepthExit] ... OK` count with zero `[CoronaDepth] STILL DRIFT`, and no new `[SpriteWin] PARITY` line. Each step is one commit, revertible, old API still callable.

0. **Land the manager in shadow mode.** `spriteWindow.h/.cpp` with the kind enum, depth array, snapshot struct, receipt. No call-site change. Both files call `SpriteWindow_Shadow(kind, open)` next to their own bookkeeping; a `PARITY` receipt fires when the manager and the legacy state disagree. Build must be green with zero PARITY lines over a play session.
1. **`spriteFlushShield.cpp` first** - it is the leaf: one depth int, one snapshot, hooks are innermost, API already exported. Replace `s_spriteForceDepth` with `SWIN_FLUSH` depth and `s_spriteFlushState` with the manager snapshot. `SpriteFlushShield_*` become thin adapters. Green check: identical `[FlushShield]` receipts, geometry AddRef balance unchanged (no `D3D` leak counter movement).
2. **Point-light body window** (`coronaShield.cpp`): `s_pointLightWindowDepth` + `g_inPointLightsRender` -> `SWIN_POINTLIGHTS`, body exit closes one level (no more save/restore of the entry value), the frame-close force-zero special case deleted (manager leak policy). Green check: `[PtLightWin] exit depth=0` for every body, no `stuck point-light window` line.
3. **CCoronas window** (`coronaShield.cpp`): `g_inCoronasRender`, `g_coronaBodyDone`, `s_coronaWinFamily` and `CoronaPtLightSnapshot` -> `SWIN_CORONAS` snapshot + `BodyDone`. Move `g_inCoronasRender = false` out of `spriteWindowCloseResync` into the manager close. Green check: `[CoronaExit]` one-shot line identical, `[CoronaDepthExit]` verdicts unchanged, deferred-batch behaviour (SilentPatch) unchanged: window must still survive `CCoronas::Render` return.
4. **CClouds**: `s_cloudsWindowDepth` -> `SWIN_CLOUDS`; delete the static and `g_inCloudsRender`'s writer.
5. **`main.cpp`**: replace the `extern bool` reads (`effectsForceAlphaBlock:2317`, `[FxAlphaGate]`) with the accessors; delete the redundant `|| g_inCoronasRender`.
6. **Camera nets**: one frame snapshot taken at the first producer open, consumed by the frame close; the flush net only runs when no frame snapshot exists. One receipt (`[SpriteCam]`).
7. **Depth contract**: one `SpriteWindow_EnforceDepthContract` routed through `ZState_*`; delete `spriteEnforceDepthContract`, `SpriteEnforceDepthContract`, the write legs of `coronaForceDepthTest` (keep its read-back receipt), and the hand-written depth pair in the flush replay. This fixes C8's `pipeDeviceStateSet` violation.
8. **Receipts**: one `[SpriteWin]` format and throttle tag; delete the old tags (`corona_depth*`, `sprite_depthfix`, `flush_z`, `flushshield_reapply`, `ptlight_win_*`, `corona_cam`, `flush_cam`, `[ZTimeline]` folded into the manager's debug level).

Rationale for the order: leaf first (flush), then the smallest producer window (point lights), then the largest (coronas), then consumers (`main.cpp`), then the two shared nets (camera, depth contract), then logging. Each earlier step reduces the number of writers the next step has to reason about; no step requires changing a hook address or install order.
