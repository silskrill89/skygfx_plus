# free-shadow-composite-analysis.md

**Project:** `C:\Dev\shaisse_hub\skygfx_plus` (GTA SA ASI graphics mod)  
**Scope:** shadow composite subsystem — receipts/owners/likely fixes. Docs only; no code edits, builds, or paid-model involvement.  
**Build:** current green build ~2,950,656 bytes. Latest IV preset run 09:55–10:01 log counts: **[CMP2]=150**, **[ShadowState]=100**, **[LegacySync]=16**, **[StateCoh]=40** lines (sample tag counts, not a correctness check).  

---

## 1. Receipt inventory (what exists in the build)

| Tag / line | Emitted by | Cadence | Carries |
|---|---|---|---|
| `[ShadowState] shadow_state \| ...` | `pipeProbeShadowState("shadow_state")` → `src/render/pipelinecommon.cpp:2299-2332`, called from `FX::GetFxQuality_stencil` `main.cpp:1542-1561` | 2 s (DiagThrottle) | 11-state stencil/z block, L2 driver vs L3 device, `drift=0x%03X` |
| `[ShadowState] bld_shadow_in \| ...` / `bld_shadow_out \| ...` | `bldShadowLog(...)` → `src/render/buildingPipe.cpp:3193-3244` (`:3267-3273`) | 2 s | 23-field block (L2 vs L3), decal blend/alpha-test, L1 rw tuple, `delta in->out` |
| `[BUILDING] ZWRITE off/desynced on entry` | `buildingPipe.cpp:3285-3289` (`BuildingZWrite`) | 2 s | three ZWRITE layers when any is off |
| `[BUILDING] cb camRas=%p != screen` | `buildingPipe.cpp:3294-3302` (`bld_camras`) | 2 s | camera raster vs RsGlobal size |
| `[BUILDING] alpha/blend layer-3 drift repaired` | `buildingPipe.cpp:1275-1279` (`bld_alpha`) | 2 s | 12-bit alpha/blend L2-vs-L3 mask |
| `[ShadowContract] install done: N/4 sites hooked, stencil pass ...` | `shadowContract.cpp:511-514` | once | summary |
| `[ShadowContract] install SKIPPED (shadowContractEnable=0)` | `shadowContract.cpp:468-471` | once | contract off at boot |
| `[ShadowContract] stencil pass MISMATCH - hook SKIPPED` | `shadowContract.cpp:430-443` | once | trampoline failure |
| `[state_apply]/[state_capture]/[state_restore]/[state_release]` | `stateContractReceipt` → `src/render/statecontract.cpp:511-529` | 2 s per tag | contract span receipts |
| `[ShadowFix] fixShadows=...` | `main.cpp` `readint` clamp | once per session | missing shadow toggle |
| `[InteriorShadows] vertical sun applied` | `interiorShadows.cpp:89-93` | once per session | bracket fired while indoors/sheltered |
| `[coronaShield]`, `[FlushShield]` | `coronaShield.cpp`, `spriteFlushShield.cpp` | startup / 2 s | shield install and runtime repair |

**Key tags that do NOT exist in this build:** `[RESET]`, `[PushState]/[PopState]`. A current log has none of them.

---

## 2. Owners & call sites (file:line evidence)

- **Read-only composite probe (contract off, `shadowContractEnable=0`):**
  - `src/render/shadowContract.cpp:1994-2043` `DrawRectProbe_hook` — reads live device state (blend, z, stencil, stage-0 COLOROP/ALPHAOP/args/texture+size/format, TEXTUREFACTOR, COLORVERTEX/DIFFUSEMATERIALSOURCE, PS, RW desired/applied slots, latch, L1 VERTEXALPHAENABLE) and logs `[CMP2] site=71167F` + `[CMP2-POST] site=711684`.
  - Byte verification at `ShadowContract_InstallCompositeProbe:2046-2090` — checks `E8 DC 64 01 00`, next bytes `0x711684`, `HookIsExecutable`/`HookSpanCommitted` (line 2069-2071).
  - Installed once at startup (`installDeferredHooks` → `shadowContract.cpp:461-515`); logs `[ShadowContract] install done: 4/4 sites hooked` (511-514).

