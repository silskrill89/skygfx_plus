# Window black-fade lane — DEFERRED ROOT CAUSE + `[BldAlphaProbe]` at-draw receipt

Status: **root cause NOT proven; no speculative fix shipped** (root-cause-first methodology).
Lane: "building windows randomly go BLACK then fade back to transparent" (user screenshot
@pasted-image-1.png, 20:25, yellow-flash/dusk frame, grey office block + storefront glass).
Closure instrument shipped: **`[BldAlphaProbe]`** bounded at-draw live-device alpha/blend
probe in `src/render/buildingPipe.cpp` + entry fast/slow proxy in the Switch.

Write scope honoured: `src/render/buildingPipe.cpp` + this report only. No INI/config writes,
no build, no taskkill, no `E:\games` writes (game pid 19244 running). `pipeline_state.cpp`,
`postfx_*`, SSAO/`depthPrepass.cpp`, `TreeAlpha.hlsl`, vehicle/glass files untouched.

---

## 1. Evidence gap (why the root cause is deferred)

* `E:\games\gtasa_skygfx_plus\skygfx_dbg.log` starts **2026-12-28 00:26:54** (session pid
  19244). Rotated predecessors cover only **23:22 → 00:30 Dec 27/28**
  (`skygfx_dbg_2026-12-27_232706.log`, `_235151`, `_235517`, `_2026-12-28_002654`); the
  rotation keeps only four files, so the session that was running at **20:25** is gone.
  **No log covers the evidence frame.**
* `pasted-image-1.png` is not on disk in the session temp dir, the workspace, or the OpenCode
  storage dirs (`~/.local/share/opencode` has no attachment store on this machine).
* Nearest-session review (23:22–00:30) found **no receipt that fires on a black-window draw**:
  * at-draw probe samples `[BldBlack] pipe=pbr|sphere … hasAlpha=1` all read
    `blend(dev=1 src=5 dst=6)` — the correct blend state;
  * `[BldBlack] pipe=interior … hasAlpha=1 blend(dev=0)` is **post-dispatch**
    (`bldInteriorReceipt`, `bld_receipts.cpp:1359-1400`, runs *after* the Switch dispatch) —
    exit state of the cb, not at-draw;
  * `tex='kit_windo_12' tac=1 hasAlpha=0 blend(dev=0)` is a window texture drawn unblended
    *by design* (TAC_OPAQUE + no vertex alpha) with healthy inputs (vsLum 0.52..1.0,
    ambient 0.522);
  * `[PipeAlpha] entry resync … test=0` (~25 samples/run, documented at
    `buildingPipe.cpp:1684-1699`) = device alpha-test-off drift at building entry, repaired
    by the slow path (`pipeline_state.cpp:1400-1405`);
  * no `*_restore_fault` SEH receipts in any log (paired raw restores completed);
  * device `[RESET]` occurs only at session start (gen 0→1), never mid-session.
* `[BldBlack] verdict=black-tex` is a *classification* (`TAC_OPAQUE` + healthy diffuse path,
  `bld_receipts.cpp:1042-1075`), **not** proof the texels are black.

## 2. Static trace of the window path (every candidate examined)

Window = alpha-blended building mesh. PS output alpha `saturate(diff.a * IN.color.a)`
(`shaders/ps/VehiclePBR_Modern.hlsl:1354`); rgb = texel × vertex colour (ambient+prelight) +
spec + cluster + env.

