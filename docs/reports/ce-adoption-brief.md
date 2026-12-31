# CE adoption brief - top 5 not-yet-landed CryEngine items

Date: 2026-12-22. Status: implementation brief (this document lands no code).

Scope: the CryEngine layer of `docs/plans/upgrade-ladder.md` §2.1, briefed against the
14 `cryengine-*.md` survey reports. One item per section; each carries the report anchor,
the exact formula or mechanism, the live target in this tree, the register/slot budget,
the proof that will be demanded, the risk and the median.

## 0. Selection rule and landed rows

Selection rule: the ladder already encodes priority (milestone order, then row order,
then the hard-dependency rules in `upgrade-ladder.md` §3.1), so "top 5" is the first five
CE rows **not** marked landed in the §2.1 status notes, read in ladder order. Nothing was
hand-picked.

That yields: **CE-01, CE-02, CE-04, CE-07, CE-10**.

Rows already marked landed and therefore **not** briefed (each would otherwise have
appeared in this list):

| Row | Landed as (status note) | What is done | Not done |
|---|---|---|---|
| CE-03 | `upgrade-ladder.md:161` | `ColourFilterDesc {id, name, psName, pass}` + `s_colourFilterDescs[]`, compile-time coverage `static_assert`, `FindColourFilterDesc`, `ColourFilterDescTableOK` (`postfx.cpp:6007-6087`, `:6484`, `:6101`) | The pass table is a descriptor table; it is not yet the P3 input/output-mask walk. CE-01's receipt half can hang off it. |
| CE-05 / CE-06 | `upgrade-ladder.md:163` | `pipelinecommon.cpp` split into role TUs: `pipeline_ambient.cpp` (510), `pipeline_ibl.cpp` (47), `pipeline_lights.cpp` (156), `pipeline_shaders.cpp` (321), `pipeline_state.cpp` (1445), `pipeline_transform.cpp` (444); `pipelinecommon.cpp` down to 156 lines | The CE-06 variant-key struct is not evidenced by the note; treat the *row* as landed per the note, and re-open only through a new ladder row, never by duplicating CE-06 here. |
| CE-08 | `upgrade-ladder.md:156` | `shaders/include/quality.hlsli` with `SKYGFX_QUALITY` tiers and the `SFX_*` table | - |
| CE-09 | `upgrade-ladder.md:162` | Generic preset adapter backing reflection/radiosity/IV/water groups (`debugmenu_ui.cpp:1489-1602`, `:1648`, `:1872`, `:2026`, `:2178`) | - |
| CE-16 | `upgrade-ladder.md:157` | SSS profile gated on `SFX_SSS`; `SSS_Blur` 341 -> 93 instructions at LOW, 38 -> 6 `texld` | - |
| CE-61 | ladder table `:133` (KEEP) | Shader source dependency hash already in `fast_build.py` | - |

Two status notes have no CE row ID and are recorded here only so a later lane does not
re-port them by accident:

- `upgrade-ladder.md:158` - exact CE sRGB encode in `TonemapPass.hlsl` (+3 slots, max
  error 5.548/255 -> 0). This overlaps the CE sRGB half of CE-39 / R-03; it is not full
  CE-39 (grading owner) and not R-03 (grade-before-gamma order).
- `upgrade-ladder.md:159` - UN4 material classification: one TAC decider in
  `texalpha.{h,cpp}`, shared name table `g_brdfNameRules` (`brdfLibrary.h:661`),
  `MaterialRecord` (`skygfx.h:1185`) as the primary cache behind
  `GetSurfaceTypeFromMaterial` (`brdfLibrary.h:878`), `TexInfo::alphamode` removed,
  `building_materials.h` archived. This is CE-25/CE-26 in substance without their IDs; do
  not re-do the storage/classification half, the remaining CE-25 work is the shader
  consumer side.

Anchor-drift warning carried from `cryengine-prior-knowledge.md` §0: every `file:line`
anchor in the CE reports was resolved against the tree as of 2026-12-20 and this tree
moves. Each target below is given as a **symbol** first and a line second; re-resolve by
symbol before editing.