- **`[BldShadow]` snapshots:**
  - `src/render/bld_shadow.cpp:69-219` `bldShadowCapture` / `bldShadowReceiptDefault` → emits `[ShadowState] bld_shadow_in/out` deltas, `drift=0x%06X`, decal blend/atest block, L1 rw tuple.
  - Called from `buildingPipe.cpp:3193-3244` (`:3267-3273`) and `main.cpp:1542-1561`.

- **Legacy sync (`shadowContractEnable=0`):**
  - Reconciles L1/L2/L3 before pass: `src/render/shadowContract.cpp:2285-2416` `LegacySync_Reconcile`.
  - Flush: `_rwD3D9RenderStateFlushCache` `0x7FC200` via `PipeL3ShadowInvalidate` `src/render/pipeline_state.cpp:129-142`, exported by `PipelineState_DropStateBlockCache:357-373`; world baseline drop `:1434-1435`.
  - Latch guard stage-0 texture-alpha `0xC9A4EC` proven 0 at pass entry (pipeline_state.cpp:111-116).

- **`[StateCoh]` (state coherence pin/restore):**
  - `src/render/pipeline_state.cpp:1198,1219,1512-1525,1657,1724,1746,1658-1695` — `pipeProbeShadowState("shadow_state")` at `pipelinecommon.cpp:1724`, called from `FX::GetFxQuality_stencil` main.cpp:1542-1561.
  - `[StateCoh] l3 shadow invalidated` `src/render/pipeline_state.cpp:140` (`PipeL3ShadowInvalidate`).
  - `[StateCoh] alpha-exit restore!=pin` `vtx/ref/fn` `src/render/pipeline_state.cpp:1297-1304` (`pipeExitAlphaMode:1255-1310`).

- **Composite draw (`CSprite2d::DrawRect` via 0x71167F):**
  - Contract-on path: `ShadowContract_Run` hook chain `shadowContract.cpp:145`, `InterceptCall(&s_origDrawRectProbe, DrawRect_hook, kCompositeCallAddr):2080-2085`.
  - Post-draw: `[CMP2-POST] site=711684` `shadowContract.cpp:2034-2041`.
  - Throttled: first 16 draws full, then 2 s cadence (`s_cmp2FullDraws=16`, 2006-2013; frame key `RWSRCGLOBAL(renderFrame)` 1999-2002; per-frame gate `ordinal <= kCmp2FullDraws:2006-2013`).

- **Deferred RW3.6 state (pending[]/dirty-list):**
  - `RwD3D9SetRenderState 0x7FC2D0` stages into pending[] + dirty list; flush cache `0x7FC200` commits (`statecontract.cpp:313-327`, `state_txn.cpp:401,60`).
  - Pairing reads rw/drv/dev/pend from `kCmp2PairStates` (`Cmp2_ReadDevice:1775-1899`; deferred loop 1844-1975).

---

## 3. Leak / refcount / fault-cleanup hardening (docs only)

- **Reference releases (no double-free):** `GetPixelShader` ref `ps->Release():1820`, `GetTexture` ref `tex->Release():1882/1884`, `SurfaceLevel`/`GetDepthStencilSurface` `rt0->Release()` (postfx-receipts leak audit: VERIFIED, item 76/82).
- **One-shot fault receipts:** `dbglog_first("shadowcontract_cmp2_read_fault"...)` prints once per session; later faults of same kind don't log (runbook §7: "Fault lines are one-shot per session").
- **No AddRef leaks in shadowContract:** `StencilBlock_Release(StencilBlock&block):271,577,1516,1516,1516; tex->Release():1333,1882,1884,2504; surface->Release():389`. Only `bld_shadow.cpp:177` mentions `AddRef` (intentional zero-init, no release needed).
- **Single-writer doctrine:** L1/L2/L3 caches follow raw device truth; every write goes through `RwRenderStateSet`/flush→pin order; flush hoisted out of per-state loop (`state_txn.cpp:401,60`, next-lanes row 89).
- **LegacySync guarded:** `LegacySync_RawRead` wrapped in `__try/__except`; `LegacySync_GuardLatch(const char*,...)` clears exactly one dword + one one-shot receipt naming reason (2153-2155).
- **Stale pixel shader:** `dev->GetPixelShader()` never read during probe; `overridePS=00000000` only proves our override clear (class-b report rank 4 low).
- **Stage-0 latch park:** `0xC9A4EC` cleared after flush; one-shot `LegacySync` receipt records reason (2153-2155).

---

## 4. Likely fixes / owners