| Candidate | Verdict in current tree | Where |
|---|---|---|
| Blend enable leaked OFF at an alpha window (opaque dark glass = black) | **Defended**: `buildingPipe_setVertexAlpha` pins `ALPHABLENDENABLE` L1+L2+L3 unconditionally per mesh; called by all four cbs | `buildingPipe.cpp:1220-1240`, calls `:2446/:2893/:3371/:4583` |
| Stage-0 wrong texture (foreign bind behind dedupe) | **Defended**: dedupe verify against live device (`GetTexture`), forced bind on mismatch | `bld_material.cpp:503-541` |
| TAC verdict flip (OPAQUE → blend off) | Deterministic per texture, cached; OPAQUE keeps blend when vertex alpha exists; `LockRect` fail → UNKNOWN, not cached | `texalpha.cpp:307-309, 320-488`; `buildingPipe.cpp:4061-4087`, `:4577` |
| Ambient / VS colour collapse | Floored chain (`bldFloorAmbient`, rawAmb never < 0.202 in logs), VS headroom blend, `[BldBlack]` floor receipt | `buildingPipe.cpp:4819-4844`, `shaders/vs/buildingPBRVS.hlsl:130-146` |
| Sky tint / IBL darkening | Bounded multiplicative hue ratio `[~0.5..2]` or white on dead/NaN sample — cannot go black | `VehiclePBR_Modern.hlsl:246-269` |
| Env / sky reflection loss | y-branch additive + `Content()` gate, z-branch `Content`-gated lerp; dead s1/s3 = no-op | `VehiclePBR_Modern.hlsl:1304-1343` |
| Device reset leaving D3D defaults (src=ONE, dst=ZERO) while pin epoch unchanged | Resets observed only at session start (gen0/gen1); no mid-session resets in logs | `[RESET] enter gen=` lines |
| PostFX raw-geom restore disagreeing with caches | Restore now replays via `pipeDeviceStateSet` (L1+L2+L3+epoch); `BLENDOP`/SRC/DST sanitised | `postfx_utils.cpp:279-420` |
| Prepass / env-capture / PS2-env-bracket raw writes | All paired save/restore; no fault-skip receipts in logs | `depthPrepass.cpp:608,771`; `env_capture.cpp:206-236, 249-254`; `buildingPipe.cpp:2529-2586` (pre-insert) |
| TAC `ALWAYS` / cutout alpha-test policy | Per-draw save/restore through all three layers | `buildingPipe.cpp:5083-5169` |
| `pipeForceAlphaBlock` / IBL re-assert | Pins all 12 alpha states, `pipeDeviceStateSet` | `buildingPipe.cpp:1893-2040`, `:3982-4052` |

**Result:** every candidate mechanism is defended by existing machinery; no file:line can be
named as the cause with the evidence available.

## 3. The documented soundness gap this lane identified (not proven to be THE cause)

`pipeEnterAlphaMode` (`pipeline_state.cpp:1277-1499`):
* slow path canonicalises `SRCBLEND=5`, `DESTBLEND=6`, `BLENDOP=ADD`, blend `FALSE`, alpha
  test `TRUE` and read-back-pins the **live device** (`:1348-1457`);
* **fast path** (`:1311`) returns before any of that. Its predicate `PipeAlphaPinHolds`
  (`:1264-1275`) checks **epoch + rw tuple + L2 raw-only block only — never the live
  device.** `PipeAlphaPinRawHolds` (`:1249-1258`) reads the RW driver cache
  (`RwD3D9GetRenderState`), not the device.
* The codebase's own comment documents the consequence (`buildingPipe.cpp:1673-1678`):
  the driver flush is `applied[]`-gated and "can never repair a device that drifts behind an
  unchanged cache". Sanctioned raw writers bump `pipeRawEpoch()`; un-cooperative
  `d3d9device->SetRenderState` writers exist (e.g. `depthPrepass.cpp:608,771`,
  `env_capture.cpp:228-229`, the PS2 env bracket `buildingPipe.cpp:2529-2586`), all paired
  in the current tree — so the hole is *conditional on an unpaired/divergent raw write*,
  which the receipts cannot confirm or exclude without a live at-draw read.
* Per-mesh `buildingPipe_setVertexAlpha` re-pins `ALPHABLENDENABLE` at L3, **but
  `SRCBLEND`/`DESTBLEND`/`BLENDOP`/alpha-test are never re-asserted per mesh.** A device
  pair such as `src=ONE dst=ZERO` (Im2D copy semantics) makes an alpha window draw opaque
  (alpha ignored → dark glass texels = solid black) until the next slow-path repair, after
  which SMAA history fades the black away — the observed symptom shape, not proven fact.