---

## 1. CE-01 - State-block restore primitive, canonical reset, pass-boundary receipts

Report anchor: `cryengine-d3d9-renderer.md` §3 P1, P9, P10.
Ladder: U0, effort M, target `src/render/statecontract.{h,cpp}`, `src/render/postfx.cpp`.

### What it changes

Three related gaps in state ownership:

1. **Restore.** `StateTxn` today hand-captures 14 base columns across three layers into
   `l1[]`, `l2[]`, `l3[]` plus a `captured` bitmask and `l3Valid[]`
   (`src/render/statecontract.h:120-145`; capture/restore in `statecontract.cpp`,
   `scCapture` / `stateTxnEnd`). It cannot restore what it does not name - texture stages,
   sampler states, streams, shaders. A D3D9 `IDirect3DStateBlock9` captures all of it.
2. **Reset.** `OnDeviceReset` (`postfx.cpp:7293`) releases resources and resets latches
   but never re-applies the canonical state. `pipeApplyWorldBaseline` exists and is
   called at the frame boundary (`postfx.cpp:6968`, gated by `stateBaselineEnable`), not
   from the reset path. The alpha pin is not re-applied either.
3. **Receipts.** `stateContractReceipt` (`statecontract.cpp:423`) emits divergence data
   but has no pass name. The pass table now exists as `s_colourFilterDescs[]`
   (`postfx.cpp:6007-6087`, landed as CE-03), so a pass label is available for free.

### Exact mechanism / formula from the report

- CE's single logical state word: `uint32 m_CurState` + `m_StateOr` / `m_StateAnd` /
  `m_ForceStateOr` / `m_CurAlphaRef` (`RenderPipeline.h:682-689`); compare-and-set entry
  `Changed = st ^ m_RP.m_CurState` (`D3DFXPipeline.cpp:1028`).
- CE's canonical reset: `ResetToDefault` (`DriverD3D.cpp:6473`) re-authors the complete
  state (depth, raster, blend, shaders, streams) after device reset or pipeline switch.
- D3D9 primitive: `IDirect3DStateBlock9::Capture` / `Apply`, exposed by CE1's D3D9 wrapper
  (`FarCry-CE1/RenderDll/XRenderD3D9/DriverD3D9.h:129-131`, `[CE1-D3D9]`), driven by a
  logical state instead (`DriverD3D9.cpp:1423`, `:3519`).
- Report's caveat, verbatim in intent: RW 3.6's cache is stale after `Apply()`, so pair it
  with `stateContractSyncCacheFromDevice` (`statecontract.cpp:399`).

### Target file and function

- `src/render/statecontract.h`: add an optional `IDirect3DStateBlock9 *block` member to
  `StateTxn` (after `captureOnly`), and a `stateTxnBeginBlock` / `stateTxnEndBlock` pair,
  or extend `stateTxnBeginCapture` / `stateTxnEnd` to use it when non-NULL.
- `src/render/statecontract.cpp`: capture in `stateTxnBegin*`, apply/restore in
  `stateTxnEnd`, then `stateContractSyncCacheFromDevice`; extend
  `stateContractReceipt` with the pass name.
- `src/render/postfx.cpp`: call the baseline + alpha pin from `OnDeviceReset`; pass the
  CE-03 descriptor name into receipts at pass boundaries.
- Consumers already using the txn path: `shadowContract.cpp` (`stateTxnBeginCapture`),
  `coronaShield.cpp` (per `statecontract.h:13-14`).

### Slot / register budget

- No shader edit: **zero slot delta**. API-level only.
- Frozen contracts stay frozen: `c22`/`c23` via `pipeUploadPBR`; `s9` + `c49-c52` noise;
  `c44` chrome; `c45` Forward+ cluster; next free world slots remain `s10`/`c53`
  (`cryengine-prior-knowledge.md` §1.5).