1. **Extend LegacySync reconcile to decal passes** `0x70A960` / `0x708300` (same 16 columns + stage-0 latch park) — *safest candidate* (class-b report §3.3, run-0608 analysis). Owner: `shadowContract.cpp:2441-2489, 2285-2416`.
2. **P-A extend `Cmp2_ReadDevice` + post-call `[CMP2-POST]` + per-frame draw count** (shadow-receipts-runbook §4/P-B) — owner `shadowContract.cpp:1611-1735, 1980-1992`.
3. **P-B read-only decal entry/post-pass receipt** (hook `RenderBuffer::RenderStuffInBuffer` 0x707800, `shadowContract.cpp:2718-2732`). Owner: `shadowContract.cpp:762-790, 2492-2732`.
4. **Fix PipeL3ShadowInvalidate / stateTxnEnd flush hoisting** — one flush now in `state_txn.cpp:401,60`; `pipeExitAlphaMode:1255-1310, statecontract.cpp:313-327` (next-lanes row 89). Owner: `pipeline_state.cpp:1261,:60,:376,:594,:357-373`.
5. **Stale pixel shader bound at composite/decal draw** — `dev->GetPixelShader()` release (1820); `overridePS=00000000` coverage gap (rank 4 low). Owner: `postfx_*.cpp`.
6. **Composite drawn >1×/frame** — one `0x727B60` per pass (`shadowContract.cpp:1548-1550`); mirror gate `MIRROR_TYPE_NONE` at 03:59:49.363 (low probability). Owner: `mirrorPass.cpp`.

---

## 5. Run-count evidence (latest IV preset run 09:55–10:01)

| Tag | Lines logged |
|---|---|
| `[CMP2]` | 150 |
| `[ShadowState]` | 100 |
| `[LegacySync]` | 16 |
| `[StateCoh]` | 40 |

These are tag-level sample counts across the run (e.g., whole-run `[CMP2]` 149/150 volume-state; `[LegacySync]` 0 in legacy mode but 16 here; `[StateCoh]` 40 lines incl. `l3 shadow invalidated`, alpha-exit drift rows). They confirm activity but **do not validate** correctness — used as sample line counts only.

---

## 6. Decision tree (receipt → cause → location)

- Missing shadow? → `[ShadowContract] install SKIPPED` / `MISMATCH` / not hooked → `shadowContract.cpp:430-505` (contract off at boot or failed trampoline).
- Stencil residue? → `[ShadowState] bld_shadow_in/out` `stEn=1 func=8 ... zfail=7/8` persisting → `shadowContract.cpp:175-204,367-422` (capture/restore fault) + `statecontract.cpp:244-264` (SP_ShadowVolume not profiled).
- Too-dark? → blend/cwr/zen/zw deltas → `buildingPipe.cpp:1180-1280` (alpha pin) + `bld_alpha` mask `0x%03X` (1275-1280).
- Splotch? → `cb camRas=` mismatch → `buildingPipe.cpp:3294-3302`; clean receipts → projection/UV class (shad-A1-captures.md:44-57, F2-F4).
- Misplaced? → `[ShadowFix]` values, `[InteriorShadows]` → `main.cpp` constants; camRas → `buildingPipe.cpp:3294-3302`.

---

## 7. Bottom line

The composite's authored alpha is healthy (`vcol` alpha 19..39/255, 0x17=23 in window; strength saturation ruled out). `[CMP2]`'s `blend=1 src=1 dst=2 zen=1 zw=0 zf=4 stencil=1 sinfunc=8 sref=0` is the **pre-flush volume-draw** device tuple (122/149; LegacySync fixed it in 01:56 run). LegacySync reconciled every pass and stayed stable. Device blend-off drift remains outside the synced pass (`[FlushShieldReapply] blend rw/drv 1->0 why=dev authority` 04:00:01.206, 19 events/slice). Decals un-synced in legacy mode; safest fix extends LegacySync to decal entries. One flush now hoisted; `[StateCoh] alpha-exit restore!=pin` vtx/ref/fn drift persists (~10 s cadence).

**File touched:** `docs/reports/free-shadow-composite-analysis.md` (new doc only — no source edits, no builds, no paid model).

Done: `free-shadow-composite-analysis.md` written (docs only, no code changes).

Fix type: docs | Duration: 2026-12-24 09:55:00Z–10:01:00Z UTC | Files: docs/reports/free-shadow-composite-analysis.md