The exact fast/slow boolean is **not reachable from `buildingPipe.cpp`**: `PipeAlphaPinHolds`
and `s_alphaPin` are file-static in `pipeline_state.cpp` (outside this lane's write scope).
Reachable and recorded instead: `pipeRawEpoch()` (before/after the enter call) and
`pipeAlphaRawBlockClean()` (L2 raw-only block vs canonical), plus the live device tuple
right after the entry repairs.

## 4. What was shipped: `[BldAlphaProbe]` (read-only diagnostic)

`src/render/buildingPipe.cpp`:
* `struct BldAlphaEntrySnap` (`:1779`) + `bldAlphaProbeDevice` (`:1790`, reads
  `d3d9device->GetRenderState` for `ALPHATESTENABLE, ALPHAFUNC, ALPHAREF, SRCBLEND,
  DESTBLEND, BLENDOP`) + `bldAlphaEntryCapture` (`:1807`).
* Switch entry snapshot (`:5342` epoch read before `pipeEnterAlphaMode()`; `:5370` capture
  **after** `pipeForceAlphaBlock()`), so every callback's probe line carries the entry state.
* `bldAlphaDrawProbe` (`:1821`) called immediately **before** the draw in all four callbacks:
  `:2600` (PS2/IV), `:2982` (Xbox), `:3423` (Sphere), `:5186` (PBR, after the alpha-test
  policy block so it reports the exact at-draw state).
* Only `hasAlpha=1` draws read the device (opaque walls pay nothing). Cost bounds: ≤8 probed
  draws/frame (`BLD_ALPHA_PROBE_PER_FRAME`, 6 device gets each, ≤48/frame), **change-triggered**
  (identical tuple emits nothing), first 8 changes unthrottled, everything after through the
  global 2 s `dbglog_throttle("BldAlphaProbe")` window. Not `bldDiagHot`-gated, so it fires
  in a stock-INI repro run.

### Receipt format

```
[BldAlphaProbe] pipe=<pbr|sphere|ps2|iv|xbox> tex='<name>' hasAlpha=1
  dev(atest= afunc= aref= src= dst= op=)
  rw(src= dst= vtx=)
  entry(valid= epoch=<pre>-><post> rawClean=<0|1> dev atest= afunc= aref= src= dst= op=)
  change=<n> emitted=<n> frame=<n>
```

### Reading it when the bug reproduces

| Observation at an `hasAlpha=1` window draw | Meaning |
|---|---|
| `dev(src=5 dst=6 op=1)` `dev atest=1` | state healthy at draw → cause is **pixel-side** (texel/vertex colour/lighting), not state |
| `dev(src=1 dst=2)` … | leaked ZERO/ONE or ONE/ZERO Im2D pair → window opaque/alpha-ignored |
| `dev(src=5 dst=6 op=5)` (REVSUBTRACT) or `op=6` | leaked BLENDOP (`REVSUBTRACT` = dst − src·srcA → dark glass) |
| `dev(dst=5/4/…)`, `src` ≠ 5, `dst` ≠ 6 | leaked blend pair → source is whichever raw writer did not bump the epoch |
| `dev atest=0` | device alpha-test OFF at draw (cutout texels draw solid black) |
| `entry(epoch=<n>-><n> rawClean=1 dev src=1 dst=2 …)` while `rw(src=5 dst=6)` | **fast-path skipped a device drift** (the hole in §3) → fix is to validate the live device (or bump the epoch at the offending raw writer) |
| `entry(epoch=<n>-><m>)` with device canonical in `entry(...)` | slow path ran → drift began **inside** the callback; the `dev(...)` of the first changed line names what changed before the draw |

## 5. Decision and closure plan

* **No speculative fix.** The deployed ASI (pre-fix-A/B build) and today's changes are not
  implicated by any receipt; a fix chosen without an observed bad state would violate the
  root-cause-first rule.
* **Closure plan**:
  1. Build + deploy a binary containing `[BldAlphaProbe]` (builder/orchestrator action).
  2. Reproduce the dusk window-black-fade frame with a stock-INI run; keep the log covering
     the repro.
  3. Read `[BldAlphaProbe]` change lines around the black frame and apply the §4 table.
  4. Name the file:line owner (likely `pipeline_state.cpp:1311/1264-1275` fast path, or the
     offending un-bumped raw writer), then land **one** fix in that defect class:
     either extend the fast-path predicate to validate the live device pair, or route the
     offending raw writer through `pipeL3Set`/`pipeDeviceStateSet` (epoch bump), or
     per-mesh canonical pin of the blend pair in `buildingPipe_setVertexAlpha`.
  5. Re-run the same corner; `[BldAlphaProbe]` should show `dev(src=5 dst=6 op=1)` on the
     frames that previously read black.

## 6. Validation (this lane)

* `cl /Zs /c /W3` on `src\render\buildingPipe.cpp` (VS2022 Enterprise x86, vcxproj Release
  includes/defines, temp bat `%TEMP%\opencode\chk_buildingpipe.bat`): **CL_EXIT=0**, only the
  pre-existing `C4005` `_CRT_SECURE_NO_WARNINGS` macro-redefinition warning
  (`src\skygfx.h(2)`).
* Negative control: copy of the TU with an injected syntax error
  (`%TEMP%\opencode\bad_buildingPipe.cpp`, same bat) → `CL_EXIT=2`, `error C2059`.
* HLSL untouched → `--check-shaders` not run. No build/deploy/taskkill/`E:\games`/INI writes.

Fix type: window black-fade — deferred root cause + at-draw alpha probe | Duration: ~1 investigation + probe session | Files: src/render/buildingPipe.cpp, docs/reports/window-black-fade.md