- Memory: one state-block object per active txn (D3D9 allocates it device-side); `StateTxn`
  grows one pointer. No render-target or texture cost.

### Proof required

- **Not applicable:** asm identity - no shader source changes, so there is no `fxc /Fc`
  delta to compare.
- **State trace identity** (U0 criterion 3, `upgrade-ladder.md:410-412`): with the new
  path at its default (off), the state trace and RT sequence are identical to the
  pre-change build and no draw call is added.
- **Receipts balanced**: forced device reset produces one receipt line per reset with
  divergence 0; the `[RESET]` line at `postfx.cpp:7319` still reports the same counts.
- **Visual A/B**: fixed-location captures, reset path exercised, before/after pixel
  identical.

### Risk

- Medium-high. `Capture` is not free and captures *more* than intended - including shader
  and stream pointers - so `Apply` can resurrect a shader the caller meant to have
  dropped. Mitigation: capture only around a pass boundary, resync L1/L2 from the device
  afterwards, keep the three-layer ledger as the diagnostic source of truth.
- Device reset ordering: the block is a default-pool object and must be released before
  Reset; the block must be NULL-checked on the lost-device path.

### Acceptance criterion

With the feature off nothing changes; with it on, a forced reset plus 60 minutes of play
produces balanced receipts and a byte-identical state trace to the off build.

---

## 2. CE-02 - Render-target push/pop stack and fullscreen input-dirty gate

Report anchor: `cryengine-d3d9-renderer.md` §3 P2, P7.
Ladder: U0, effort M, target `src/render/pipelinecommon.cpp`, `src/render/postfx.cpp`.

### What it changes

1. **RT stack.** Every RT switch is a manual `GetRenderTarget` / `SetRenderTarget(oldRT)`
   pair: `FxPassToRT` (`postfx.cpp:5240`, get at `:5270`, set at `:5276`, restore at
   `:5394`), `FxFramePass` (`:5413`), the tonemap luma pass (`:1406`, `:1420`, `:1468`),
   `guardedClearRT` (`:465`, `:476`, `:492`), plus the other pairs in `postfx.cpp`. An
   imbalance is invisible until a pass renders into the wrong target.
2. **Input-dirty gate.** `FxPassToRT` / `FxFramePass` always run. A pass whose source
   texture and parameters did not change since its last run can be skipped.

### Exact mechanism / formula from the report

- CE's RT stack: `m_RTStack[RT_STACK_WIDTH][MAX_RT_STACK]` (`DriverD3D.h:1437-1438`),
  push/pop at `D3DFXPipeline.cpp:1647`, `:1764`, `:1833`, and an imbalance assert at frame
  end: `assert(m_nRTStackLevel[0] == 0)` (`DriverD3D.cpp:750`).
- CE's dirty gate: `CFullscreenPass::InputChanged` (`FullscreenPass.h:20-37`) keeps the
  last four input identities (source textures + params) and skips the pass when all four
  match.

### Target file and function

- `src/render/pipelinecommon.cpp` (state helpers live in `pipeline_state.cpp` after the
  CE-05/06 split - put `pipePushRT(ras[, depth])` / `pipePopRT()` beside `guardedSetRT`,
  currently `pipelinecommon.cpp:1184` per the report and re-resolved by symbol), plus
  declarations in `src/render/postfx.h`.
- `src/render/postfx.cpp`: `FxPassToRT` (`:5240`), `FxFramePass` (`:5413`), the luma pass
  (`:1406-1470`) and every remaining manual pair.

### Slot / register budget

- No shader edit: **zero slot delta**.
- CPU state per stack level: RT surface pointer, optional DS pointer, viewport
  (`D3DVIEWPORT9`, 6 DWORDs), and the RW raster context pointer. Fixed depth (proposal: 8,
  with a compile-time assert); CE's `RT_STACK_WIDTH`/`MAX_RT_STACK` is the reference.
- Dirty gate: four cached identities per fullscreen pass (texture pointers + parameter
  words), no GPU resource.

### Proof required

- **Not applicable:** asm identity - no shader source changes.
- **RT sequence identity** (U0 criterion 3) with the gate disabled and the stack at depth
  1 semantics matching the old pairs.
- **Imbalance assert**: fires in a forced test (deliberate extra pop) and never in 60
  minutes of play (city, cutscene, water) - U0 criterion 4.
- **Visual A/B**: fixed-location captures; the dirty gate on must be pixel-identical for
  static scenes and must change only when an input changes.

### Risk

- Medium. A stack that silently accepts a double pop hides the bug it was built to catch;
  use a level counter plus the stored level in the popped entry. Viewport restore is the
  part the current pairs mostly omit - restoring RT without viewport is a half-fix.
- Device reset must clear the stack to level 0 and assert it was empty.
- Dirty gate: a pass that is skipped but whose *target* content is later read as an input
  can hold stale data; key the identity on the target too, or only gate pure fullscreen
  filters.

### Acceptance criterion

The RT-stack imbalance assert fires in a forced test and never in 60 minutes of play, and
with the dirty gate on a static scene runs the same passes with a pixel-identical frame.

---

## 3. CE-04 - Resource registry with deferred release

Report anchor: `cryengine-d3d9-renderer.md` §3 P5.
Ladder: U0, effort M, target `src/render/postfx.cpp`.

### What it changes

Resource lifetime is manual: raw `RwRaster*` with scattered `RwRasterDestroy` (28 call
sites in `postfx.cpp` today, e.g. `:1012`, `:1089`, `:1102-1103`, `:1884-1885`,
`:1973-1978`), a partial tracked list (`TrackRaster` `postfx.cpp:981`,
`UntrackRaster`, `ReleaseTexOwnedRaster` `:1005`), static releases
(`ReleaseSMAAStaticResources`), and the release-only device Reset hook
(`PostFX_DeviceResetHook` `:5871` -> `OnDeviceReset` `:7293`). A missed destroy leaks; a
premature one crashes, and D3D9's driver may still be reading the surface.

### Exact mechanism / formula from the anchor

- CE: every GPU-visible object derives from `CBaseResource` (`CommonRender.h:97`),
  refcounted, stored in per-class `SResourceContainer` (list + map + free-ID list,
  `:71-87`). `CBaseResource::Release` (`CommonRender.cpp:153-173`) decrements and, at
  zero, **unregisters and posts destruction to the render thread**
  (`RC_ReleaseBaseResource`) instead of deleting inline.
- CE: `CTexture::m_nAccessFrameID` (`Texture.h:1467`, `GetAccessFrameId:1775`) tracks last
  use for streaming/GC.
- D3D9 substitute for CE's `FencedBuffer` (`FencedBuffer.h:20-42`): one-frame delay plus
  `IDirect3DQuery9` with `D3DQUERYTYPE_EVENT` (report's own translation). There is
  currently **no** `IDirect3DQuery9` use anywhere in `src/render`.

### Target file and function

- `src/render/postfx.cpp`: extend `TrackRaster` into a registry entry
  `{pointer, kind, creatingFrame, lastUseFrame, owner}`; route `ReleaseTexOwnedRaster`,
  `ReleaseSMAAStaticResources`, `ReleaseDefaultPoolResources` and `OnDeviceReset`
  through one `PostFx_ReleaseDeferred` queue drained at frame end and on reset.
- Keep the existing `[RESET]` receipt (`postfx.cpp:7319`) as the observable.

### Slot / register budget

- No shader edit: **zero slot delta**.
- CPU: one small entry per live postfx resource (the tracked list already exists);
  one deferred queue of one frame's releases. GPU: one event query, reused.

### Proof required

- **Not applicable:** asm identity - no shader source changes.
- **Leak test** (the U2 criterion-1 shape applied early): two resizes and one device
  reset produce exactly one set of transient surfaces and the live-surface count log
  returns to its baseline; no `Release` warning from the debug runtime.
- **Visual A/B**: fixed captures across resize and reset; identical.

### Risk

- Medium-high. Releasing one frame late is safe; releasing one frame early is a
  use-after-free that may only show as a driver crash later. Tag by last-use frame from
  the actual bind chokepoint, not by creation.
- On device reset the queue must be drained synchronously after the query completes,
  before `ReleaseDefaultPoolResources` order assumptions break (`UI_ImGuiInvalidateDeviceObjects`
  runs first today, `postfx.cpp:7298`).

### Acceptance criterion

After two resizes and one device reset the live-surface count returns to baseline with zero leaked handles logged.

---

## 4. CE-07 - Named register map shared by HLSL and C++

Report anchor: `cryengine-shader-system.md` §9 #1 (ranked first there).
Ladder: U0, effort S, target new `shaders/include/Registers.h`.

### What it changes

Register numbers are literals on both sides: `c19-c22` hardcoded in
`Water_Parallax.hlsl` and mirrored in `waterPipe.cpp` (`WaterSetPS(19..22, ...)`,
`waterPipe.cpp:1990-2010`), plus the world PS layout documented only in prose
(`AGENTS.md`, per-shader `register(cN)` declarations). One renumber on one side and the
shader reads a different slot than the uploader writes - no compile error, no crash, just
wrong pixels.

### Exact formula / mechanism from the anchor

- CE keeps every per-material slot in one header with names and semantics:
  `FXConstantDefs.cfi:11-15` (semantic prefixes `PF/PB/PI/PM`),
  `REG_PM_DIFFUSE_COL c28` ... `REG_PM_SILPOM_DETAIL_PARAMS c37` (`:19-25`),
  `REG_PM_PARAM_INCL_0..3 c38-41` (`:28-31`), `REG_PM_PARAM_0..7 c42-49` (`:34-41`),
  each bound to a named uniform at `:43-48`.
- Report's verdict: effort S, risk S, "SM3.0 fit: perfect (pure alias layer)".

### Target file and function

- New `shaders/include/Registers.h`: `#define` aliases (HLSL-compatible, also includable
  from C++ as constants). First consumers: `Water_Parallax.hlsl` (`c19-c22`) and
  `waterPipe.cpp` `WaterSetPS`. Then the world-PS ledger (`c0-c48`, `s0-s8`), post-pass
  namespaces, and `pipeUploadPBR`'s `c22`/`c23`.
- U0 acceptance criterion 6 fixes the gate: **no numeric register literal outside
  `Registers.h` in the water upload path** (`upgrade-ladder.md:416`).

### Slot / register budget

- **Zero slot delta by construction** - aliases only, no new constant, sampler or temp.
- The ledger itself is unchanged and must stay unchanged: frozen `c22`/`c23`, `s9` +
  `c49-c52`, never `c44`/`c45`; next free `s10`/`c53` (`cryengine-prior-knowledge.md`
  §1.5). `Registers.h` documents these as named constants, not as new allocations.

### Proof required

- **Asm identity** is the proof: every touched shader's `fxc /Fc` output byte-identical
  before and after the alias substitution, and the CSO hash unchanged. The alias layer
  must not perturb the compiler's register allocation.
- **Grep gate** (U0 #6): zero numeric register literals in the water upload path outside
  `Registers.h`.
- A C++ `static_assert` table confirms each `REG_*` constant equals the value the uploader
  passes.

### Risk

- Low technically, medium organisationally. A shared header must be valid HLSL *and*
  C++ (plain `#define` is; `constexpr` is not). The real risk is silent renumbering later:
  aliases are append-only, and a changed value must break the `static_assert`, not just
  the pixels.

### Acceptance criterion

Water path compiles with no numeric register literal outside `Registers.h`, and every touched shader's `fxc /Fc` output is byte-identical.

---

## 5. CE-10 - Init-time CSO precache (no `makePS` from a draw path)

Report anchor: `cryengine-shader-system.md` §9 #7.
Ladder: U1, effort S, target `src/render/pipelinecommon.cpp` (now `pipeline_shaders.cpp`).

### What it changes

`CreateShaders` eagerly creates the static set (`pipeline_shaders.cpp:167-...`,
e.g. `:176-231`, `:246-267`), but style variants still load lazily from draw-adjacent
code: water GTA5 entry (`waterPipe.cpp:62-66`), terrain splat (`bld_variants.cpp:63-69`),
mirror composite (`mirrorPass.cpp:294-297`), and the FX pass set
(`FxLoadShaders`, `postfx.cpp:4866-4885`, reloaded after reset via `FxResetShaderLatches`,
`postfx.cpp:7307`). A first-use compile in-game is a hitch; a failed one leaves a NULL
handle and a silently skipped pass.

### Exact formula / mechanism from the anchor

- CE precaches named combinations and keeps a binary cache:
  `CShaderMan::mfPrecacheShaders` (`CShader.h:562`), `m_ShaderCacheCombinations`
  (`:365-374`), plus `.ext` `Precache` lists (`ShaderParse.cpp`).
- Report's adoption: "load all water/vehicle variants in `CreateShaders`
  (`pipelinecommon.cpp:992-1063`) and never call `makePS` from a draw path."
  Effort S, risk S, "SM3.0 fit: perfect".

### Target file and function

- `src/render/pipeline_shaders.cpp` `CreateShaders`: add the water GTA5 entry, the
  terrain splat entry, the mirror composite and the `FxLoadShaders` set (move the call,
  not the code).
- `src/render/waterPipe.cpp:62-66`, `src/render/bld_variants.cpp:63-69`,
  `src/render/mirrorPass.cpp:294-297`: replace the lazy one-shot with an extern handle
  filled at init.
- Keep the post-reset reload (`FxResetShaderLatches`) - reset is a legitimate recreate
  path, not a draw path.

### Slot / register budget

- No shader edit: **zero slot delta**.
- The CSOs already exist as embedded resources; precaching changes *when* the handles are
  created, not how many. Cost is init time and the shader objects' VRAM held for the
  session (a handful of small CSOs, already created in most sessions anyway).
- The `makePS` device-cap log (`pipeline_shaders.cpp:86`) now fires once at init for
  every entry - that is the point.

### Proof required

- **Asm identity**: no shader source is edited, so every CSO hash stays unchanged
  (`fast_build.py` dependency hash already covers this, CE-61 `KEEP`).
- **Runtime log**: after init, zero `makePS` / `makeVS` lines during 60 minutes of play
  including a device reset (reset recreations are allowed and logged as reset).
- **Visual A/B**: fixed captures identical; the previously lazy passes render on first
  frame instead of first use.

### Risk

- Low. VRAM/init-time spike if every pipeline's variants are precached regardless of the
  active pipeline config - gate on the same config checks the draw path uses, so an
  inactive pipeline does not pay. A failed CSO keeps the existing fail-open NULL-handle
  behaviour; the warning is now emitted once at init instead of per first use.

### Acceptance criterion

Zero `makePS`/`makeVS` calls after init during 60 minutes of play (device-reset recreations excepted), with identical frame captures.

---

## 6. Sequencing

From `upgrade-ladder.md` §3.1, the constraints that touch this set:

- CE-01 (receipts) and the CE-08 slot budget exist before any shader or pass is added
  (rule 1). CE-08 is landed; CE-01 is first here.
- CE-02 plus AT-03 (RT pool) are prerequisites for every pass that allocates a target
  (rule 3) - including CE-38, CE-55.
- CE-07 sits in the include chain: AT-08 -> AT-09 -> **CE-07** -> AT-10 (rule 5). CE-02
  and CE-04 are independent of it and can run in parallel (different files; see the
  parallel-safe lane table, `upgrade-ladder.md` §3.2).
- CE-10 is a U1 hygiene item with no dependency edges; it is safe to land after CE-01 so
  the receipts can observe the init-time creates.

Fix type: docs | Duration: 2026-12-22T13:23:22Z-2026-12-22T13:26:11Z | Files: docs/reports/ce-adoption-brief.md
